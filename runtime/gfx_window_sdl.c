// Adapted from TotK Recomp runtime/gfx_window_sdl.c @ afae80c (MIT, Copyright (c) 2026 Valiantsin Dzerakh).
// The SDL3 back end of the window (gfx_wsys.h), for hosts without Win32: the window on a thread of its own that also
// runs SDL's event loop, a window of fixed size, the window modes (windowed, borderless, exclusive fullscreen; F11 and the PC Settings page's Display
// tab), the settings CRAFTED_WINDOW_SIZE and CRAFTED_WINDOW_MODE, the display's refresh rate, focus, the Vulkan surface. The swapchain and the present are
// gfx_present.c's. Every event goes to the host's panels (menu.c) and then input.c (gamepad and keyboard) first.
//
// SDL wants its video calls on the thread that initialised video, so this thread does them all: the others hand it
// work through run_on_window (a user event and a wait) or post a user event. Video is initialised before the window
// exists: the Vulkan instance asks for SDL's surface extensions first (gfx_window_vk_extensions), the window comes with
// gfx_window_start (wsys_open).
//
// CRAFTED_WINDOW_SIZE is in pixels. On a display that scales windows (Wayland, HiDPI) the window asks for its pixels in
// the display's units (SDL_GetWindowPixelDensity).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include "cfg.h"
#include "game_profile.h"
#include "gfx.h"
#include "gfx_wsys.h"
#include "input.h"
#include "menu.h"
#include "osk.h"
#include "vk.h"
#include "platform/platform.h"

static SDL_Window *g_win;
static uint32_t g_ev_base;               // SDL_RegisterEvents: the user events below
enum { EV_RUN, EV_CLOSE, EV_COUNT };
static PlatEvent g_video_ready;          // manual-reset: SDL video is up (or failed)
static int g_video_ok;
static PlatOnce g_thread_once = PLAT_ONCE_INIT;
static uint32_t g_window_tid;            // the window thread, which runs the video calls
static volatile int32_t g_density_milli = 1000;   // pixels per window unit, x1000
static volatile int32_t g_client_w, g_client_h;
static volatile int32_t g_minimized, g_occluded;   // window state the present thread may see before its event

static void client_size_update(void) {
    if (!g_win) return;
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(g_win, &w, &h);
    __atomic_store_n(&g_client_w, w, __ATOMIC_RELEASE);
    __atomic_store_n(&g_client_h, h, __ATOMIC_RELEASE);
}

// ---- work on the window thread
typedef struct {
    void (*fn)(void *arg);
    void *arg;
    PlatEvent done;
} RunReq;

static void run_on_window(void (*fn)(void *arg), void *arg) {
    if (plat_thread_id() == g_window_tid) {
        fn(arg);
        return;
    }
    RunReq r = {fn, arg};
    plat_event_init(&r.done, 1, 0);
    SDL_Event e = {.user = {.type = g_ev_base + EV_RUN, .data1 = &r}};
    if (!SDL_PushEvent(&e)) rt_fatal("gfx: cannot reach the window thread (%s)", SDL_GetError());
    plat_event_wait(&r.done);
}

int wsys_run(void (*fn)(void *arg), void *arg) {
    if (!__atomic_load_n(&g_win, __ATOMIC_ACQUIRE)) return 0;
    run_on_window(fn, arg);
    return 1;
}

void wsys_text_input(int on) {
    if (!g_win) return;
    if (on ? !SDL_StartTextInput(g_win) : !SDL_StopTextInput(g_win))
        rt_log("gfx: SDL text input could not be turned %s (%s)", on ? "on" : "off", SDL_GetError());
}

static void post(int ev) {
    SDL_Event e = {.user = {.type = g_ev_base + (uint32_t)ev}};
    SDL_PushEvent(&e);
}

// ---- size and fullscreen
static int is_fullscreen(void) { return (SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN) != 0; }
static int has_focus(void) { return g_win && (SDL_GetWindowFlags(g_win) & SDL_WINDOW_INPUT_FOCUS) != 0; }

// The display scale as a DPI, 96 at 100%; 96 before the window exists.
unsigned gfx_window_dpi(void) {
    float scale = g_win ? SDL_GetWindowDisplayScale(g_win) : 0;
    return scale > 0 ? (unsigned)(scale * 96 + 0.5f) : 96;
}

// The window's size in its units for w x h pixels.
static bool set_pixel_size(int w, int h) {
    // Windows UI scaling changes display scale even when a window unit is still one pixel.
    float scale = SDL_GetWindowPixelDensity(g_win);
    if (!(scale > 0)) scale = 1;
    return SDL_SetWindowSize(g_win, (int)(w / scale + 0.5f), (int)(h / scale + 0.5f));
}

