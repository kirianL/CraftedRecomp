// Adapted from TotK Recomp runtime/gfx_present.c @ afae80c (MIT, Copyright (c) 2026 Valiantsin Dzerakh).
// Vulkan surface and swapchain, present blit, 60 Hz vsync thread, focus: the window-system-free half of the window
// (the other half: gfx_window_win.c with Win32, gfx_window_sdl.c with SDL, through gfx_wsys.h).
// Swapchain set-up ported from LAS Recomp, runtime/nvn/vulkan/device.c:254-330 (https://github.com/peiikai/LASRecomp @
// da35b83a9611d046a9a681aae668d7085954d37f, MIT, Copyright (c) 2026 Peiikai). Focus and vsync behaviour from
// MacNativeGames, games/totk/runtime/frontend.m:88-97, 175-176, 350-352 (https://github.com/ly05010419/MacNativeGames @
// b75be8cfa704df3701e86130c8ced268e79d6b11, MIT, Copyright (c) 2026 MacNativeGames contributors).
//
// Threads: the window thread (the back end's) owns the window and never runs guest code. The vsync thread signals the
// bound system events. Presents come from any host thread (the back end's present worker) and take g_pl; every queue
// submission takes the recursive queue lock (vk_queue_lock). The swapchain is rebuilt lazily: a resize only marks it
// dirty (gfx_window_mark_dirty), the next present (or gfx_window_resize) rebuilds it.
//
// The window's size and mode are the settings CRAFTED_WINDOW_SIZE and CRAFTED_WINDOW_MODE, read when the window opens;
// the PC Settings page's Display tab changes both while the game runs (wsys_apply_display).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "cfg.h"
#include "color_shader.h"
#include "fs.h"
#include "gfx.h"
#include "diag_bundle.h"
#include "gfx_wsys.h"
#include "host.h"
#include "kernel.h"
#include "fps_overlay.h"
#include "menu.h"
#include "osk.h"
#include "nvn_api.h"
#include "ov.h"
#include "panel_blend_spv.h"
#include "ui_paint.h"
#include "platform/platform.h"
#include "vk.h"

#define FRAMES 3
#define MAX_IMAGES 16
#define VSYNC_NS 1000000000ull
#define VSYNC_HZ 60

// ---- queue lock
// The recorder queues the parts it records and submits them later (vk_rec.c rec_submit): the first lock of a thread
// waits until the parts queued before it are submitted, so whatever it puts on the queue comes after them, as when
// the submitting thread submitted them itself. Not inside a held lock: the recorder takes this lock to submit.
static PlatRMutex g_ql;
static _Thread_local int ql_depth;
void vk_queue_lock(void) {
    if (!ql_depth) rec_queue_wait();
    plat_rmutex_lock(&g_ql);
    ql_depth++;
}
void vk_queue_unlock(void) {
    ql_depth--;
    plat_rmutex_unlock(&g_ql);
}

// ---- window state shared with the back end
static VkSurfaceKHR g_surface;
static volatile int32_t g_dirty;               // the window was resized; swapchain stale
static volatile int32_t g_restart;             // gfx_window_request_restart: closing the window starts the game again
static volatile int32_t g_closing;             // gfx_window_closed: stop enqueueing new acquires/presents
static volatile int32_t g_present_inflight;    // active present_image / flip_one calls
static volatile int64_t g_last_present_ns;     // kern_now_ns() of last queued present / submitted blit (or start)
static volatile int32_t g_focused = 1;
static volatile int32_t g_focus_msgs;
static PlatRMutex g_start_lock;       // gfx_window_start / vsync start
static int g_started;
static int g_sw_started;

// ---- present stall watchdog (CRAFTED_STALL_WATCH, default 1)
static const uint64_t k_stall_thresholds_s[4] = {5, 10, 20, 40};

typedef struct {
    uint64_t last_presents, last_shown, last_progress_ns;
    uint64_t stall_start_ns;
    int stage;
    int dumped;
    int paused_minimized;
} StallWatch;

static void stall_watch_init(StallWatch *sw, uint64_t now_ns, uint64_t presents, uint64_t shown) {
    memset(sw, 0, sizeof *sw);
    sw->last_presents = presents;
    sw->last_shown = shown;
    sw->last_progress_ns = now_ns;
}

static void stall_watch_tick(StallWatch *sw, uint64_t now_ns, uint64_t presents, uint64_t shown, int minimized) {
    if (presents != sw->last_presents || shown != sw->last_shown) {
        if (sw->stage > 0 && sw->stall_start_ns && now_ns >= sw->stall_start_ns) {
            double stall_s = (now_ns - sw->stall_start_ns) / 1e9;
            rt_log("watchdog: frames again after %.1f s (present %llu, shown %llu)", stall_s,
                   (unsigned long long)presents, (unsigned long long)shown);
        }
        sw->last_presents = presents;
        sw->last_shown = shown;
        sw->last_progress_ns = now_ns;
        sw->stall_start_ns = 0;
        sw->stage = 0;
        sw->dumped = 0;
        sw->paused_minimized = 0;
        return;
    }
    if (minimized) {
        sw->paused_minimized = 1;
        sw->last_progress_ns = now_ns;
        sw->stall_start_ns = 0;
        sw->stage = 0;
        sw->dumped = 0;
        return;
    }
    if (sw->paused_minimized) {
        sw->paused_minimized = 0;
        sw->last_progress_ns = now_ns;
        return;
    }
    if (now_ns <= sw->last_progress_ns) return;
    uint64_t age_ns = now_ns - sw->last_progress_ns;
    while (sw->stage < 4 && age_ns >= k_stall_thresholds_s[sw->stage] * 1000000000ull) {
        if (!sw->stall_start_ns) sw->stall_start_ns = sw->last_progress_ns;
        uint64_t thr = k_stall_thresholds_s[sw->stage];
        sw->stage++;
        char abuf[160];
        abuf[0] = 0;
        audio_stall_info(abuf, sizeof abuf);
        rt_log("watchdog: stall %.1f s (present %llu, shown %llu, focus=%d, min=%d, audio: %s)",
               age_ns / 1e9, (unsigned long long)presents, (unsigned long long)shown,
               gfx_window_focused(), minimized, abuf[0] ? abuf : "n/a");
        ov_hid_log_summary("stall");
        if (thr == 20 && !sw->dumped) {
            sw->dumped = 1;
            kern_dump_threads_trylock("stall");
        }
#ifndef CRAFTED_STALL_WATCH_TEST
        if ((thr == 10 || thr == 20) && !minimized && (gfx_window_focused() || cfg_bool("CRAFTED_ASSUME_FOCUS")))
            kern_stall_nudge();
#endif
    }
}

#ifdef CRAFTED_STALL_WATCH_TEST
static StallWatch g_sw_test;
void stall_watch_test_init(uint64_t now_ns, uint64_t presents, uint64_t shown) {
    stall_watch_init(&g_sw_test, now_ns, presents, shown);
}
void stall_watch_test_tick(uint64_t now_ns, uint64_t presents, uint64_t shown, int minimized) {
    stall_watch_tick(&g_sw_test, now_ns, presents, shown, minimized);
}
#endif

static void stall_watch_main(void *arg) {
    (void)arg;
    StallWatch sw;
    uint64_t t0 = kern_now_ns();
    uint64_t last_audio_ns = t0;
    stall_watch_init(&sw, t0, rt_presents(), gfx_presents_shown());
    for (;;) {
        plat_sleep_ms(500);
        if (plat_cas32(&g_closing, 0, 0)) return;
        uint64_t now = kern_now_ns();
        stall_watch_tick(&sw, now, rt_presents(), gfx_presents_shown(), wsys_minimized());
#ifndef CRAFTED_STALL_WATCH_TEST
        if (now > last_audio_ns && now - last_audio_ns >= 60000000000ull) {
            last_audio_ns = now;
            char hbuf[320];
            hbuf[0] = 0;
            audio_health_summary(hbuf, sizeof hbuf);
            if (hbuf[0] && strncmp(hbuf, "dev=closed ", 11) != 0) rt_log("audio: health: %s", hbuf);
        }
#endif
    }
}

void gfx_window_mark_dirty(void) { plat_xchg32(&g_dirty, 1); }