static int g_fs_mode = WINDOW_MODE_BORDERLESS;   // window thread: the fullscreen kind F11 goes to from a window

// Window thread: the window mode, with CRAFTED_WINDOW_SIZE as the resolution.
// Windowed: the window's drawable area is the resolution, centred on its display (the window has a fixed size: the
// player picks it in the menu). Borderless: no display mode, SDL covers the display with the window at the desktop's
// mode; the resolution is not used. Fullscreen: the display mode closest to the resolution at the desktop's refresh
// rate given as the window's own, which makes SDL take the display exclusively.
static bool set_mode_size(int mode, int w, int h) {
    SDL_DisplayID display = SDL_GetDisplayForWindow(g_win);
    if (mode == WINDOW_MODE_WINDOWED) {
        if (!SDL_SetWindowFullscreen(g_win, false) || !SDL_SyncWindow(g_win) || !set_pixel_size(w, h)) goto failed;
        SDL_SetWindowPosition(g_win, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display));
    } else {
        SDL_DisplayMode closest;
        const SDL_DisplayMode *d = NULL;
        if (mode == WINDOW_MODE_FULLSCREEN) {
            if (SDL_GetClosestFullscreenDisplayMode(display, w, h, 0.0f, true, &closest)) d = &closest;
            else d = SDL_GetDesktopDisplayMode(display);
            if (!d) rt_log("gfx: no display mode for %dx%d (%s); fullscreen is borderless", w, h, SDL_GetError());
            else rt_log("gfx: fullscreen display mode %dx%d at %.2f Hz", d->w, d->h, d->refresh_rate);
        }
        if (!SDL_SetWindowFullscreenMode(g_win, d) || !SDL_SetWindowFullscreen(g_win, true)) goto failed;
    }
    if (!SDL_SyncWindow(g_win) || is_fullscreen() != (mode != WINDOW_MODE_WINDOWED)) goto failed;
    if (mode != WINDOW_MODE_WINDOWED) g_fs_mode = mode;
    client_size_update();
    int rw = 0, rh = 0;
    wsys_client_size(&rw, &rh);
    rt_log("gfx: window mode %s, real %dx%d (cfg %dx%d)", gfx_window_mode_name(mode), rw, rh, w, h);
    gfx_window_mark_dirty();
    return true;
failed:
    rt_log("gfx: cannot switch to %s %dx%d (%s)", gfx_window_mode_name(mode), w, h, SDL_GetError());
    return false;
}

static bool set_mode(int mode) {
    int w, h;
    gfx_cfg_window_size(&w, &h);
    bool ok = set_mode_size(mode, w, h);
    if (ok) client_size_update();
    return ok;
}

// Preview without publishing the new settings. A crash or forced exit restarts with the last saved mode.
int wsys_preview_display(const char *name, const char *size) {
    if (!g_win) return 0;
    int mode = gfx_cfg_window_mode(), w, h;
    for (int i = 0; i < 3; i++)
        if (!strcmp(name, gfx_window_mode_name(i))) mode = i;
    if (sscanf(size, "%dx%d", &w, &h) != 2 || w < 640 || h < 360 || w > 7680 || h > 4320)
        gfx_cfg_window_size(&w, &h);
    return set_mode_size(mode, w, h);
}

static void apply_cfg_display(void *arg) {
    (void)arg;
    if (g_win) set_mode(gfx_cfg_window_mode());
}

void wsys_apply_display(void) {
    if (g_win) run_on_window(apply_cfg_display, NULL);
}

void gfx_window_request_close(void) {
    if (g_win) post(EV_CLOSE);
}

// ---- the display's refresh rate and size
static void refresh_rate_update(void) {
    const SDL_DisplayMode *m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_win));
    double hz = 0;
    if (m && m->refresh_rate_denominator) hz = (double)m->refresh_rate_numerator / m->refresh_rate_denominator;
    else if (m) hz = m->refresh_rate;
    gfx_window_set_refresh(hz);
}

int gfx_window_monitor_size(int *w, int *h) {
    if (!g_win) return 0;
    const SDL_DisplayMode *m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(g_win));
    if (!m) return 0;
    *w = (int)(m->w * m->pixel_density + 0.5f);
    *h = (int)(m->h * m->pixel_density + 0.5f);
    return 1;
}

static void density_update(void) {
    float d = SDL_GetWindowPixelDensity(g_win);
    __atomic_store_n(&g_density_milli, (int32_t)((d > 0 ? d : 1) * 1000 + 0.5f), __ATOMIC_RELAXED);
}

// ---- the window thread
static void toggle_fullscreen(void) {
    if (menu_previewing()) return;
    // Back to a window, or to the fullscreen kind used last (the setting's, else borderless). Saved as the
    // setting, so the menu's Display tab and the next start agree with it.
    int mode = is_fullscreen() ? WINDOW_MODE_WINDOWED : g_fs_mode;
    // Keep F11 / Alt+Enter available as a way out of fullscreen even with a read-only profile.
    if (set_mode(mode) && !cfg_from_env("CRAFTED_WINDOW_MODE"))
        cfg_set("CRAFTED_WINDOW_MODE", gfx_window_mode_name(mode));
}

static void handle(const SDL_Event *e) {
    if (e->type == g_ev_base + EV_RUN) {
        RunReq *r = e->user.data1;
        r->fn(r->arg);
        plat_event_set(&r->done);
        return;
    }
    if (e->type == g_ev_base + EV_CLOSE) gfx_window_closed();
    // The software keyboard first, then the host's panels: while open each takes the keys and buttons
    if (!input_selected_event(e)) return;
    if (!osk_sdl_event(e) && !menu_sdl_event(e)) input_sdl_event(e);
    // A newly opened controller and a focus regain both resync held inputs. Keep that state out of
    // gameplay while an overlay owns the controls, even on a hotplug or task switch.
    if ((e->type == SDL_EVENT_WINDOW_FOCUS_GAINED || e->type == SDL_EVENT_WINDOW_FOCUS_LOST ||
         e->type == SDL_EVENT_GAMEPAD_ADDED || e->type == SDL_EVENT_GAMEPAD_REMOVED) &&
        (menu_is_open() || osk_is_open())) input_release(0);
    if (!g_win) return;
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN: {
        int alt_enter = (e->key.scancode == SDL_SCANCODE_RETURN || e->key.scancode == SDL_SCANCODE_KP_ENTER) &&
                        (e->key.mod & SDL_KMOD_ALT) != 0 &&
                        (e->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) == 0;
        if (!e->key.repeat && (e->key.scancode == SDL_SCANCODE_F11 || alt_enter))
            toggle_fullscreen();
        break;
    }
    case SDL_EVENT_WINDOW_MINIMIZED:
    case SDL_EVENT_WINDOW_HIDDEN:
        __atomic_store_n(&g_minimized, 1, __ATOMIC_RELEASE);
        gfx_window_mark_dirty();
        break;
    case SDL_EVENT_WINDOW_OCCLUDED:
        __atomic_store_n(&g_occluded, 1, __ATOMIC_RELEASE);
        gfx_window_mark_dirty();
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_RESIZED:
        density_update();
        client_size_update();
        // A fullscreen window can briefly report the desktop's size while focus is elsewhere (leaving exclusive
        // fullscreen for another app); wait until focus returns so the swapchain is not rebuilt twice.
        if (has_focus()) gfx_window_mark_dirty();
        break;
    case SDL_EVENT_WINDOW_RESTORED:
        __atomic_store_n(&g_minimized, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&g_occluded, 0, __ATOMIC_RELEASE);
        density_update();
        client_size_update();
        gfx_window_mark_dirty();
        break;
    case SDL_EVENT_WINDOW_SHOWN:
    case SDL_EVENT_WINDOW_EXPOSED:
        __atomic_store_n(&g_minimized, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&g_occluded, 0, __ATOMIC_RELEASE);
        density_update();
        client_size_update();
        gfx_window_mark_dirty();
        break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
        density_update();
        client_size_update();
        refresh_rate_update();
        if (has_focus()) gfx_window_mark_dirty();
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        __atomic_store_n(&g_minimized, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&g_occluded, 0, __ATOMIC_RELEASE);
        density_update();
        client_size_update();
        gfx_window_mark_dirty();
        gfx_window_focus_changed(1);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        gfx_window_focus_changed(0);
        break;
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        gfx_window_closed();
        break;
    }
}

static void window_main(void *arg) {
    (void)arg;
    g_window_tid = plat_thread_id();
    SDL_SetHint(SDL_HINT_APP_ID, "craftedrecomp");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");
    g_video_ok = SDL_Init(SDL_INIT_VIDEO);
    if (!g_video_ok) rt_log("gfx: SDL video init failed (%s)", SDL_GetError());
    // SDL's Vulkan queries need its Vulkan loader, which a window would load at creation: the instance and the device
    // are made before the window.
    else if (!SDL_Vulkan_LoadLibrary(NULL)) {
        rt_log("gfx: SDL cannot load Vulkan (%s)", SDL_GetError());
        g_video_ok = 0;
    } else {
        g_ev_base = SDL_RegisterEvents(EV_COUNT);
        rt_log("gfx: SDL %d.%d.%d, video driver %s", SDL_VERSIONNUM_MAJOR(SDL_GetVersion()),
               SDL_VERSIONNUM_MINOR(SDL_GetVersion()), SDL_VERSIONNUM_MICRO(SDL_GetVersion()), SDL_GetCurrentVideoDriver());
        input_sdl_init();
    }
    plat_event_set(&g_video_ready);
    if (!g_video_ok) return;
    uint64_t next_focus_check_ns = 0;
    for (;;) {
        SDL_Event e;
        if (SDL_WaitEventTimeout(&e, 100)) handle(&e);
        menu_check_display();
        if (g_win) {
            uint64_t now = plat_now_ns();
            if (!next_focus_check_ns) {
                next_focus_check_ns = now + 500000000ull;
            } else if (now >= next_focus_check_ns) {
                next_focus_check_ns = now + 500000000ull;
                int actual = has_focus();
                int known = gfx_window_focused();
                if (actual != known) {
                    rt_log("gfx: focus reconciled (SDL %d, tracked %d)", actual, known);
                    gfx_window_focus_changed(actual);
                }
            }
        } else {
            next_focus_check_ns = 0;
        }
    }
}