// The window gained or lost the focus: the guest receives a notification and optionally pauses. The line
// carries the local wall time, the only one in the log: when a GPU hang takes the whole system down, the log ends
// without an error, and this time set against the driver's entry in the Windows event log (nvlddmkm 153, Display 4101)
// tells whether an alt-tab or an overlay came before the hang or followed it.
void gfx_window_focus_changed(int in) {
    plat_xchg32(&g_focused, in);
    audio_apply_volume();
    kern_focus_pause(!in && !cfg_bool("CRAFTED_ASSUME_FOCUS"));
    oe_push_message(OE_MSG_FOCUS_STATE_CHANGED);
    plat_inc32(&g_focus_msgs);
    struct tm t;
    plat_local_time(&t);
    rt_log("gfx: window %s the focus at %04d-%02d-%02d %02d:%02d:%02d local time", in ? "gained" : "lost",
           t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
}

// The window was closed: the process ends with it, as in MNG, once a save Commit still running in the background is
// done. After gfx_window_request_restart the executable then starts again with the same command line and environment
// (plat_restart), and the new process waits until this one is gone (main.c) before it moves the log and opens the
// RomFS and the saves.
void gfx_window_closed(void) {
    if (plat_xchg32(&g_closing, 1)) return;   // already closing: avoid duplicate teardown
    uint64_t close_ns = kern_now_ns();
    uint64_t last_ns = (uint64_t)plat_cas64(&g_last_present_ns, 0, 0);
    if (last_ns && close_ns > last_ns) {
        double age_s = (close_ns - last_ns) / 1e9;
        if (age_s >= 2.0)
            rt_log("gfx: window closed while no frame for %.1f s (present %llu)", age_s,
                   (unsigned long long)gfx_presents_shown());
    }
    int32_t inflight = 0;
    while ((inflight = plat_cas32(&g_present_inflight, 0, 0)) > 0) {
        if (kern_now_ns() - close_ns >= 2000000000ull) break;
        plat_sleep_ms(2);
    }
    if (inflight > 0)
        rt_log("gfx: warning: closing with %d present(s) still in flight after 2000 ms", inflight);
    int restart = plat_cas32(&g_restart, 0, 0) != 0;
    ov_hid_log_summary("close");
    char abuf[160];
    abuf[0] = 0;
    audio_stall_info(abuf, sizeof abuf);
    rt_log("audio: summary (close): %s", abuf[0] ? abuf : "n/a");
    char hbuf[320];
    hbuf[0] = 0;
    audio_health_summary(hbuf, sizeof hbuf);
    if (hbuf[0]) rt_log("audio: health (close): %s", hbuf);
    rt_log("gfx: window closed; %s", restart ? "restarting" : "exiting");
    fs_save_flush();
    vk_pipeline_save();
    prof_write();   // plat_exit runs no atexit handlers
    diag_session_end();
    if (restart) {
        plat_setenv("CRAFTED_REEXEC", NULL);   // the new process counts its own address-space retries (memory.c)
        if (!plat_restart()) rt_log("gfx: the restart could not start the game again");
    }
    plat_exit(0);
}

void gfx_window_request_restart(void) {
    plat_xchg32(&g_restart, 1);
    gfx_window_request_close();
}

// CRAFTED_WINDOW_MODE: windowed, borderless (a window over the whole monitor at the desktop's mode) or fullscreen
// (exclusive: the display is given to the window, in the display mode closest to CRAFTED_WINDOW_SIZE at the
// desktop's refresh rate). Unset or not one of
// these, CRAFTED_FULLSCREEN=1 (the setting before it) means borderless. CRAFTED_WINDOW_SIZE=<w>x<h>: client area of
// the window, or the fullscreen resolution (the swapchain follows the window); the game renders at it (gfx_res.c).
static const char *const window_mode_names[] = {"windowed", "borderless", "fullscreen"};

const char *gfx_window_mode_name(int mode) {
    return mode >= 0 && mode < 3 ? window_mode_names[mode] : window_mode_names[0];
}

int gfx_cfg_window_mode(void) {
    const char *v = cfg_get("CRAFTED_WINDOW_MODE");
    for (int i = 0; v && i < 3; i++)
        if (!strcasecmp(v, window_mode_names[i])) return i;
    static volatile int32_t warned;   // the menu asks on every paint: one line is enough
    if (v && *v && !plat_xchg32(&warned, 1))
        rt_log("gfx: CRAFTED_WINDOW_MODE=%s is not windowed, borderless or fullscreen", v);
    if (!cfg_explicit("CRAFTED_WINDOW_MODE") && !cfg_explicit("CRAFTED_FULLSCREEN")) {
        const char *rl_mode = getenv("RECOMPLAUNCHER_MODE");
        if (rl_mode && !strcasecmp(rl_mode, "bigpicture")) return WINDOW_MODE_BORDERLESS;
    }
    return cfg_bool("CRAFTED_FULLSCREEN") ? WINDOW_MODE_BORDERLESS : WINDOW_MODE_WINDOWED;
}

void gfx_cfg_window_size(int *w, int *h) {
    int x = 0, y = 0;
    if (sscanf(cfg_value("CRAFTED_WINDOW_SIZE"), "%dx%d", &x, &y) != 2 || x < 640 || y < 360 || x > 7680 || y > 4320)
        x = 1920, y = 1080;   // unparsable or out of range: the default
    *w = x;
    *h = y;
}

// The refresh rate of the window's monitor, measured by the back end's window thread when the
// window opens, lands on another monitor or the display mode changes; readers take the stored value.
static volatile int32_t g_rate_mhz;   // millihertz, 0 unknown

void gfx_window_set_refresh(double hz) {
    int32_t mhz = (int32_t)(hz * 1000 + 0.5);
    if (plat_xchg32(&g_rate_mhz, mhz) != mhz) rt_log("gfx: monitor refresh rate %.3f Hz", hz);
}

double gfx_window_refresh_hz(void) { return plat_cas32(&g_rate_mhz, 0, 0) / 1000.0; }

// ---- swapchain and present state (g_pl)
static PlatRMutex g_pl;
static VkSwapchainKHR g_sc;
static VkFormat g_sc_fmt;
static VkPresentModeKHR g_sc_present_mode = VK_PRESENT_MODE_MAX_ENUM_KHR;
static VkExtent2D g_sc_ext;
static uint32_t g_sc_n;
static VkImage g_sc_img[MAX_IMAGES];
static VkSemaphore g_render_done[MAX_IMAGES];
static VkCommandPool g_pool;
static VkCommandBuffer g_cb[FRAMES];
static VkFence g_fence[FRAMES];
static VkSemaphore g_acquire[FRAMES];
static unsigned g_frame;
static int g_capture;
static VkBuffer g_cap_buf;
static VmaAllocation g_cap_alloc;
static uint8_t *g_cap_ptr;
static VkDeviceSize g_cap_size;
static int g_cap_w, g_cap_h, g_cap_valid;
// The host's panel (menu.c), the FPS overlay (fps_overlay.c) and the software keyboard (osk.c), painted on the CPU: a staging buffer for each per frame slot, free
// once its fence is waited.
enum { PANEL_MENU, PANEL_FPS, PANEL_OSK, PANELS };
static VkBuffer g_menu_buf[PANELS][FRAMES];
static VmaAllocation g_menu_alloc[PANELS][FRAMES];
static uint8_t *g_menu_ptr[PANELS][FRAMES];
static VkDeviceSize g_menu_size[PANELS][FRAMES];
// Each panel's last painting, in ordinary (cached) memory: the staging buffers are write-combined host memory, too
// slow for painting to read back, so a panel is painted here and copied over (stage_panel). sig is ui_record's
// signature of the painting; slot_sig that of the copy in each staging buffer, 0 when it holds none.
static struct {
    uint8_t *px;
    size_t cap;
    uint64_t sig, slot_sig[FRAMES];
} g_panel[PANELS];
// vk_present_blit submitted the blit of swapchain image g_flip_idx (g_flip_n 1) and left its present waiting;
// vk_present_flip presents it.
static int g_flip_n;
static uint32_t g_flip_idx;
static volatile int64_t g_shown;   // presents queued since the start (gfx_presents_shown)

// A rebuild never calls vkDeviceWaitIdle: it waits (bounded) for the blits that wrote the old swapchain's images
// (g_fence), then retires the old swapchain and its present wait semaphores. The retired handles are destroyed once
// a frame of the new swapchain has completed the full present cycle (seq > g_sc_n, so its acquire waited for a
// previous present of this swapchain and presentation is past the retired one). At release they go after the idle.
#define MAX_RETIRED 32
#define REBUILD_WAIT_NS 2000000000ull
typedef struct { VkSwapchainKHR sc; VkSemaphore sem[MAX_IMAGES]; uint32_t nsem; } RetiredSwapchain;
static RetiredSwapchain g_retired[MAX_RETIRED];
static int g_retired_n;
static uint32_t g_sc_gen, g_gen_seq;       // swapchain generation and successful present blits in it
static uint32_t g_flip_gen[FRAMES], g_flip_seq[FRAMES];

static void retired_flush(VkCtx *c) {
    for (int i = 0; i < g_retired_n; i++) {
        for (uint32_t j = 0; j < g_retired[i].nsem; j++)
            if (g_retired[i].sem[j]) vkDestroySemaphore(c->device, g_retired[i].sem[j], NULL);
        if (g_retired[i].sc) vkDestroySwapchainKHR(c->device, g_retired[i].sc, NULL);
        memset(&g_retired[i], 0, sizeof g_retired[i]);
    }
    g_retired_n = 0;
}

// ---- vsync
static PlatMutex g_vs_lock = PLAT_MUTEX_INIT;
static uint64_t g_vs_ev[16];
static int g_vs_nev;
static volatile int32_t *g_vs_ctr[4];
static int g_vs_nctr;
static volatile int64_t g_ticks;
static volatile int64_t g_vs_start_ns;
static int g_vs_started;

static void vsync_main(void *arg) {
    (void)arg;
    plat_thread_priority(PLAT_PRIO_HIGHEST);
    uint64_t n = 0;
    for (;;) {
        uint64_t start = (uint64_t)g_vs_start_ns;
        uint64_t due = start + (n + 1) * VSYNC_NS / VSYNC_HZ;
        uint64_t now = kern_now_ns();
        if (now > due + 100000000ull) {                  // the process stalled: restart the schedule, no catch-up burst
            g_vs_start_ns = (int64_t)(now - (n + 1) * VSYNC_NS / VSYNC_HZ);
        } else if (due > now) {
            plat_wait_ns(due - now);
        }
        n++;
        plat_xchg64(&g_ticks, (int64_t)n);
        uint64_t ev[16];
        volatile int32_t *ctr[4];
        int ne, nc;
        plat_mutex_lock_shared(&g_vs_lock);
        ne = g_vs_nev;
        nc = g_vs_nctr;
        memcpy(ev, g_vs_ev, sizeof ev);
        memcpy(ctr, g_vs_ctr, sizeof ctr);
        plat_mutex_unlock_shared(&g_vs_lock);
        for (int i = 0; i < nc; i++) plat_inc32(ctr[i]);
        for (int i = 0; i < ne; i++) kern_signal_system_event(ev[i]);
    }
    return;
}

static void vsync_ensure(void) {
    plat_rmutex_lock(&g_start_lock);
    if (!g_vs_started) {
        g_vs_started = 1;
        g_vs_start_ns = (int64_t)kern_now_ns();
        if (!plat_thread_spawn(vsync_main, NULL, "vsync", 0)) rt_fatal("gfx: cannot start the vsync thread");
    }
    plat_rmutex_unlock(&g_start_lock);
}

void gfx_vsync_bind(uint64_t system_event) {
    plat_mutex_lock(&g_vs_lock);
    int have = 0;
    for (int i = 0; i < g_vs_nev; i++) have |= g_vs_ev[i] == system_event;
    if (!have) {
        if (g_vs_nev == 16) rt_fatal("gfx: more than 16 vsync events");
        g_vs_ev[g_vs_nev++] = system_event;
    }
    plat_mutex_unlock(&g_vs_lock);
    vsync_ensure();
}

void gfx_vsync_bind_counter(volatile int32_t *counter) {
    plat_mutex_lock(&g_vs_lock);
    if (g_vs_nctr == 4) rt_fatal("gfx: more than 4 vsync counters");
    g_vs_ctr[g_vs_nctr++] = counter;
    plat_mutex_unlock(&g_vs_lock);
    vsync_ensure();
}

uint64_t gfx_vsync_ticks(void) { return (uint64_t)plat_cas64(&g_ticks, 0, 0); }
uint64_t gfx_vsync_time_ns(uint64_t tick) { return (uint64_t)g_vs_start_ns + tick * VSYNC_NS / VSYNC_HZ; }

// ---- focus
int gfx_upscaler_failed(void) { return vk_scene_failed(); }
int gfx_window_focused(void) { return g_focused; }
unsigned gfx_window_focus_messages(void) { return (unsigned)g_focus_msgs; }

// ---- swapchain
static const char *g_present_got = "";   // the CRAFTED_VK_PRESENT value of the mode the swapchain got; "" before one

static const char *present_mode_name(VkPresentModeKHR m) {
    switch ((int)m) {
    case VK_PRESENT_MODE_IMMEDIATE_KHR: return "immediate";
    case VK_PRESENT_MODE_MAILBOX_KHR: return "mailbox";
    case VK_PRESENT_MODE_FIFO_KHR: return "fifo";
    case VK_PRESENT_MODE_FIFO_RELAXED_KHR: return "fifo_relaxed";
    case VK_PRESENT_MODE_SHARED_DEMAND_REFRESH_KHR: return "shared_demand_refresh";
    case VK_PRESENT_MODE_SHARED_CONTINUOUS_REFRESH_KHR: return "shared_continuous_refresh";
    case VK_PRESENT_MODE_FIFO_LATEST_READY_EXT: return "fifo_latest_ready";
    default: return "unknown";
    }
}

// NVIDIA's Windows Vulkan driver fixes the present path of a surface at the first swapchain created on it: a
// surface born IMMEDIATE (CRAFTED_VK_PRESENT=immediate) takes the display over like an exclusive flip swapchain,
// and a later display mode change (SDL_SetWindowFullscreenMode -> ChangeDisplaySettingsExW for another
// fullscreen resolution) can hard-hang the whole system: the log stops after "gfx: fullscreen display mode ...",
// frames keep rendering for about a minute, then the machine freezes. Seen 2026-12-26 on the GTX 1650 (driver
// 610.74) with CRAFTED_VK_PRESENT=immediate; a surface first created with mailbox switched fullscreen modes
// fine. A surface born FIFO stays on the composited path even after its swapchain is rebuilt immediate, which
// still runs uncapped. So the first swapchain of a surface is seeded with FIFO and replaced at once by the
// configured mode. That replacement destroys the seed first and creates with no oldSwapchain: NVIDIA's Windows
// driver also mishandles a present mode change handed through oldSwapchain (stretched frames after resizes,
// reported on driver 610.88). g_pl guards g_present_seeded and g_seed_replace.
static int g_present_seeded;   // the surface has had its first swapchain
static int g_seed_replace;     // the next swapchain replaces the seed: destroy it first, no oldSwapchain

#ifdef _WIN32
// CRAFTED_WIN_SEED_FIFO (default 1): seed a new Windows Vulkan surface with FIFO before switching to a non-FIFO
// mode so NVIDIA stays on the composited DWM path.
static int win_seed_fifo_on(void) {
    const char *v = cfg_get("CRAFTED_WIN_SEED_FIFO");
    if (!v || !*v) return 1;
    return strcmp(v, "0") != 0 && !cfg_ci_eq(v, "off") && !cfg_ci_eq(v, "false") && !cfg_ci_eq(v, "no");
}
#endif

static VkPresentModeKHR pick_present_mode(VkPhysicalDevice pd, int seed, int *rebuild) {
    const char *e = cfg_value("CRAFTED_VK_PRESENT");
    VkPresentModeKHR cfg = !strcmp(e, "mailbox") ? VK_PRESENT_MODE_MAILBOX_KHR
                         : !strcmp(e, "immediate") ? VK_PRESENT_MODE_IMMEDIATE_KHR : VK_PRESENT_MODE_FIFO_KHR;
    VkPresentModeKHR want = cfg;
    *rebuild = 0;
#ifdef _WIN32
    if (seed && want != VK_PRESENT_MODE_FIFO_KHR && win_seed_fifo_on()) want = VK_PRESENT_MODE_FIFO_KHR;
#endif
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, g_surface, &n, NULL);
    VkPresentModeKHR m[16];
    if (n > 16) n = 16;
    vkGetPhysicalDeviceSurfacePresentModesKHR(pd, g_surface, &n, m);
    // CRAFTED_TRACE=gfx: every mode the surface offers, each time the list changes
    static char offered_logged[160];
    char offered[160] = "";
    for (uint32_t i = 0; i < n; i++)
        snprintf(offered + strlen(offered), sizeof offered - strlen(offered), "%s%s", i ? " " : "", present_mode_name(m[i]));
    if ((rt_trace & RT_TRACE_GFX) && strcmp(offered, offered_logged)) {
        snprintf(offered_logged, sizeof offered_logged, "%s", offered);
        rt_log("gfx: the surface offers present modes: %s", offered);
    }
    int has[8] = {0};   // by mode for the core modes 0..6; FIFO_LATEST_READY in has[7]
    for (uint32_t i = 0; i < n; i++) {
        if ((uint32_t)m[i] < 7) has[m[i]] = 1;
        if (m[i] == VK_PRESENT_MODE_FIFO_LATEST_READY_EXT) has[7] = 1;
    }
    VkPresentModeKHR got = (uint32_t)want < 7 && has[want] ? want : VK_PRESENT_MODE_FIFO_KHR;
#ifdef __linux__
    // Linux: mailbox (Fast) stays the default, and where the surface lacks it, FIFO_LATEST_READY stands in before
    // fifo. Measured 2026-12-10 with an RTX 4060 (driver 580) and CRAFTED_TRACE=gfx,perf over level_skip.txt:
    // - X11 offers fifo, fifo_relaxed, immediate and fifo_latest_ready, no mailbox. Borderless at 60 Hz with the
    //   30 fps limit, both fifo_latest_ready and fifo showed nearly every frame for exactly 2 refreshes; the odd 1 or 3
    //   came with the game's own hitches. With the 60 limit (the game holds about 43 fps here) the 1% low was 24.8 fps
    //   with fifo and 30.3 with fifo_latest_ready, which, like mailbox, replaces a waiting frame with a newer one.
    // - Gamescope 3.16.23.6 (nested, with its WSI layer, as the Deck's Game Mode runs games) offers mailbox,
    //   fifo_latest_ready and fifo, and never tears: it composites every frame. Mailbox matched fifo at 30 fps
    //   (exit 1% low 28.4 against 27.4) and did better with the 60 limit (48.0 fps mean, 1% low 28.4, against 46.1 and
    //   25.8). So Gamescope needs no default of its own and is not detected. Nested gamescope shows its frames at the
    //   host monitor's refresh whatever its -r, so the 40 and 90 Hz cadence of a Deck is still to be measured on one.
    // fifo_relaxed is not used: at 30 fps on 60 Hz every present comes more than one refresh after the last one, which
    // is the case fifo_relaxed shows at once, mid-scanout, so it would tear on every frame.
    if (want == VK_PRESENT_MODE_MAILBOX_KHR && !has[VK_PRESENT_MODE_MAILBOX_KHR] && has[7] && vk_ctx()->has_fifo_latest_ready)
        got = VK_PRESENT_MODE_FIFO_LATEST_READY_EXT;
#endif
    *rebuild = want != cfg && got == want;
    const char *name = present_mode_name(got);
    __atomic_store_n(&g_present_got, name, __ATOMIC_RELEASE);
    static int logged = -1;   // the mode last logged
    if ((int)got != logged) {
        logged = (int)got;
        rt_log("gfx: present mode %s%s (CRAFTED_VK_PRESENT=%s)", name,
               *rebuild ? " to seed the surface; the next swapchain uses the configured mode" : "", e);
    }
    return got;
}

const char *gfx_window_present_mode(void) { return __atomic_load_n(&g_present_got, __ATOMIC_ACQUIRE); }

// ---- CRAFTED_TRACE=perf: when each present reached the display (VK_KHR_present_wait). The game-side interval (perf.c)
// is when the game presented; this is what the display showed: a frame that stays up for a different number of
// refreshes than its neighbours is judder (30 fps on 40 Hz: 1, 1, 2), one that the display never showed (replaced in
// the mailbox before a refresh) counts as 0 refreshes. A thread waits for each present id in turn; a swapchain rebuild
// detaches it first (shown_detach), since the wait uses the swapchain. Present ids start at 1 on each swapchain.
static PlatMutex g_pw_lock = PLAT_MUTEX_INIT;
static PlatCond g_pw_cv = PLAT_COND_INIT;
static VkSwapchainKHR g_pw_sc;              // the swapchain the thread waits on; 0 none
static uint64_t g_pw_next, g_pw_queued;     // the last id given out (g_pl) and the last one queued (g_pw_lock)
static uint64_t g_pw_done;                  // the last id the thread saw shown
static int g_pw_busy;                       // the thread is in vkWaitForPresentKHR
static PFN_vkWaitForPresentKHR g_pw_fn;

#define SHOWN_BINS 1024   // 0.25 ms bins up to 256 ms, as perf.c's frame-time summary
static struct {
    uint64_t last, n, sum, max, min, refreshes[6], changes, prev_r;   // window: refreshes per frame 0..4, 5 or more
    uint64_t dropped, held, phase_n;
    double phase_sum_ns, phase_max_ns;
    uint32_t win_hist[SHOWN_BINS];
    uint64_t all_n, all_sum, all_max, all_refreshes[6], all_changes;
    uint64_t all_dropped, all_held, all_phase_n;
    double all_phase_sum_ns, all_phase_max_ns;
    uint32_t hist[SHOWN_BINS];
} g_sh;

static double shown_hist_pct_ms(const uint32_t hist[SHOWN_BINS], uint64_t total, int pct) {
    if (!total) return 0.0;
    uint64_t rank = (total * (uint64_t)pct + 99ull) / 100ull;
    if (rank < 1) rank = 1;
    uint64_t acc = 0;
    for (int b = 0; b < SHOWN_BINS; b++) {
        acc += hist[b];
        if (acc >= rank) return (double)(b + 1) * 0.25;
    }
    return (double)SHOWN_BINS * 0.25;
}

static void shown_record(uint64_t now) {
    uint64_t d = g_sh.last ? now - g_sh.last : 0;
    int first = !g_sh.last;
    g_sh.last = now;
    if (first) return;
    double hz = gfx_window_refresh_hz();
    uint64_t r_raw = hz > 0 ? (uint64_t)(d * hz / 1e9 + 0.5) : 0;
    uint64_t r = r_raw > 5 ? 5 : r_raw;
    if (g_sh.n && hz > 0 && r != g_sh.prev_r) g_sh.changes++, g_sh.all_changes++;
    g_sh.prev_r = r;
    g_sh.n++, g_sh.sum += d;
    if (d > g_sh.max) g_sh.max = d;
    if (!g_sh.min || d < g_sh.min) g_sh.min = d;
    g_sh.all_n++, g_sh.all_sum += d;
    if (d > g_sh.all_max) g_sh.all_max = d;
    if (hz > 0) {
        g_sh.refreshes[r]++, g_sh.all_refreshes[r]++;
        if (r_raw == 0) g_sh.dropped++, g_sh.all_dropped++;
        double target_hz = frame_limit_hz();
        if (target_hz == 0.0) target_hz = (double)game_native_hz();
        uint64_t exp_r = (target_hz > 0.0 && !isinf(target_hz)) ? (uint64_t)(hz / target_hz + 0.5) : 1;
        if (exp_r < 1) exp_r = 1;
        if (r_raw > exp_r) g_sh.held++, g_sh.all_held++;
        double refresh_ns = 1e9 / hz;
        double rem = fmod((double)d, refresh_ns);
        double phase_ns = rem < refresh_ns - rem ? rem : refresh_ns - rem;
        g_sh.phase_sum_ns += phase_ns;
        g_sh.all_phase_sum_ns += phase_ns;
        if (phase_ns > g_sh.phase_max_ns) g_sh.phase_max_ns = phase_ns;
        if (phase_ns > g_sh.all_phase_max_ns) g_sh.all_phase_max_ns = phase_ns;
        g_sh.phase_n++;
        g_sh.all_phase_n++;
    }
    uint64_t b = d / 250000ull;
    uint32_t bi = (uint32_t)(b < SHOWN_BINS ? b : SHOWN_BINS - 1);
    g_sh.win_hist[bi]++;
    g_sh.hist[bi]++;
    if (g_sh.n < 60) return;
    double p50 = shown_hist_pct_ms(g_sh.win_hist, g_sh.n, 50);
    double p99 = shown_hist_pct_ms(g_sh.win_hist, g_sh.n, 99);
    double phase_avg = g_sh.phase_n ? (g_sh.phase_sum_ns / 1e6) / (double)g_sh.phase_n : 0.0;
    double phase_max = g_sh.phase_max_ns / 1e6;
    rt_log("shown: %llu presents: interval avg %.2f ms min %.2f p50 %.2f p99 %.2f max %.2f (%.1f fps); "
           "dropped %llu held %llu; phase avg %.2f max %.2f ms; "
           "refreshes per frame at %.2f Hz: 0:%llu 1:%llu 2:%llu 3:%llu 4:%llu 5+:%llu; changes %llu",
           (unsigned long long)g_sh.n, g_sh.sum / 1e6 / g_sh.n, g_sh.min / 1e6, p50, p99, g_sh.max / 1e6,
           g_sh.n * 1e9 / g_sh.sum,
           (unsigned long long)g_sh.dropped, (unsigned long long)g_sh.held,
           phase_avg, phase_max, hz,
           (unsigned long long)g_sh.refreshes[0], (unsigned long long)g_sh.refreshes[1],
           (unsigned long long)g_sh.refreshes[2], (unsigned long long)g_sh.refreshes[3],
           (unsigned long long)g_sh.refreshes[4], (unsigned long long)g_sh.refreshes[5],
           (unsigned long long)g_sh.changes);
    g_sh.n = g_sh.sum = g_sh.max = g_sh.min = g_sh.changes = 0;
    g_sh.dropped = g_sh.held = g_sh.phase_n = 0;
    g_sh.phase_sum_ns = g_sh.phase_max_ns = 0.0;
    memset(g_sh.refreshes, 0, sizeof g_sh.refreshes);
    memset(g_sh.win_hist, 0, sizeof g_sh.win_hist);
}