static void video_start(void *arg) {
    (void)arg;
    plat_event_init(&g_video_ready, 1, 0);
    if (!plat_thread_spawn(window_main, NULL, "window", 0)) rt_fatal("gfx: cannot start the window thread");
    plat_event_wait(&g_video_ready);
}

static int video_up(void) {
    plat_once(&g_thread_once, video_start, NULL);
    return g_video_ok;
}

int gfx_window_vk_extensions(const char **out, int max) {
    if (!video_up()) return 0;
    Uint32 n = 0;
    const char *const *ext = SDL_Vulkan_GetInstanceExtensions(&n);
    if (!ext) {
        rt_log("gfx: SDL_Vulkan_GetInstanceExtensions failed (%s)", SDL_GetError());
        return 0;
    }
    int k = 0;
    for (Uint32 i = 0; i < n && k < max; i++) out[k++] = ext[i];
    return k;
}

int gfx_window_vk_presentable(VkInstance inst, VkPhysicalDevice pd, uint32_t family) {
    return video_up() && SDL_Vulkan_GetPresentationSupport(inst, pd, family);
}

// ---- gfx_wsys.h
static int open_ok;

static void open_window(void *arg) {
    (void)arg;
    int w, h;
    gfx_cfg_window_size(&w, &h);
    g_win = SDL_CreateWindow(CRAFTED_GAME_TITLE, w, h, SDL_WINDOW_VULKAN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!g_win) {
        rt_log("gfx: SDL_CreateWindow failed (%s)", SDL_GetError());
        return;
    }
    set_pixel_size(w, h);   // w x h were window units; the setting is in pixels
    density_update();
    refresh_rate_update();
    int mode = gfx_cfg_window_mode();
    if (mode != WINDOW_MODE_WINDOWED) set_mode(mode);
    SDL_SyncWindow(g_win);
    client_size_update();
    open_ok = 1;
}

int wsys_open(void) {
    if (!video_up()) return 0;
    if (!g_win) run_on_window(open_window, NULL);
    return open_ok;
}

typedef struct { VkInstance inst; VkSurfaceKHR surface; } SurfaceReq;

static void make_surface(void *arg) {
    SurfaceReq *r = arg;
    if (!SDL_Vulkan_CreateSurface(g_win, r->inst, NULL, &r->surface)) {
        rt_log("gfx: SDL_Vulkan_CreateSurface failed (%s)", SDL_GetError());
        r->surface = VK_NULL_HANDLE;
    }
}

VkSurfaceKHR wsys_surface(VkInstance inst) {
    SurfaceReq r = {inst, VK_NULL_HANDLE};
    run_on_window(make_surface, &r);
    return r.surface;
}

void wsys_client_size(int *w, int *h) {
    if (!__atomic_load_n(&g_win, __ATOMIC_ACQUIRE)) {
        *w = *h = 0;
        return;
    }
    *w = __atomic_load_n(&g_client_w, __ATOMIC_ACQUIRE);
    *h = __atomic_load_n(&g_client_h, __ATOMIC_ACQUIRE);
}

int wsys_minimized(void) {
    if (!g_win) return 0;
    if (__atomic_load_n(&g_minimized, __ATOMIC_ACQUIRE) || __atomic_load_n(&g_occluded, __ATOMIC_ACQUIRE)) return 1;
    if (SDL_GetWindowFlags(g_win) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) return 1;
    int w = __atomic_load_n(&g_client_w, __ATOMIC_ACQUIRE), h = __atomic_load_n(&g_client_h, __ATOMIC_ACQUIRE);
    return w <= 0 || h <= 0;   // zero-sized surface: nothing to acquire or present
}

static void resize_window(void *arg) {
    const int *wh = arg;
    set_pixel_size(wh[0], wh[1]);
    SDL_SyncWindow(g_win);
    client_size_update();
}

void wsys_resize(int w, int h) {
    int wh[2] = {w, h};
    run_on_window(resize_window, wh);
}