// The run's shown intervals at exit (vk_backend.c gfx_exit_log): mean, 1% low (the slowest 1% of intervals),
// p50, p99, max, dropped/held counts and refresh phase jitter.
void gfx_present_shown_log(void) {
    static volatile int32_t done;
    if (plat_xchg32(&done, 1)) return;
    plat_mutex_lock(&g_pw_lock);
    if (g_sh.all_n && g_sh.all_sum) {
        uint64_t cut = (g_sh.all_n + 99) / 100, acc = 0, low = 0;
        for (int b = SHOWN_BINS - 1; b >= 0; b--) {
            acc += g_sh.hist[b];
            if (acc >= cut) { low = (uint64_t)(b + 1) * 250000ull; break; }
        }
        double p50 = shown_hist_pct_ms(g_sh.hist, g_sh.all_n, 50);
        double p99 = shown_hist_pct_ms(g_sh.hist, g_sh.all_n, 99);
        double phase_avg = g_sh.all_phase_n ? (g_sh.all_phase_sum_ns / 1e6) / (double)g_sh.all_phase_n : 0.0;
        double phase_max = g_sh.all_phase_max_ns / 1e6;
        rt_log("shown: run: %llu presents, mean %.1f fps, 1%% low %.1f fps, p50 %.2f p99 %.2f max %.2f ms; "
               "dropped %llu held %llu; phase avg %.2f max %.2f ms; "
               "refreshes per frame 0:%llu 1:%llu 2:%llu 3:%llu 4:%llu 5+:%llu; changes %llu",
               (unsigned long long)g_sh.all_n, g_sh.all_n * 1e9 / g_sh.all_sum, low ? 1e9 / low : 0.0,
               p50, p99, g_sh.all_max / 1e6,
               (unsigned long long)g_sh.all_dropped, (unsigned long long)g_sh.all_held,
               phase_avg, phase_max,
               (unsigned long long)g_sh.all_refreshes[0], (unsigned long long)g_sh.all_refreshes[1],
               (unsigned long long)g_sh.all_refreshes[2], (unsigned long long)g_sh.all_refreshes[3],
               (unsigned long long)g_sh.all_refreshes[4], (unsigned long long)g_sh.all_refreshes[5],
               (unsigned long long)g_sh.all_changes);
    }
    plat_mutex_unlock(&g_pw_lock);
}

static void shown_main(void *arg) {
    (void)arg;
    VkDevice dev = vk_ctx()->device;
    plat_mutex_lock(&g_pw_lock);
    for (;;) {
        while (!g_pw_sc || g_pw_done >= g_pw_queued) plat_cond_wait(&g_pw_cv, &g_pw_lock);
        VkSwapchainKHR sc = g_pw_sc;
        uint64_t id = g_pw_done + 1;
        g_pw_busy = 1;
        plat_mutex_unlock(&g_pw_lock);
        VkResult r = g_pw_fn(dev, sc, id, 100000000ull);   // bounded: a rebuild waits for this call
        uint64_t now = kern_now_ns();
        plat_mutex_lock(&g_pw_lock);
        g_pw_busy = 0;
        plat_cond_broadcast(&g_pw_cv);
        if (sc != g_pw_sc) continue;   // detached meanwhile
        if (r == VK_SUCCESS) {
            g_pw_done = id;
            shown_record(now);
        } else if (r != VK_TIMEOUT) {
            rt_log("shown: vkWaitForPresentKHR failed (%d); no more shown lines on this swapchain", (int)r);
            g_pw_sc = VK_NULL_HANDLE;
        }
    }
}

// g_pl held: present id `id` went out on g_sc.
static void shown_queued(uint64_t id) {
    g_pw_next = id;
    plat_mutex_lock(&g_pw_lock);
    g_pw_queued = id;
    plat_cond_broadcast(&g_pw_cv);
    plat_mutex_unlock(&g_pw_lock);
}

// g_pl held, before g_sc is destroyed or replaced: the thread lets go of it. sc: the swapchain to wait on next (0 none).
static void shown_attach(VkSwapchainKHR sc) {
    VkCtx *c = vk_ctx();
    if (!c || !c->has_present_wait) return;
    plat_mutex_lock(&g_pw_lock);
    if (!g_pw_fn) {
        g_pw_fn = (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(c->device, "vkWaitForPresentKHR");
        if (!g_pw_fn || !plat_thread_spawn(shown_main, NULL, "present wait", 0)) {
            rt_log("shown: no present wait thread");
            c->has_present_wait = 0;
            plat_mutex_unlock(&g_pw_lock);
            return;
        }
    }
    g_pw_sc = VK_NULL_HANDLE;
    while (g_pw_busy) plat_cond_wait(&g_pw_cv, &g_pw_lock);
    g_pw_sc = sc;
    g_pw_next = g_pw_queued = g_pw_done = 0;
    g_sh.last = 0;   // the gap across a rebuild is not an interval
    plat_mutex_unlock(&g_pw_lock);
}

// Queues the present of the blit vk_present_blit left waiting (g_pl held).
static void flip_one(void) {
    if (!g_flip_n) return;
    if (plat_cas32(&g_closing, 0, 0)) {
        g_flip_n = 0;
        return;
    }
    plat_inc32(&g_present_inflight);
    if (plat_cas32(&g_closing, 0, 0)) {
        g_flip_n = 0;
        plat_dec32(&g_present_inflight);
        return;
    }
    uint32_t idx = g_flip_idx;
    g_flip_n = 0;
    // A minimized, occluded or zero-sized window has no surface to present to: drop the pending present and let the
    // rebuild path make a fresh swapchain when the window is visible again.
    if (!g_sc || wsys_minimized()) {
        plat_xchg32(&g_dirty, 1);
        plat_dec32(&g_present_inflight);
        return;
    }
    VkCtx *c = vk_ctx();
    VkPresentInfoKHR pi = {.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1,
                           .pWaitSemaphores = &g_render_done[idx], .swapchainCount = 1, .pSwapchains = &g_sc,
                           .pImageIndices = &idx};
    uint64_t pid = c->has_present_wait ? g_pw_next + 1 : 0;
    VkPresentIdKHR pids = {.sType = VK_STRUCTURE_TYPE_PRESENT_ID_KHR, .swapchainCount = 1, .pPresentIds = &pid};
    if (pid) pi.pNext = &pids;
    vk_queue_lock();
    VkResult r = vkQueuePresentKHR(c->gfx_queue, &pi);
    vk_queue_unlock();
    if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) {
        if (pid) shown_queued(pid);
        plat_xchg64(&g_last_present_ns, (int64_t)kern_now_ns());
    }
    vk_device_fault_report(r);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR || r == VK_ERROR_SURFACE_LOST_KHR)
        plat_xchg32(&g_dirty, 1);
    __atomic_add_fetch(&g_shown, 1, __ATOMIC_RELAXED);
    plat_dec32(&g_present_inflight);
}

uint64_t gfx_presents_shown(void) { return (uint64_t)__atomic_load_n(&g_shown, __ATOMIC_RELAXED); }

// The blit left waiting goes out (g_pl held): before a swapchain rebuild and before the next blit; the device release
// drops it.
static void flip_locked(void) { flip_one(); }

static void free_capture(void) {
    VkCtx *c = vk_ctx();
    if (g_cap_buf && c) vmaDestroyBuffer(c->vma, g_cap_buf, g_cap_alloc);
    g_cap_buf = VK_NULL_HANDLE;
    g_cap_ptr = NULL;
    g_cap_size = 0;
    g_cap_valid = 0;
}

static int build_swapchain(void) {
    flip_locked();   // the acquired image goes out before its swapchain is replaced
    if (wsys_minimized()) {
        plat_xchg32(&g_dirty, 1);
        return 0;
    }
    VkCtx *c = vk_ctx();
    VkSurfaceCapabilitiesKHR caps;
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(c->phys, g_surface, &caps) != VK_SUCCESS) return 0;
    int cw = 0, ch = 0;
    wsys_client_size(&cw, &ch);
    if (cw <= 0 || ch <= 0) return 0;
    VkExtent2D ext = caps.currentExtent.width != UINT32_MAX ? caps.currentExtent
                                                            : (VkExtent2D){(uint32_t)cw, (uint32_t)ch};
    if (!ext.width || !ext.height) return 0;
    uint32_t nf = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(c->phys, g_surface, &nf, NULL);
    VkSurfaceFormatKHR fmts[64];
    if (nf > 64) nf = 64;
    vkGetPhysicalDeviceSurfaceFormatsKHR(c->phys, g_surface, &nf, fmts);
    if (!nf) return 0;
    // UNORM: the blit writes the bytes the game wrote (no sRGB encode).
    VkSurfaceFormatKHR sf = fmts[0];
    int found = 0;
    for (uint32_t i = 0; i < nf && !found; i++)
        if (fmts[i].format == VK_FORMAT_R8G8B8A8_UNORM && fmts[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { sf = fmts[i]; found = 1; }
    for (uint32_t i = 0; i < nf && !found; i++)
        if (fmts[i].format == VK_FORMAT_B8G8R8A8_UNORM && fmts[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { sf = fmts[i]; found = 1; }
    uint32_t count = caps.minImageCount + 1;
    if (caps.maxImageCount && count > caps.maxImageCount) count = caps.maxImageCount;
    if (count < FRAMES && (!caps.maxImageCount || FRAMES <= caps.maxImageCount)) count = FRAMES;
    if (count > 8) count = 8;

    int seed = 0, rebuild = 0;
#ifdef _WIN32
    seed = !g_present_seeded;   // the first swapchain of a surface: see g_present_seeded
#endif
    VkSwapchainKHR old = g_sc;
    uint32_t old_n = g_sc_n;
    int had_old = old != VK_NULL_HANDLE;
    if (old) {
        // Bounded wait for the present blits that wrote the old swapchain's images. No vkDeviceWaitIdle under the
        // queue lock: the old swapchain is retired through oldSwapchain and its semaphores are destroyed later.
        VkResult wr = vkWaitForFences(c->device, FRAMES, g_fence, VK_TRUE, REBUILD_WAIT_NS);
        if (wr != VK_SUCCESS) {
            static int32_t logged;
            if (!plat_xchg32(&logged, 1))
                rt_log("gfx: swapchain rebuild deferred: present blits not idle (%d)", (int)wr);
            plat_xchg32(&g_dirty, 1);
            return 0;
        }
    }
    VkPresentModeKHR pm = pick_present_mode(c->phys, seed, &rebuild);
    int destroy_first = 0;
#ifdef _WIN32
    int mode_changed = old && g_sc_present_mode != VK_PRESENT_MODE_MAX_ENUM_KHR && pm != g_sc_present_mode;
    destroy_first = old && (g_seed_replace || mode_changed);
#endif
    if (old && !destroy_first && g_retired_n >= MAX_RETIRED) {
        plat_xchg32(&g_dirty, 1);
        return 0;
    }
    shown_attach(VK_NULL_HANDLE);   // the old swapchain is retired by the create below
    if (destroy_first) {
        // The seed's or previous mode's presentation must be done before it and its semaphores are destroyed: the
        // configured swapchain is then created without oldSwapchain (NVIDIA's Windows driver needs it gone; see above).
        vk_queue_lock();
        vkQueueWaitIdle(c->gfx_queue);
        vk_queue_unlock();
        retired_flush(c);   // the queue is idle: retired swapchains on g_surface go before the new one is created
        for (uint32_t i = 0; i < old_n && i < MAX_IMAGES; i++)
            vkDestroySemaphore(c->device, g_render_done[i], NULL);
        vkDestroySwapchainKHR(c->device, old, NULL);
        g_sc = old = VK_NULL_HANDLE;
        g_sc_n = old_n = 0;
        g_sc_present_mode = VK_PRESENT_MODE_MAX_ENUM_KHR;
        g_seed_replace = 0;
    }
    VkSwapchainCreateInfoKHR ci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
        .surface = g_surface, .minImageCount = count,
        .imageFormat = sf.format, .imageColorSpace = sf.colorSpace, .imageExtent = ext, .imageArrayLayers = 1,
        .imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,   // blit target, capture source
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, .preTransform = caps.currentTransform,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, .presentMode = pm, .clipped = VK_TRUE,
        .oldSwapchain = old};
    VkSwapchainKHR new_sc = VK_NULL_HANDLE;
    VkResult r = vkCreateSwapchainKHR(c->device, &ci, NULL, &new_sc);
    if (r != VK_SUCCESS) {
        rt_log("gfx: vkCreateSwapchainKHR failed (%d)", (int)r);
        if (old && !destroy_first) shown_attach(old);
        plat_xchg32(&g_dirty, 1);
        return 0;
    }
    uint32_t new_n = MAX_IMAGES;
    VkImage new_img[MAX_IMAGES];
    VkResult ir = vkGetSwapchainImagesKHR(c->device, new_sc, &new_n, new_img);
    if (ir != VK_SUCCESS || new_n == 0 || new_n > MAX_IMAGES) {
        rt_log("gfx: vkGetSwapchainImagesKHR failed (%d, %u images)", (int)ir, new_n);
        vkDestroySwapchainKHR(c->device, new_sc, NULL);
        if (old && !destroy_first) shown_attach(old);
        plat_xchg32(&g_dirty, 1);
        return 0;
    }
    VkSemaphore new_sem[MAX_IMAGES];
    VkSemaphoreCreateInfo semi = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    uint32_t made = 0;
    for (; made < new_n; made++) {
        new_sem[made] = VK_NULL_HANDLE;
        if (vkCreateSemaphore(c->device, &semi, NULL, &new_sem[made]) != VK_SUCCESS) break;
    }
    if (made != new_n) {
        rt_log("gfx: vkCreateSemaphore failed (%u of %u)", made, new_n);
        for (uint32_t i = 0; i < made; i++) vkDestroySemaphore(c->device, new_sem[i], NULL);
        vkDestroySwapchainKHR(c->device, new_sc, NULL);
        if (old && !destroy_first) shown_attach(old);
        plat_xchg32(&g_dirty, 1);
        return 0;
    }
    if (old && !destroy_first) {
        RetiredSwapchain *rt = &g_retired[g_retired_n++];
        memset(rt, 0, sizeof *rt);
        rt->sc = old;
        rt->nsem = old_n < MAX_IMAGES ? old_n : MAX_IMAGES;
        for (uint32_t i = 0; i < rt->nsem; i++) rt->sem[i] = g_render_done[i];
    }
    g_sc = new_sc;
    g_sc_fmt = sf.format;
    g_sc_ext = ext;
    g_sc_n = new_n;
    for (uint32_t i = 0; i < new_n; i++) {
        g_sc_img[i] = new_img[i];
        g_render_done[i] = new_sem[i];
    }
    g_sc_gen++;
    g_gen_seq = 0;
    g_sc_present_mode = pm;
    rt_log("gfx: swapchain gen=%u %ux%u format=%d mode=%s (old=%s)",
           g_sc_gen, g_sc_ext.width, g_sc_ext.height, (int)g_sc_fmt, present_mode_name(pm),
           destroy_first ? "destroyed-first" : (had_old ? "retired" : "none"));
    for (int i = 0; i < FRAMES; i++) g_flip_gen[i] = g_flip_seq[i] = 0;
    shown_attach(g_sc);
    free_capture();
#ifdef _WIN32
    g_present_seeded = 1;
    // The seeded FIFO swapchain is only there to pick the surface's present path: the next present replaces it
    // without an oldSwapchain and the configured mode still runs without waiting for the display.
    if (rebuild) {
        g_seed_replace = 1;
        plat_xchg32(&g_dirty, 1);
    }
#endif
    return 1;
}

// Returns 1 with a usable swapchain, 0 when the window has no area (minimised). Called with g_pl held. The stale mark
// goes before the surface is read: a resize during the build keeps it. The switch to fullscreen at start lands there
// on the window thread, and the driver does not report the swapchain as out of date.
static int create_swapchain(void) {
    plat_xchg32(&g_dirty, 0);
    if (build_swapchain()) {
        gfx_res_apply();   // the render scale follows the window: each new swapchain re-reads it
        return 1;
    }
    plat_xchg32(&g_dirty, 1);
    return 0;
}

static void sync_barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 s0,
                         VkAccessFlags2 a0, VkPipelineStageFlags2 s1, VkAccessFlags2 a1) {
    VkImageMemoryBarrier2 b = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2, .srcStageMask = s0, .srcAccessMask = a0,
                               .dstStageMask = s1, .dstAccessMask = a1, .oldLayout = from, .newLayout = to,
                               .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                               .image = img, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VkDependencyInfo d = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &b};
    vkCmdPipelineBarrier2(cb, &d);
}

// Swapchain images support transfers, but need not support storage. Keep a device-local scratch
// buffer per in-flight slot and run the color pass only when a setting differs from neutral.
typedef struct { float row[3][4]; uint32_t stride; } ColorParams;
static struct {
    int tried;
    VkPipeline pipeline;
    VkPipelineLayout layout;
    VkDescriptorSetLayout set;
    PFN_vkCmdPushDescriptorSetKHR push;
    VkBuffer buf[FRAMES];
    VmaAllocation alloc[FRAMES];
    VkDeviceSize size[FRAMES];
} color;

static void free_color(VkCtx *c) {
    for (int i = 0; i < FRAMES; i++)
        if (color.buf[i]) vmaDestroyBuffer(c->vma, color.buf[i], color.alloc[i]);
    vkDestroyPipeline(c->device, color.pipeline, NULL);
    vkDestroyPipelineLayout(c->device, color.layout, NULL);
    vkDestroyDescriptorSetLayout(c->device, color.set, NULL);
    memset(&color, 0, sizeof color);
}

static int color_init(VkDevice device) {
    color.tried = 1;
    color.push = (PFN_vkCmdPushDescriptorSetKHR)vkGetDeviceProcAddr(device, "vkCmdPushDescriptorSetKHR");
    VkDescriptorSetLayoutBinding binding = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL};
    VkDescriptorSetLayoutCreateInfo set = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR, .bindingCount = 1, .pBindings = &binding};
    VkPushConstantRange range = {VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ColorParams)};
    VkPipelineLayoutCreateInfo layout = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1, .pSetLayouts = &color.set, .pushConstantRangeCount = 1, .pPushConstantRanges = &range};
    VkShaderModuleCreateInfo module = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = sizeof color_shader, .pCode = color_shader};
    VkShaderModule shader;
    if (!color.push || vkCreateDescriptorSetLayout(device, &set, NULL, &color.set) != VK_SUCCESS ||
        vkCreatePipelineLayout(device, &layout, NULL, &color.layout) != VK_SUCCESS ||
        vkCreateShaderModule(device, &module, NULL, &shader) != VK_SUCCESS) return 0;
    VkComputePipelineCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .layout = color.layout,
        .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                  .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = shader, .pName = "main"}};
    VkResult result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &ci, NULL, &color.pipeline);
    vkDestroyShaderModule(device, shader, NULL);
    return result == VK_SUCCESS;
}

static void calibrate(VkCommandBuffer cb, VkImage dst, unsigned slot) {
    int b = cfg_int("CRAFTED_BRIGHTNESS"), s = cfg_int("CRAFTED_SATURATION");
    if (b == 100 && s == 100) return;
    int bgra = g_sc_fmt == VK_FORMAT_B8G8R8A8_UNORM || g_sc_fmt == VK_FORMAT_B8G8R8A8_SRGB;
    if (!bgra && g_sc_fmt != VK_FORMAT_R8G8B8A8_UNORM && g_sc_fmt != VK_FORMAT_R8G8B8A8_SRGB) return;
    VkCtx *c = vk_ctx();
    if (!color.tried && !color_init(c->device)) rt_log("gfx: color pipeline unavailable");
    if (!color.pipeline) return;
    ColorParams p = {.stride = (g_sc_ext.width + 63u) & ~63u};
    VkDeviceSize bytes = (VkDeviceSize)p.stride * g_sc_ext.height * 4;
    if (bytes > c->props.limits.maxStorageBufferRange) return;
    if (bytes > color.size[slot]) {
        VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = bytes,
            .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
        VmaAllocationCreateInfo ai = {.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE};
        if (color.buf[slot]) vmaDestroyBuffer(c->vma, color.buf[slot], color.alloc[slot]);
        color.size[slot] = 0;
        color.buf[slot] = VK_NULL_HANDLE;
        if (vmaCreateBuffer(c->vma, &bi, &ai, &color.buf[slot], &color.alloc[slot], NULL) != VK_SUCCESS) return;
        color.size[slot] = bytes;
        rt_log("gfx: color pass %ux%u, brightness %d, saturation %d", g_sc_ext.width, g_sc_ext.height, b, s);
    }
    float gain = (b < 50 ? 50 : b > 150 ? 150 : b) * 0.01f;
    float sat = (s < 0 ? 0 : s > 150 ? 150 : s) * 0.01f;
    const float luma[] = {0.2126f, 0.7152f, 0.0722f};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) p.row[i][j] = gain * ((i == j ? sat : 0) + (1 - sat) * luma[bgra ? 2 - j : j]);
    VkBufferImageCopy copy = {.bufferRowLength = p.stride, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                              .imageExtent = {g_sc_ext.width, g_sc_ext.height, 1}};
    VkDescriptorBufferInfo buffer = {color.buf[slot], 0, bytes};
    VkWriteDescriptorSet write = {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &buffer};
    const VkImageLayout src = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    const VkPipelineStageFlags2 transfer = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    sync_barrier(cb, dst, target, src, transfer, VK_ACCESS_2_TRANSFER_WRITE_BIT, transfer, VK_ACCESS_2_TRANSFER_READ_BIT);
    vkCmdCopyImageToBuffer(cb, dst, src, buffer.buffer, 1, &copy);
    VkMemoryBarrier before = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                              .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &before, 0, NULL, 0, NULL);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, color.pipeline);
    color.push(cb, VK_PIPELINE_BIND_POINT_COMPUTE, color.layout, 0, 1, &write);
    vkCmdPushConstants(cb, color.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p, &p);
    vkCmdDispatch(cb, p.stride / 64, g_sc_ext.height, 1);
    VkMemoryBarrier after = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
                             .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &after, 0, NULL, 0, NULL);
    sync_barrier(cb, dst, src, target, transfer, 0, transfer, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdCopyBufferToImage(cb, buffer.buffer, dst, target, 1, &copy);
}

static void free_menu_buffers(void) {
    VkCtx *c = vk_ctx();
    for (int k = 0; k < PANELS; k++)
        for (int i = 0; i < FRAMES; i++) {
            if (g_menu_buf[k][i] && c) vmaDestroyBuffer(c->vma, g_menu_buf[k][i], g_menu_alloc[k][i]);
            g_menu_buf[k][i] = VK_NULL_HANDLE;
            g_menu_ptr[k][i] = NULL;
            g_menu_size[k][i] = 0;
            g_panel[k].slot_sig[i] = 0;
        }
}

static int ensure_menu_buffer(int k, unsigned slot, VkDeviceSize need) {
    if (g_menu_buf[k][slot] && g_menu_size[k][slot] >= need) return 1;
    VkCtx *c = vk_ctx();
    if (g_menu_buf[k][slot]) vmaDestroyBuffer(c->vma, g_menu_buf[k][slot], g_menu_alloc[k][slot]);
    g_menu_buf[k][slot] = VK_NULL_HANDLE;
    g_menu_ptr[k][slot] = NULL;
    g_menu_size[k][slot] = 0;
    g_panel[k].slot_sig[slot] = 0;
    VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = need,
                            .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};   // blend_panel reads it
    VmaAllocationCreateInfo ai = {.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST,
                                  .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT};
    VmaAllocationInfo info;
    if (vmaCreateBuffer(c->vma, &bi, &ai, &g_menu_buf[k][slot], &g_menu_alloc[k][slot], &info) != VK_SUCCESS) {
        g_menu_buf[k][slot] = VK_NULL_HANDLE;
        return 0;
    }
    g_menu_ptr[k][slot] = info.pMappedData;
    g_menu_size[k][slot] = need;
    return g_menu_ptr[k][slot] != NULL;
}

// Puts panel k, w x h pixels painted by paint (menu_paint, osk_paint or fps_overlay_paint), in its staging buffer for
// frame slot. Painting a panel at the window's resolution takes milliseconds, too long for every frame, so the panel's
// painting is first only recorded (ui_record), which is quick: it is painted again only when that differs from its last
// painting, and copied to the staging buffer only when the buffer does not hold it yet.
static int stage_panel(int k, unsigned slot, void (*paint)(uint8_t *, int, int, int), int w, int h, int bgra) {
    size_t bytes = (size_t)w * h * 4;
    if (!ensure_menu_buffer(k, slot, bytes)) return 0;
    uint64_t sig = 0xcbf29ce484222325ull ^ ((uint64_t)w << 32 | (uint64_t)h << 1 | (uint64_t)bgra);
    ui_record(&sig);
    paint(NULL, w, h, bgra);
    ui_record(NULL);
    if (!sig) sig = 1;   // 0 marks a staging buffer holding nothing
    if (sig != g_panel[k].sig || !g_panel[k].px) {
        if (bytes > g_panel[k].cap) {
            free(g_panel[k].px);
            g_panel[k].px = malloc(bytes);
            g_panel[k].cap = g_panel[k].px ? bytes : 0;
            if (!g_panel[k].px) return 0;
        }
        paint(g_panel[k].px, w, h, bgra);
        g_panel[k].sig = sig;
    }
    if (g_panel[k].slot_sig[slot] != sig) {
        memcpy(g_menu_ptr[k][slot], g_panel[k].px, bytes);
        g_panel[k].slot_sig[slot] = sig;
    }
    return 1;
}

// Copies panel k's staging buffer, mw x mh, to (x, y) of swapchain image dst (TRANSFER_DST layout).
static void copy_panel(VkCommandBuffer cb, VkImage dst, int k, unsigned slot, int x, int y, int mw, int mh) {
    vmaFlushAllocation(vk_ctx()->vma, g_menu_alloc[k][slot], 0, VK_WHOLE_SIZE);
    sync_barrier(cb, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                 VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy bc = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                            .imageOffset = {x, y, 0}, .imageExtent = {(uint32_t)mw, (uint32_t)mh, 1}};
    vkCmdCopyBufferToImage(cb, g_menu_buf[k][slot], dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bc);
}

// The panels' blend (panel_blend.comp). The CPU paints a panel with premultiplied alpha (ui_paint.c); a region of the
// swapchain image goes to a device-local buffer, the shader darkens it by dim and blends the panel's staging buffer
// over it, and the region goes back. The region is the whole image when the panel dims the game, else the panel's own
// rectangle. Without push descriptors, or with an image too big for a storage buffer, the panel is copied in as it is
// (copy_panel): its round corners and translucency then show black.
typedef struct { int32_t panel[4]; uint32_t stride, width, rows; float dim; } BlendParams;
static struct {
    int tried;
    VkPipeline pipeline;
    VkPipelineLayout layout;
    VkDescriptorSetLayout set;
    PFN_vkCmdPushDescriptorSetKHR push;
    VkBuffer buf[PANELS][FRAMES];   // a panel's own, so one frame's panels never share (or reallocate) one
    VmaAllocation alloc[PANELS][FRAMES];
    VkDeviceSize size[PANELS][FRAMES];
} blend;

static void free_blend(VkCtx *c) {
    for (int k = 0; k < PANELS; k++)
        for (int i = 0; i < FRAMES; i++)
            if (blend.buf[k][i]) vmaDestroyBuffer(c->vma, blend.buf[k][i], blend.alloc[k][i]);
    vkDestroyPipeline(c->device, blend.pipeline, NULL);
    vkDestroyPipelineLayout(c->device, blend.layout, NULL);
    vkDestroyDescriptorSetLayout(c->device, blend.set, NULL);
    memset(&blend, 0, sizeof blend);
}

static int blend_init(VkDevice device) {
    blend.tried = 1;
    blend.push = (PFN_vkCmdPushDescriptorSetKHR)vkGetDeviceProcAddr(device, "vkCmdPushDescriptorSetKHR");
    VkDescriptorSetLayoutBinding bindings[2] = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL},
                                                {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}};
    VkDescriptorSetLayoutCreateInfo set = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR, .bindingCount = 2, .pBindings = bindings};
    VkPushConstantRange range = {VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(BlendParams)};
    VkPipelineLayoutCreateInfo layout = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1, .pSetLayouts = &blend.set, .pushConstantRangeCount = 1, .pPushConstantRanges = &range};
    VkShaderModuleCreateInfo module = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = sizeof panel_blend_spv, .pCode = panel_blend_spv};
    VkShaderModule shader;
    if (!blend.push || vkCreateDescriptorSetLayout(device, &set, NULL, &blend.set) != VK_SUCCESS ||
        vkCreatePipelineLayout(device, &layout, NULL, &blend.layout) != VK_SUCCESS ||
        vkCreateShaderModule(device, &module, NULL, &shader) != VK_SUCCESS) return 0;
    VkComputePipelineCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .layout = blend.layout,
        .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                  .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = shader, .pName = "main"}};
    VkResult result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &ci, NULL, &blend.pipeline);
    vkDestroyShaderModule(device, shader, NULL);
    return result == VK_SUCCESS;
}

// Blends panel k's staging buffer, mw x mh, over (x, y) of swapchain image dst (TRANSFER_DST layout), the image
// darkened by dim (1: left as it is) where the panel asks for it.
static void blend_panel(VkCommandBuffer cb, VkImage dst, int k, unsigned slot, int x, int y, int mw, int mh, float dim) {
    VkCtx *c = vk_ctx();
    if (!blend.tried && !blend_init(c->device)) rt_log("gfx: panel blend unavailable, panels are copied opaque");
    int rx = 0, ry = 0, rw = (int)g_sc_ext.width, rh = (int)g_sc_ext.height;
    VkDeviceSize limit = c->props.limits.maxStorageBufferRange;
    if (dim >= 1 || (VkDeviceSize)((rw + 63) & ~63) * rh * 4 > limit) rx = x, ry = y, rw = mw, rh = mh, dim = 1;
    BlendParams p = {{x - rx, y - ry, mw, mh}, ((uint32_t)rw + 63u) & ~63u, (uint32_t)rw, (uint32_t)rh, dim};
    VkDeviceSize bytes = (VkDeviceSize)p.stride * p.rows * 4;
    if (blend.pipeline && bytes <= limit && bytes > blend.size[k][slot]) {
        VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = bytes,
            .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
        VmaAllocationCreateInfo ai = {.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE};
        if (blend.buf[k][slot]) vmaDestroyBuffer(c->vma, blend.buf[k][slot], blend.alloc[k][slot]);
        blend.size[k][slot] = 0;
        blend.buf[k][slot] = VK_NULL_HANDLE;
        if (vmaCreateBuffer(c->vma, &bi, &ai, &blend.buf[k][slot], &blend.alloc[k][slot], NULL) == VK_SUCCESS)
            blend.size[k][slot] = bytes;
    }
    if (!blend.pipeline || bytes > blend.size[k][slot]) {
        copy_panel(cb, dst, k, slot, x, y, mw, mh);
        return;
    }
    vmaFlushAllocation(c->vma, g_menu_alloc[k][slot], 0, VK_WHOLE_SIZE);
    VkBufferImageCopy copy = {.bufferRowLength = p.stride, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                              .imageOffset = {rx, ry, 0}, .imageExtent = {(uint32_t)rw, (uint32_t)rh, 1}};
    VkDescriptorBufferInfo region = {blend.buf[k][slot], 0, bytes}, panel = {g_menu_buf[k][slot], 0, (VkDeviceSize)mw * mh * 4};
    VkWriteDescriptorSet writes[2] = {
        {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 0, .descriptorCount = 1,
         .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &region},
        {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 1, .descriptorCount = 1,
         .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &panel}};
    const VkImageLayout src = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    const VkPipelineStageFlags2 transfer = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    sync_barrier(cb, dst, target, src, transfer, VK_ACCESS_2_TRANSFER_WRITE_BIT, transfer, VK_ACCESS_2_TRANSFER_READ_BIT);
    vkCmdCopyImageToBuffer(cb, dst, src, region.buffer, 1, &copy);
    VkMemoryBarrier before = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
                              .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &before, 0, NULL, 0, NULL);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, blend.pipeline);
    blend.push(cb, VK_PIPELINE_BIND_POINT_COMPUTE, blend.layout, 0, 2, writes);
    vkCmdPushConstants(cb, blend.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p, &p);
    vkCmdDispatch(cb, p.stride / 64, p.rows, 1);
    VkMemoryBarrier after = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
                             .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &after, 0, NULL, 0, NULL);
    sync_barrier(cb, dst, src, target, transfer, 0, transfer, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdCopyBufferToImage(cb, region.buffer, dst, target, 1, &copy);
}

#define PANEL_DIM 0.55f   // the game's brightness behind the host's panel and the software keyboard

// The FPS overlay in the top left corner, then the host's panel (menu.c) and the software keyboard's over the middle of
// swapchain image dst, after the game picture (TRANSFER_DST layout). The two panels that take the game's input dim
// the game behind them.
static void draw_menu(VkCommandBuffer cb, VkImage dst, unsigned slot) {
    int x, y, mw, mh, sw = (int)g_sc_ext.width, sh = (int)g_sc_ext.height;
    int bgra = g_sc_fmt == VK_FORMAT_B8G8R8A8_UNORM || g_sc_fmt == VK_FORMAT_B8G8R8A8_SRGB;
    if (fps_overlay_layout(sw, sh, &x, &y, &mw, &mh) && stage_panel(PANEL_FPS, slot, fps_overlay_paint, mw, mh, bgra))
        blend_panel(cb, dst, PANEL_FPS, slot, x, y, mw, mh, 1);
    if (menu_layout(sw, sh, &mw, &mh) && stage_panel(PANEL_MENU, slot, menu_paint, mw, mh, bgra))
        blend_panel(cb, dst, PANEL_MENU, slot, (sw - mw) / 2, (sh - mh) / 2, mw, mh, PANEL_DIM);
    if (osk_layout(sw, sh, &mw, &mh) && stage_panel(PANEL_OSK, slot, osk_paint, mw, mh, bgra))
        blend_panel(cb, dst, PANEL_OSK, slot, (sw - mw) / 2, (sh - mh) / 2, mw, mh, PANEL_DIM);
}

static int ensure_capture_buffer(void) {
    VkCtx *c = vk_ctx();
    VkDeviceSize need = (VkDeviceSize)g_sc_ext.width * g_sc_ext.height * 4;
    if (g_cap_buf && g_cap_size == need) return 1;
    free_capture();
    VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = need, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VmaAllocationCreateInfo ai = {.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST,
                                  .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT};
    VmaAllocationInfo info;
    if (vmaCreateBuffer(c->vma, &bi, &ai, &g_cap_buf, &g_cap_alloc, &info) != VK_SUCCESS) { g_cap_buf = VK_NULL_HANDLE; return 0; }
    g_cap_ptr = info.pMappedData;
    g_cap_size = need;
    return g_cap_ptr != NULL;
}

void vk_present_capture(int on) {
    plat_rmutex_lock(&g_pl);
    g_capture = on;
    if (!on) g_cap_valid = 0;
    plat_rmutex_unlock(&g_pl);
}

int vk_present_captured(const uint8_t **px, int *w, int *h, VkFormat *fmt) {
    plat_rmutex_lock(&g_pl);
    int ok = g_cap_valid;
    if (ok) { *px = g_cap_ptr; *w = g_cap_w; *h = g_cap_h; *fmt = g_sc_fmt; }
    plat_rmutex_unlock(&g_pl);
    return ok;
}

// The captured swapchain image as a PNG, RGBA with opaque alpha (gfx_present_shot).
static void save_capture(const char *path) {
    if (cfg_get("CRAFTED_SHOT_RAW")) {   // tests: raw BGRA frames, no PNG encode cost
        FILE *f = plat_fopen(path, "wb");
        if (f) {
            int wh[2] = {g_cap_w, g_cap_h};
            fwrite(wh, sizeof wh, 1, f);
            fwrite(g_cap_ptr, 1, (size_t)g_cap_w * (size_t)g_cap_h * 4, f);
            fclose(f);
        }
        return;
    }
    size_t n = (size_t)g_cap_w * (size_t)g_cap_h * 4;
    uint8_t *px = malloc(n);
    if (!px) return;
    int bgra = g_sc_fmt == VK_FORMAT_B8G8R8A8_UNORM || g_sc_fmt == VK_FORMAT_B8G8R8A8_SRGB;
    for (size_t i = 0; i < n; i += 4) {
        px[i] = g_cap_ptr[i + (bgra ? 2 : 0)];
        px[i + 1] = g_cap_ptr[i + 1];
        px[i + 2] = g_cap_ptr[i + (bgra ? 0 : 2)];
        px[i + 3] = 255;
    }
    rt_write_png(path, px, (uint32_t)g_cap_w, (uint32_t)g_cap_h);
    free(px);
    rt_log("gfx: screenshot %s (%dx%d)", path, g_cap_w, g_cap_h);
}

// The rectangle {x, y, w, h} of a dw x dh swapchain image the cw x ch picture goes into: the whole image with
// CRAFTED_ASPECT=stretch, else (fit, the default) the largest one of the picture's own aspect ratio, centred (a 16:9 picture
// on the Steam Deck's 1280x800 screen gets bars of 40 rows above and below; a 16:9 picture in a 21:9 window, bars at the
// sides).

void gfx_fit_rect(int cw, int ch, int dw, int dh, int out[4]) {
    out[0] = out[1] = 0, out[2] = dw, out[3] = dh;
    if (cw <= 0 || ch <= 0 || !strcmp(cfg_value("CRAFTED_ASPECT"), "stretch")) return;
    if ((int64_t)dw * ch > (int64_t)dh * cw) out[2] = (int)(((int64_t)dh * cw + ch / 2) / ch);   // window wider: pillarbox
    else out[3] = (int)(((int64_t)dw * ch + cw / 2) / cw);                                        // taller: letterbox
    // A side of the window's parity keeps the two bars equal; a picture one pixel short of the window fills it
    out[2] += (dw - out[2]) & 1, out[3] += (dh - out[3]) & 1;
    out[0] = (dw - out[2]) / 2, out[1] = (dh - out[3]) / 2;
}

// gfx_present_shot: the next present's swapchain image goes to this PNG (g_pl).
static char g_shot_path[1024];

// Blits the crop of src into the next swapchain image; defer 0 presents it at once, 1 leaves the present waiting for
// vk_present_flip. Returns 1 when the blit was submitted. out_fence, when non-NULL, receives the timeline value of the
// present submission (0 before submit; a timeline-only value when the frame is skipped).
static int present_image(VkImage src, VkImageLayout layout, VkFormat fmt, int w, int h, const int crop[4], int defer,
                         uint64_t *out_fence) {
    int general = layout == VK_IMAGE_LAYOUT_GENERAL, done = 0, do_sync_fence = 0;
    if (out_fence) *out_fence = 0;
    plat_inc32(&g_present_inflight);
    if (plat_cas32(&g_closing, 0, 0)) {
        VkCtx *c0 = vk_ctx();
        if (out_fence && c0 && c0->device)
            *out_fence = vk_sync_submit_present(VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, NULL);
        plat_dec32(&g_present_inflight);
        return 0;
    }
    gfx_window_start();
    VkCtx *c = vk_ctx();
    plat_rmutex_lock(&g_pl);
    if (plat_cas32(&g_closing, 0, 0)) goto out;
    flip_locked();
    if (plat_cas32(&g_closing, 0, 0)) goto out;
    // No acquire or present while the window has nothing to present into; the dirty mark makes the next visible
    // frame rebuild. Keep the mark so a rebuild failure is retried with the frame pacing, not in a busy loop.
    if (wsys_minimized()) {
        plat_xchg32(&g_dirty, 1);
        goto out;
    }
    if (!g_sc || plat_cas32(&g_dirty, 0, 0)) {
        // Never fall through to the stale swapchain when the rebuild fails: skip this frame, keep the dirty mark.
        if (!create_swapchain() || !g_sc) goto out;
        if (wsys_minimized()) {
            plat_xchg32(&g_dirty, 1);
            goto out;
        }
    }
    if (plat_cas32(&g_closing, 0, 0)) goto out;

    unsigned slot = g_frame % FRAMES;
    if (vkWaitForFences(c->device, 1, &g_fence[slot], VK_TRUE, 5000000000ull) != VK_SUCCESS) {
        rt_log("gfx: present fence wait timed out");
        goto out;
    }
    if (g_retired_n && g_flip_gen[slot] == g_sc_gen && g_flip_seq[slot] > g_sc_n) retired_flush(c);
    uint32_t idx = 0;
    VkResult r = vkAcquireNextImageKHR(c->device, g_sc, 1000000000ull, g_acquire[slot], VK_NULL_HANDLE, &idx);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        plat_xchg32(&g_dirty, 1);
        if (wsys_minimized() || !create_swapchain() || !g_sc) goto out;
        if (wsys_minimized()) {
            plat_xchg32(&g_dirty, 1);
            goto out;
        }
        r = vkAcquireNextImageKHR(c->device, g_sc, 1000000000ull, g_acquire[slot], VK_NULL_HANDLE, &idx);
    }
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR) {
        if (r == VK_ERROR_SURFACE_LOST_KHR) {
            static int32_t logged;
            if (!plat_xchg32(&logged, 1)) rt_log("gfx: swapchain surface lost; skipping frames until it recovers");
        }
        plat_xchg32(&g_dirty, 1);
        goto out;
    }
    if (r == VK_TIMEOUT || r == VK_NOT_READY) {
        // The image was not acquired: no semaphore was signalled, the fence was not reset; retry next frame.
        vk_device_fault_report(r);
        goto out;
    }
    vk_device_fault_report(r);
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) goto out;     // lost, not ready: skip the frame
    if (r == VK_SUBOPTIMAL_KHR) plat_xchg32(&g_dirty, 1);
    vkResetFences(c->device, 1, &g_fence[slot]);

    int cx = 0, cy = 0, cw = w, ch = h;
    if (crop && crop[2] > 0 && crop[3] > 0) { cx = crop[0]; cy = crop[1]; cw = crop[2]; ch = crop[3]; }
    if (cx < 0) cx = 0;
    if (cy < 0) cy = 0;
    if (cx + cw > w) cw = w - cx;
    if (cy + ch > h) ch = h - cy;
    const char *shot = g_shot_path[0] ? g_shot_path : NULL;
    int cap = (g_capture || shot) && ensure_capture_buffer();

    VkCommandBuffer cb = g_cb[slot];
    vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo bi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                   .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vkBeginCommandBuffer(cb, &bi);
    VkImage dst = g_sc_img[idx];
    sync_barrier(cb, dst, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT, 0,
                 VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    const int rect[4] = {cx, cy, cw, ch};
    int to[4];   // where the picture goes in the swapchain image: {x, y, w, h}
    gfx_fit_rect(cw, ch, (int)g_sc_ext.width, (int)g_sc_ext.height, to);
    if (to[2] != (int)g_sc_ext.width || to[3] != (int)g_sc_ext.height) {   // black bars beside or above and below it
        VkClearColorValue black = {.float32 = {0, 0, 0, 1}};
        VkImageSubresourceRange all = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cb, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &all);
        sync_barrier(cb, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT);
    }
    if (general)   // a GENERAL source (vk_texture.c images): earlier submissions' writes become visible to the blit here
        sync_barrier(cb, src, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                     VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkImageLayout src_layout = general ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    if (cw == to[2] && ch == to[3] && fmt == g_sc_fmt) {
        VkImageCopy copy = {
            .srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .srcOffset = {rect[0], rect[1], 0},
            .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .dstOffset = {to[0], to[1], 0},
            .extent = {(uint32_t)cw, (uint32_t)ch, 1}};
        vkCmdCopyImage(cb, src, src_layout, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    } else {
        VkImageBlit region = {
            .srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
            .srcOffsets = {{rect[0], rect[1], 0}, {rect[0] + cw, rect[1] + ch, 1}},
            .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
            .dstOffsets = {{to[0], to[1], 0}, {to[0] + to[2], to[1] + to[3], 1}}};
        vkCmdBlitImage(cb, src, src_layout, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region, VK_FILTER_LINEAR);
    }
    if (general)   // later submissions that write the source wait for the blit's read
        sync_barrier(cb, src, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT, 0,
                     VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0);
    calibrate(cb, dst, slot);
    draw_menu(cb, dst, slot);
    // last: the image's layout, and the stage and access of its last write, as each step leaves it
    VkImageLayout last = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkPipelineStageFlags2 last_stage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    VkAccessFlags2 last_write = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    if (cap) {
        sync_barrier(cb, dst, last, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, last_stage, last_write,
                     VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy bc = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                .imageExtent = {g_sc_ext.width, g_sc_ext.height, 1}};
        vkCmdCopyImageToBuffer(cb, dst, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, g_cap_buf, 1, &bc);
        last = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        last_stage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        last_write = 0;
    }
    sync_barrier(cb, dst, last, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, last_stage, last_write, VK_PIPELINE_STAGE_2_NONE, 0);
    vkEndCommandBuffer(cb);

    if (out_fence) {
        *out_fence = vk_sync_submit_present(cb, g_acquire[slot], g_render_done[idx], g_fence[slot], &r);
    } else {
        VkSemaphoreSubmitInfo wait = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = g_acquire[slot],
                                      .stageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT};
        VkSemaphoreSubmitInfo sig = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, .semaphore = g_render_done[idx],
                                     .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT};
        VkCommandBufferSubmitInfo cbi = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, .commandBuffer = cb};
        VkSubmitInfo2 si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2, .waitSemaphoreInfoCount = 1, .pWaitSemaphoreInfos = &wait,
                            .commandBufferInfoCount = 1, .pCommandBufferInfos = &cbi, .signalSemaphoreInfoCount = 1,
                            .pSignalSemaphoreInfos = &sig};
        vk_queue_lock();
        r = vkQueueSubmit2(c->gfx_queue, 1, &si, g_fence[slot]);
        vk_queue_unlock();
    }
    if (r == VK_SUCCESS) {
        g_flip_idx = idx, g_flip_n = 1;
        g_flip_gen[slot] = g_sc_gen;
        g_flip_seq[slot] = ++g_gen_seq;
        done = 1;
        plat_xchg64(&g_last_present_ns, (int64_t)kern_now_ns());
        if (!defer) flip_locked();
    } else {
        vk_device_fault_report(r);
        rt_log("gfx: present submit failed (%d)", (int)r);
        // The fence was reset before the failed submit: replace it so the slot does not stay unsignalled.
        VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
        VkFence nf = VK_NULL_HANDLE;
        if (vkCreateFence(c->device, &fi, NULL, &nf) == VK_SUCCESS) {
            vkDestroyFence(c->device, g_fence[slot], NULL);
            g_fence[slot] = nf;
        }
    }
    g_frame++;
    if (cap) {
        vkWaitForFences(c->device, 1, &g_fence[slot], VK_TRUE, 5000000000ull);
        vmaInvalidateAllocation(c->vma, g_cap_alloc, 0, VK_WHOLE_SIZE);
        g_cap_w = (int)g_sc_ext.width;
        g_cap_h = (int)g_sc_ext.height;
        g_cap_valid = 1;
        if (shot) save_capture(shot), g_shot_path[0] = 0;
    }
out:
    do_sync_fence = out_fence && !*out_fence && c && c->device && g_started;
    plat_rmutex_unlock(&g_pl);
    if (do_sync_fence)
        *out_fence = vk_sync_submit_present(VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, NULL);
    plat_dec32(&g_present_inflight);
    return done;
}

void vk_present_image(VkImage src, VkImageLayout layout, VkFormat fmt, int w, int h, const int crop[4]) {
    present_image(src, layout, fmt, w, h, crop, 0, NULL);
}

void vk_present_blit(VkImage src, VkImageLayout layout, VkFormat fmt, int w, int h, const int crop[4]) {
    present_image(src, layout, fmt, w, h, crop, 1, NULL);
}

uint64_t vk_present_blit_sync(VkImage src, VkImageLayout layout, VkFormat fmt, int w, int h, const int crop[4]) {
    uint64_t f = 0;
    present_image(src, layout, fmt, w, h, crop, 1, &f);
    return f;
}

void gfx_present_shot(const char *path) {
    plat_rmutex_lock(&g_pl);
    snprintf(g_shot_path, sizeof g_shot_path, "%s", path);
    plat_rmutex_unlock(&g_pl);
}

int gfx_present_shot_pending(void) {
    plat_rmutex_lock(&g_pl);
    int pending = g_shot_path[0] != 0;
    plat_rmutex_unlock(&g_pl);
    return pending;
}

void vk_present_flip(void) {
    plat_rmutex_lock(&g_pl);
    flip_one();
    plat_rmutex_unlock(&g_pl);
}

void gfx_window_resize(int cw, int chh) {
    gfx_window_start();
    wsys_resize(cw, chh);
    plat_rmutex_lock(&g_pl);
    create_swapchain();
    plat_rmutex_unlock(&g_pl);
}

// Called by vk_shutdown before the device goes away; the window and its thread stay.
void gfx_window_release_vk(void) {
    VkCtx *c = vk_ctx();
    plat_rmutex_lock(&g_pl);
    if (c && g_started) {
        vk_queue_lock();
        vkDeviceWaitIdle(c->device);
        vk_queue_unlock();
        g_flip_n = 0;   // its blit is done (device idle); the swapchain goes away unpresented
        free_capture();
        free_menu_buffers();
        free_blend(c);
        free_color(c);
        for (int i = 0; i < FRAMES; i++) {
            vkDestroySemaphore(c->device, g_acquire[i], NULL);
            vkDestroyFence(c->device, g_fence[i], NULL);
        }
        for (uint32_t i = 0; i < g_sc_n; i++) vkDestroySemaphore(c->device, g_render_done[i], NULL);
        if (g_pool) vkDestroyCommandPool(c->device, g_pool, NULL);
        shown_attach(VK_NULL_HANDLE);
        retired_flush(c);
        if (g_sc) vkDestroySwapchainKHR(c->device, g_sc, NULL);
        if (g_surface) vkDestroySurfaceKHR(c->instance, g_surface, NULL);
        g_sc = VK_NULL_HANDLE; g_surface = VK_NULL_HANDLE; g_pool = VK_NULL_HANDLE; g_sc_n = 0;
        g_retired_n = 0;
        g_sc_gen = g_gen_seq = 0;
        g_sc_present_mode = VK_PRESENT_MODE_MAX_ENUM_KHR;
        for (int i = 0; i < FRAMES; i++) g_flip_gen[i] = g_flip_seq[i] = 0;
        g_started = 0;     // the window and its thread stay; the next gfx_window_start makes a new surface
    }
    plat_rmutex_unlock(&g_pl);
}

void gfx_window_start(void) {
    plat_rmutex_lock(&g_start_lock);
    if (!g_started) {
        if (!vk_init()) rt_fatal("gfx: no usable Vulkan device (see the vk: lines above)");
        VkCtx *c = vk_ctx();
        static int opened;
        if (!opened && !(opened = wsys_open())) rt_fatal("gfx: window creation failed");
        g_surface = wsys_surface(c->instance);
        if (!g_surface) rt_fatal("gfx: no Vulkan surface for the window");
        g_present_seeded = 0;   // a new surface takes its present path from its own first swapchain
        g_seed_replace = 0;
        g_sc_present_mode = VK_PRESENT_MODE_MAX_ENUM_KHR;

        VkCommandPoolCreateInfo pci = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                       .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = c->gfx_family};
        vkCreateCommandPool(c->device, &pci, NULL, &g_pool);
        VkCommandBufferAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = g_pool,
                                          .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = FRAMES};
        vkAllocateCommandBuffers(c->device, &ai, g_cb);
        VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
        VkSemaphoreCreateInfo semi = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (int i = 0; i < FRAMES; i++) {
            vkCreateFence(c->device, &fi, NULL, &g_fence[i]);
            vkCreateSemaphore(c->device, &semi, NULL, &g_acquire[i]);
        }
        g_frame = 0;
        g_started = 1;
        plat_cas64(&g_last_present_ns, (int64_t)kern_now_ns(), 0);
        plat_rmutex_lock(&g_pl);
        create_swapchain();
        plat_rmutex_unlock(&g_pl);
        int cw = 0, ch = 0;
        wsys_client_size(&cw, &ch);
        rt_log("gfx: window %dx%d at DPI %u, swapchain %ux%u format %d", cw, ch, gfx_window_dpi(), g_sc_ext.width,
               g_sc_ext.height, (int)g_sc_fmt);
    }
    if (!g_sw_started && g_started && !plat_cas32(&g_closing, 0, 0)) {
        g_sw_started = 1;
        if (rt_knob("STALL_WATCH", "1")) {
            if (!plat_thread_spawn(stall_watch_main, NULL, "watchdog", 0))
                rt_log("watchdog: cannot start stall watchdog thread");
        }
    }
    plat_rmutex_unlock(&g_start_lock);
}
