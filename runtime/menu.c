// The host's F1 panel, drawn over the game picture in the middle of the window, and the window thread's side of the
// PC Settings page made of the game's widgets.
//
// The quit panel (SCREEN_QUIT) opens with F1, and on a gamepad with Guide or Start and Back pressed together
// (pad_toggle). It has Resume, PC Settings and Quit game. Up / Down, Enter and Escape or the confirm and back buttons
// work it, and the mouse: hovering an item selects it, a click picks it and the wheel walks the items. PC Settings is
// greyed out while the game's Settings page shows our rows (settings_page_is_open), as both would edit the same
// changes.
//
// Its PC Settings opens the host's own settings page (SCREEN_SETTINGS), the same settings as the page the game's
// Options open (settings_page.c), drawn by the host. L / R switch its tabs (settings_schema.c: Display, Graphics,
// Audio, Controls, CraftedRecomp, and Debug when settings.ini turns it on); Up / Down move between the rows and the Apply
// row under them, Left / Right change a value, A steps it forward or picks an action, B goes back to the quit panel.
// A changed value is only shown, in yellow, until Apply saves every changed value, shared by all tabs, to
// <profile>/settings.ini and puts them in effect (settings_model.c). Going back with changes asks whether to apply
// them, discard them or keep editing. A window mode or size change asks within 15 seconds whether to keep it
// (settings_apply). The Controls tab's Map controls row opens a page of its own binding keys and gamepad buttons to
// the Switch's buttons and stick directions (TAB_MAP); B there returns to the tab with its changes kept. Rows marked
// for the next start show "(restart)" once their applied value differs from the one the game started with.
// The page reads the game's own A, B, X, L, R and directions through input.c's bindings (input_event_buttons), and
// Enter, Escape, the arrows, Page Up / Page Down and Delete besides, so a rebinding cannot lock the keyboard out of
// it. The gamepad's left stick moves too. F1 on the page acts as B. The mouse works it as well (page_mouse): hovering
// highlights the tabs (and the shoulder hints and Map controls' way back), rows, Apply and the prompts' buttons;
// a click selects a row and steps its choice forward as A does (wrapping), on "<" or ">" that way, and a right click
// cycles it backward; on Map controls a click on a cell waits for its new input (a click cancels) and a right click
// clears it. A click on a tab opens it, on a shoulder hint switches tab, the wheel scrolls a long tab (or switches
// tabs over the tab strip), and Apply, the prompts' buttons and the button bar's hints take clicks (hovering them
// highlights them too); a right click anywhere else goes back.
//
// While the panel is open the game gets no keyboard or gamepad input: opening lets go of every key and button the
// game saw held (input_release), and closing reads the gamepad again, after the gamepad button that closed it is let
// go (drain_event). The game keeps running behind it. Opening and closing keep changes not applied, which the game's
// page may hold. Outside the host's panels the system cursor is hidden and never captured (cursor_sync), so the game
// and the gamepads play as if the mouse were not there; F1 (and the software keyboard) shows it again.
//
// The page made of the game's widgets runs on the game thread. What it asks for that has to run on the window thread
// comes here: Apply, its action rows and the answer to its display prompt (menu_check_display, once a present), and
// Map controls' capture of the next key or gamepad input (menu_page_capture, menu_sdl_event), which the game must not
// see.
//
// Threads: the window thread owns the state (menu_sdl_event); the present reads it from atomics and paints the panel
// on the CPU (menu_paint) with ui_paint.c, anti-aliased at the window's resolution, as a translucent card with round
// corners. gfx_present.c blends it over the game picture, which it dims while the panel is open. Values are read from
// cfg on each paint.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "audio.h"
#include "cfg.h"
#include "diag_bundle.h"
#include "game_profile.h"
#include "gfx.h"
#include "gfx_wsys.h"
#include "host.h"
#include "input.h"
#include "ui_locale.h"
#include "menu.h"
#include "osk.h"
#include "settings_model.h"
#include "platform/platform.h"
#include "ui_paint.h"

// ---- the quit panel
enum { ITEM_RESUME, ITEM_SETTINGS, ITEM_QUIT, ITEM_COUNT };
static const char *const item_text[ITEM_COUNT] = {"ui.quit.resume", "ui.pc_settings", "ui.quit.quit"};

// ---- state, written on the window thread
enum { SCREEN_QUIT, SCREEN_SETTINGS };
// The page's prompts: Apply / Discard / Keep editing on going back with changes, and a failed Apply's reason
enum { PROMPT_NONE, PROMPT_LEAVE, PROMPT_FAILED };
enum { LEAVE_APPLY, LEAVE_DISCARD, LEAVE_KEEP, LEAVE_COUNT };
// The input the panels act on
enum { IN_NONE, IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT, IN_OK, IN_BACK, IN_PREV, IN_NEXT, IN_CLEAR };

// g_row: a row of the tab, or the tab's row count for the Apply row. g_scroll: the tab's first row shown; g_tab
// TAB_MAP is the Map controls page. g_col: that page's column, BIND_KEY or BIND_PAD. g_capture: 1 while a cell of it
// waits for its new key or button. g_prompt_sel: the leave prompt's button. g_leave_after: the leave prompt's Apply
// asked for a display preview; the page goes back to the quit panel once it is answered.
static volatile int32_t g_open, g_screen, g_sel, g_tab, g_row, g_scroll, g_col, g_capture, g_prompt, g_prompt_sel,
    g_leave_after;
// The mouse hover highlights, written on the window thread and read by the paint: the tab strip target (a tab index
// or one of HOVER_BACK / HOVER_PREV / HOVER_NEXT), the button bar hint, and the display prompt's button.
enum { HOVER_NONE = -1, HOVER_BACK = -2, HOVER_PREV = -3, HOVER_NEXT = -4 };
static volatile int32_t g_hover_tab = HOVER_NONE, g_hover_bar, g_preview_sel;
static int stick_dir, stick_x;   // window thread: the left stick's last step on each axis (-1, 0, 1), one per push
static float wheel_acc;          // window thread: fractional wheel steps not yet used

static int ld(volatile int32_t *p) { return __atomic_load_n(p, __ATOMIC_RELAXED); }
static void st(volatile int32_t *p, int v) { __atomic_store_n(p, v, __ATOMIC_RELAXED); }

// Clears the hover highlights: the pointer left the tab strip and the bar, or the keyboard/gamepad is in use.
static void hover_clear(void) {
    st(&g_hover_tab, HOVER_NONE);
    st(&g_hover_bar, IN_NONE);
}

// The Report a problem notice: a non-blocking banner over the help area showing the generated file name or a
// failure. The window thread writes the inactive text buffer before publishing g_notice; the present reads the one
// g_notice names: 0 none; 1 ok slot 0, 2 ok slot 1, 3 fail slot 0, 4 fail slot 1.
#define NOTICE_MS 8000
static char notice_file[2][96];
static volatile int32_t g_notice;
static uint64_t notice_until;   // window thread, plat_now_ns
static int notice_slot;         // window thread

static void notice_clear(void) {
    if (ld(&g_notice)) st(&g_notice, 0);
    notice_until = 0;
}

static void notice_show(int ok, const char *file) {
    notice_slot ^= 1;
    snprintf(notice_file[notice_slot], sizeof notice_file[notice_slot], "%s", file ? file : "");
    __atomic_store_n(&g_notice, 1 + notice_slot + (ok ? 0 : 2), __ATOMIC_RELEASE);
    notice_until = plat_now_ns() + (uint64_t)NOTICE_MS * 1000000ull;
}

// The column a Map controls row has its cursor in: the keyboard's on a stick direction, which has no gamepad column.
static int bind_col(int a) { return input_action_has_pad(a) ? ld(&g_col) : BIND_KEY; }
// code becomes action a's only input on dev and leaves every other action's binding on dev.
static void bind_capture(int a, int dev, int code) {
    st(&g_capture, 0);
    settings_bind_capture(a, dev, code);
}

// The Map controls row under the cursor: its action, -1 elsewhere.
static int cur_action(void) {
    if (ld(&g_screen) != SCREEN_SETTINGS) return -1;
    const Tab *t = &settings_tabs[ld(&g_tab)];
    int r = ld(&g_row);
    return r < t->n && t->rows[r].bind ? t->rows[r].bind - 1 : -1;
}

static void bind_clear(void) {
    int a = cur_action();
    st(&settings_locked_binding, 0);
    if (a >= 0) settings_set_bind(a, bind_col(a), 0);
}

// ---- scrolling: the rows a tab shows and where
#define ROWS_FIT 10                     // rows the page draws at once; a tab with more scrolls
static int rows_vis(int tab) { return settings_tabs[tab].controls ? ROWS_FIT - 1 : ROWS_FIT; }   // Map controls: a header row
static int rows_top(int tab) { return settings_tabs[tab].controls ? 1 : 0; }   // in rows, under the header

// Selects row r of the current tab and scrolls it into view.
static void set_row(int r) {
    int tab = ld(&g_tab), vis = rows_vis(tab), sc = ld(&g_scroll), n = settings_tabs[tab].n;
    st(&g_row, r);
    if (r >= n) r = n - 1;   // the Apply row: the last rows stay in view
    if (r < sc) sc = r;
    if (r >= sc + vis) sc = r - vis + 1;
    if (sc > n - vis) sc = n - vis;
    st(&g_scroll, sc < 0 ? 0 : sc);
}

static void set_tab(int tab) {
    st(&g_tab, tab);
    st(&g_scroll, 0);
    st(&g_col, BIND_KEY);
    set_row(0);
    hover_clear();
    wheel_acc = 0;
}

// The system cursor shows over the host's panels (F1 and the software keyboard) and stays hidden during gameplay,
// where the mouse is not captured either. Window thread.
static void cursor_sync(void) {
    static int shown = -1;
    int show = ld(&g_open) || osk_is_open();
    if (show == shown) return;
    if (show) SDL_ShowCursor();
    else SDL_HideCursor();
    shown = show;
}

// The gamepad button being handled, -1 outside it; and the one that closed the panel, eaten until it is let go
// (drain_event). Closing reads the gamepad again (input_release), and B pressed to back out or A on Resume would reach
// the game newly held; the reading waits for that button's release instead, as osk.c finish does for its panel.
// Window thread.
static int via_button = -1, drain_button = -1;

// Opens the panel at the quit panel, or closes it. Changes not applied stay: the host page asks about its own before
// it goes back, and the game's page may hold some while the panel is open over it.
static void set_open(int on) {
    if (on == ld(&g_open)) return;
    st(&g_capture, 0);
    st(&g_prompt, PROMPT_NONE);
    st(&g_leave_after, 0);
    st(&g_sel, ITEM_RESUME);
    st(&g_screen, SCREEN_QUIT);
    notice_clear();
    hover_clear();
    st(&g_preview_sel, 0);
    wheel_acc = 0;
    st(&g_open, on);
    stick_dir = stick_x = 0;
    drain_button = on ? -1 : via_button;
    if (drain_button < 0) input_release(!on);
    cursor_sync();
    rt_log("menu: quit panel %s", on ? "opened" : "closed");
}

static void close_panel(void) { set_open(0); }

// The quit panel's PC Settings: the host page at its first tab; and back from it to the quit panel.
static void page_open(void) {
    st(&g_prompt, PROMPT_NONE);
    st(&g_leave_after, 0);
    notice_clear();
    hover_clear();
    st(&g_preview_sel, 0);
    wheel_acc = 0;
    set_tab(0);
    st(&g_screen, SCREEN_SETTINGS);
    rt_log("menu: PC Settings opened");
}

static void page_close(void) {
    st(&g_capture, 0);
    st(&g_prompt, PROMPT_NONE);
    st(&g_leave_after, 0);
    notice_clear();
    hover_clear();
    st(&g_preview_sel, 0);
    wheel_acc = 0;
    st(&g_screen, SCREEN_QUIT);
    st(&g_sel, ITEM_SETTINGS);
    rt_log("menu: PC Settings closed");
}

// 1 while the host page is on screen
static int on_page(void) { return ld(&g_open) && ld(&g_screen) == SCREEN_SETTINGS; }

// 1 when the event was the closing button's and goes no further. Its release, or the gamepad going, ends the drain.
static int drain_event(const SDL_Event *e) {
    if (drain_button < 0) return 0;
    int ours = (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP) &&
               e->gbutton.button == drain_button;
    if ((ours && e->type == SDL_EVENT_GAMEPAD_BUTTON_UP) || e->type == SDL_EVENT_GAMEPAD_REMOVED) {
        drain_button = -1;
        input_release(1);
    }
    return ours;
}

// Window thread: after Apply saved and put the values in effect, the game again gets no input held before.
void settings_after_commit(void) {
    if (ld(&g_open)) input_release(0);
}

static void reset_tab(void) { settings_reset_tab(ld(&g_tab)); }
void settings_ui_reset_tab(void) { reset_tab(); }

int menu_is_open(void) { return ld(&g_open); }
int menu_previewing(void) { return __atomic_load_n(&settings_preview_until, __ATOMIC_ACQUIRE) != 0; }

// After Apply, or the display prompt's answer: a failed save shows its reason; the leave prompt's Apply closes the
// page once nothing is left to answer.
static void after_apply(void) {
    if (menu_previewing()) return;
    if (ld(&settings_save_failed)) {
        st(&g_leave_after, 0);
        st(&g_prompt, PROMPT_FAILED);
    } else if (ld(&g_leave_after)) {
        st(&g_leave_after, 0);
        page_close();
    }
}

static void apply(void) {
    settings_apply();
    after_apply();
}

static void preview_finish(int keep) {
    settings_preview_finish(keep);
    hover_clear();
    after_apply();
}

void menu_check_display(void) {
    uint64_t until = __atomic_load_n(&settings_preview_until, __ATOMIC_ACQUIRE);
    if (until && plat_now_ns() >= until) {
        if (on_page()) preview_finish(0);
        else settings_preview_finish(0);
    }
    if (!__atomic_load_n(&settings_preview_until, __ATOMIC_ACQUIRE)) st(&g_preview_sel, 0);
    if (notice_until && plat_now_ns() >= notice_until) notice_clear();
    cursor_sync();   // the software keyboard opening or closing while the panel stays shut
}

// ---- moving
static void move(int d) {
    if (ld(&g_screen) == SCREEN_QUIT) {
        int i = (ld(&g_sel) + d + ITEM_COUNT) % ITEM_COUNT;
        st(&g_sel, i);
    } else {
        int n = settings_tabs[ld(&g_tab)].n + 1;   // the rows and Apply
        set_row((ld(&g_row) + d + n) % n);
    }
}

static void switch_tab(int d) {
    if (ld(&g_screen) != SCREEN_SETTINGS || ld(&g_tab) == TAB_MAP) return;
    set_tab((ld(&g_tab) + d + settings_tab_count()) % settings_tab_count());
}

// The Controls tab's Map controls row: the page of bindings, at its first row. Changes on either wait for Apply.
static void map_open(void) { set_tab(TAB_MAP); }
void settings_ui_map_open(void) { map_open(); }

// The General tab's Report a problem row: builds the diagnostic zip (diag_bundle.c) and shows its file name in the
// notice banner, without closing the panel, touching the window or stopping the game.
void settings_ui_report_problem(void) {
    char path[PLAT_PATH_MAX] = "";
    int rc = diag_create_bundle(path, sizeof path);
    if (rc == 0 && path[0]) {
        const char *name = path;
        for (const char *p = path; *p; p++)
            if (*p == '/' || *p == '\\') name = p + 1;
        notice_show(1, name);
        rt_log("menu: diagnostic report saved: %s", path);
    } else {
        notice_show(0, "");
        rt_log("menu: diagnostic report failed (result %d, path '%s')", rc, path);
    }
}

static void back(void) {
    if (ld(&g_screen) == SCREEN_SETTINGS && ld(&g_tab) == TAB_MAP) {   // back to the Controls tab, changes kept
        st(&g_tab, TAB_CONTROLS);
        st(&g_scroll, 0);
        set_row(MAP_ROW);
    } else if (ld(&g_screen) == SCREEN_SETTINGS && settings_any_pending()) {
        st(&g_prompt_sel, LEAVE_APPLY);
        st(&g_prompt, PROMPT_LEAVE);
    } else if (ld(&g_screen) == SCREEN_SETTINGS) {
        page_close();
    } else {
        close_panel();
    }
}

// Left / right on the page: d -1 or 1; wrap: A, which steps forward and goes round to the first value after the last.
static void change(int d, int wrap) {
    if (ld(&g_screen) != SCREEN_SETTINGS) return;
    int tab = ld(&g_tab), r = ld(&g_row), n = settings_tabs[tab].n, b = cur_action();
    if (r >= n) return;
    const Row *row = &settings_tabs[tab].rows[r];
    if (b >= 0) {
        if (wrap && !cfg_from_env(input_bind_cfg(b, bind_col(b)))) st(&g_capture, 1);
        else if (!wrap && input_action_has_pad(b)) st(&g_col, d < 0 ? BIND_KEY : BIND_PAD);
    } else if (row->act) {
        if (wrap) row->act->pick();
        else if (row->act->step) row->act->step(d);
    } else if (!settings_row_unused(row)) {
        settings_step(tab, r, d, wrap);
    }
}

static void pick(void) {
    if (ld(&g_screen) == SCREEN_SETTINGS) {
        if (ld(&g_row) == settings_tabs[ld(&g_tab)].n) apply();
        else change(1, 1);
        return;
    }
    switch (ld(&g_sel)) {
    case ITEM_RESUME: close_panel(); break;
    case ITEM_SETTINGS:
        page_open();
        break;
    case ITEM_QUIT:
        rt_log("menu: quit game");
        gfx_window_closed();   // as closing the window: saves still being written finish first
        break;
    }
}

// ---- the page's prompts
static void prompt_pick(void) {
    int prompt = ld(&g_prompt);
    st(&g_prompt, PROMPT_NONE);
    if (prompt != PROMPT_LEAVE) return;
    switch (ld(&g_prompt_sel)) {
    case LEAVE_APPLY:
        st(&g_leave_after, 1);
        apply();
        break;
    case LEAVE_DISCARD:
        st(&g_capture, 0);
        settings_discard();
        page_close();
        break;
    default: break;
    }
}

static void act(int in) {
    if (in == IN_NONE) return;
    notice_clear();
    if (ld(&g_prompt) != PROMPT_NONE) {
        if (in == IN_OK) prompt_pick();
        else if (in == IN_BACK) st(&g_prompt, PROMPT_NONE);
        else if (ld(&g_prompt) == PROMPT_LEAVE && (in == IN_LEFT || in == IN_RIGHT || in == IN_UP || in == IN_DOWN)) {
            int d = in == IN_LEFT || in == IN_UP ? -1 : 1;
            st(&g_prompt_sel, (ld(&g_prompt_sel) + d + LEAVE_COUNT) % LEAVE_COUNT);
        }
        return;
    }
    switch (in) {
    case IN_UP: move(-1); break;
    case IN_DOWN: move(1); break;
    case IN_LEFT: change(-1, 0); break;
    case IN_RIGHT: change(1, 0); break;
    case IN_OK: pick(); break;
    case IN_BACK: back(); break;
    case IN_PREV: switch_tab(-1); break;
    case IN_NEXT: switch_tab(1); break;
    case IN_CLEAR: bind_clear(); break;
    }
}

// A key or gamepad button press as the panels read it: the Switch buttons it is bound to, B before A and the
// directions; the fixed keys after them.
static int input_of(const SDL_Event *e) {
    uint64_t b = input_event_buttons(e);
    if (b & NPAD_B) return IN_BACK;
    if (b & NPAD_A) return IN_OK;
    if (b & (NPAD_UP | (uint64_t)NPAD_STICK_L_DIRS << 1)) return IN_UP;
    if (b & (NPAD_DOWN | (uint64_t)NPAD_STICK_L_DIRS << 3)) return IN_DOWN;
    if (b & (NPAD_LEFT | (uint64_t)NPAD_STICK_L_DIRS)) return IN_LEFT;
    if (b & (NPAD_RIGHT | (uint64_t)NPAD_STICK_L_DIRS << 2)) return IN_RIGHT;
    if (b & NPAD_L) return IN_PREV;
    if (b & NPAD_R) return IN_NEXT;
    if (b & NPAD_X) return IN_CLEAR;
    if (e->type != SDL_EVENT_KEY_DOWN) return IN_NONE;
    switch (e->key.scancode) {
    case SDL_SCANCODE_UP: return IN_UP;
    case SDL_SCANCODE_DOWN: return IN_DOWN;
    case SDL_SCANCODE_LEFT: return IN_LEFT;
    case SDL_SCANCODE_RIGHT: return IN_RIGHT;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return IN_OK;
    case SDL_SCANCODE_ESCAPE: return IN_BACK;
    case SDL_SCANCODE_PAGEUP: return IN_PREV;
    case SDL_SCANCODE_PAGEDOWN: return IN_NEXT;
    case SDL_SCANCODE_DELETE: return IN_CLEAR;
    default: return IN_NONE;
    }
}

// One step per push of the stick past half way; it has to come back near the middle before the next.
static void stick(int *last, int value, int minus, int plus) {
    int d = value > 16384 ? 1 : value < -16384 ? -1 : 0;
    if (d && d != *last) act(d > 0 ? plus : minus);
    if (d || (value > -8192 && value < 8192)) *last = d;
}

// ---- the gamepad's F1: Guide, or Start and Back together (+ and - in input.c's map), the second pressed while the
// first is held. Steam Deck and other hosts keep Guide for themselves, hence the pair. Once the pair has acted, Start
// and Back do nothing more until both are up; a close waits for that too, since closing reads the gamepad again
// (set_open, input_release) and the game would see + or - newly pressed. Opening cannot hide the first of the two from
// the game: it went to the game before the second came. On the PC Settings page the pair acts as B.
enum { COMBO_IDLE, COMBO_OPENED, COMBO_CLOSE };
static int combo;   // window thread

static int pad_held(SDL_JoystickID which, SDL_GamepadButton b) {
    SDL_Gamepad *g = SDL_GetGamepadFromID(which);
    return g && SDL_GetGamepadButton(g, b);
}

static void combo_done(void) {
    if (combo == COMBO_CLOSE) close_panel();
    combo = COMBO_IDLE;
}

// F1: opens the quit panel, or closes it; on the PC Settings page it acts as B
static void quit_toggle(void) {
    if (ld(&g_capture)) st(&g_capture, 0);   // a Map controls cell waiting: F1 cancels it
    else if (!ld(&g_open)) set_open(1);
    else if (ld(&g_screen) == SCREEN_QUIT) close_panel();
    else {
        hover_clear();
        act(IN_BACK);
    }
}

// 1 when the event was the gamepad's F1 or part of it and goes no further
static int pad_toggle(const SDL_Event *e) {
    if (e->type == SDL_EVENT_GAMEPAD_REMOVED) {   // its button releases never come
        combo_done();
        return 0;
    }
    if (e->type != SDL_EVENT_GAMEPAD_BUTTON_DOWN && e->type != SDL_EVENT_GAMEPAD_BUTTON_UP) return 0;
    int b = e->gbutton.button, down = e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    if (b == SDL_GAMEPAD_BUTTON_GUIDE) {
        if (down) quit_toggle();
        return 1;
    }
    if (b != SDL_GAMEPAD_BUTTON_START && b != SDL_GAMEPAD_BUTTON_BACK) return 0;
    SDL_JoystickID w = e->gbutton.which;
    if (combo != COMBO_IDLE) {
        if (down) return 1;
        if (!pad_held(w, SDL_GAMEPAD_BUTTON_START) && !pad_held(w, SDL_GAMEPAD_BUTTON_BACK)) combo_done();
        return 0;   // a release goes on as any other: to input.c once the panel is closed (F1 may have closed it)
    }
    // SDL updates the button state when it queues the event, so both pressed in one poll show held at the first
    // event; the pair then acts once, there.
    if (!down || !pad_held(w, b == SDL_GAMEPAD_BUTTON_START ? SDL_GAMEPAD_BUTTON_BACK : SDL_GAMEPAD_BUTTON_START))
        return 0;
    if (!ld(&g_open)) {
        combo = COMBO_OPENED;
        set_open(1);
    } else if (ld(&g_screen) == SCREEN_QUIT) {
        combo = COMBO_CLOSE;
    } else {   // the page: B, and the pair eaten until both are up
        combo = COMBO_OPENED;
        act(IN_BACK);
    }
    return 1;
}

static void mouse(const SDL_Event *e);

// While a Map controls cell waits for its input (g_capture, or g_page_capture for the page made of the game's widgets):
// the next key, for a keyboard cell, or gamepad button or trigger pressed past half way, for a gamepad cell, becomes
// its binding. Escape or an input of the other kind cancels, and on the host page a click; F11 still switches
// fullscreen. Inputs the panels keep
// (input_bind_code_ok) are ignored. The page's capture ends by letting go of every input the game saw held, as the
// A that started it was held then and its release was kept from the game.
static volatile int32_t g_page_capture;   // 1 + action * 2 + device while the page's capture waits
void menu_page_capture(int a, int dev) { st(&g_page_capture, a < 0 ? 0 : 1 + a * 2 + dev); }
int menu_page_capturing(void) { return ld(&g_page_capture); }

static void capture_end(volatile int32_t *flag, int a, int dev, int code) {
    st(flag, 0);
    if (code >= 0) settings_bind_capture(a, dev, code);
    if (flag == &g_page_capture) input_release(0);
}

static int capture_into(const SDL_Event *e, volatile int32_t *flag, int a, int dev) {
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
        if (e->key.scancode == SDL_SCANCODE_F11) return 0;
        if (e->key.repeat) return 1;
        if (dev != BIND_KEY || e->key.scancode == SDL_SCANCODE_ESCAPE) capture_end(flag, a, dev, -1);
        else if (input_bind_code_ok(BIND_KEY, e->key.scancode)) capture_end(flag, a, BIND_KEY, e->key.scancode);
        return 1;
    case SDL_EVENT_KEY_UP: return e->key.scancode != SDL_SCANCODE_F11;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (dev != BIND_PAD) capture_end(flag, a, dev, -1);
        else if (input_bind_code_ok(BIND_PAD, e->gbutton.button)) capture_end(flag, a, BIND_PAD, e->gbutton.button);
        return 1;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (dev == BIND_PAD && e->gaxis.value > 16384) {
            if (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) capture_end(flag, a, BIND_PAD, BIND_PAD_LTRIGGER);
            if (e->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) capture_end(flag, a, BIND_PAD, BIND_PAD_RTRIGGER);
        }
        return 1;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:   // a click cancels the host page's capture
        if (flag == &g_capture) st(flag, 0);
        return 1;
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
        return 1;
    }
    return 0;
}

static int capture_event(const SDL_Event *e) {
    int a = cur_action();
    if (a < 0) {
        st(&g_capture, 0);
        return 0;
    }
    return capture_into(e, &g_capture, a, bind_col(a));
}

// A keyboard, gamepad or mouse event, which an open panel keeps from the game
static int is_input(const SDL_Event *e) {
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP: case SDL_EVENT_GAMEPAD_AXIS_MOTION: case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: case SDL_EVENT_MOUSE_WHEEL:
        return 1;
    }
    return 0;
}

int menu_sdl_event(const SDL_Event *e) {
    // The host page's display prompt: A keeps the new display, B and F1 go back to the old one. The game's page asks in
    // the game's own dialog, which gets the keys.
    if (menu_previewing() && on_page()) {
        int in = e->type == SDL_EVENT_KEY_DOWN && e->key.repeat ? IN_NONE : input_of(e);
        if (in == IN_OK) preview_finish(1);
        else if (in == IN_BACK || (e->type == SDL_EVENT_KEY_DOWN && e->key.scancode == SDL_SCANCODE_F1))
            preview_finish(0);
        else if (e->type == SDL_EVENT_MOUSE_MOTION || e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) mouse(e);
        return is_input(e) && !(e->type == SDL_EVENT_KEY_DOWN && e->key.scancode == SDL_SCANCODE_F11);
    }
    int pc = ld(&g_page_capture);
    if (pc && !ld(&g_open)) return capture_into(e, &g_page_capture, (pc - 1) / 2, (pc - 1) % 2);
    if (e->type == SDL_EVENT_KEY_DOWN && e->key.scancode == SDL_SCANCODE_F1) {
        if (!e->key.repeat) quit_toggle();
        return 1;
    }
    if (e->type == SDL_EVENT_KEY_UP && e->key.scancode == SDL_SCANCODE_F1) return 1;
    if (drain_event(e)) return 1;
    if (pad_toggle(e)) return 1;
    if (!ld(&g_open)) return 0;
    if (ld(&g_capture)) return capture_event(e);
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
        if (e->key.scancode == SDL_SCANCODE_F11) return 0;   // fullscreen stays with the window
        hover_clear();   // keyboard navigation takes over from the pointer
        act(input_of(e));   // a held arrow walks the list
        return 1;
    case SDL_EVENT_KEY_UP: return e->key.scancode != SDL_SCANCODE_F11;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        hover_clear();
        via_button = e->gbutton.button;
        act(input_of(e));
        via_button = -1;
        return 1;
    case SDL_EVENT_GAMEPAD_BUTTON_UP: return 1;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:   // SDL's +y is down
        if (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) stick(&stick_dir, e->gaxis.value, IN_UP, IN_DOWN);
        if (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) stick(&stick_x, e->gaxis.value, IN_LEFT, IN_RIGHT);
        return 1;
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
        mouse(e);
        return 1;
    }
    return 0;
}

// ---- the panels, in units of `scale` pixels (ui_paint.h), in the palette every host panel shares
#define ADV 4                           // a character's width on average, for text cut to a count of characters
#define REF_H UI_REF_H
#define MARGIN 8
#define TITLE_Y 7
#define HEAD_H 21                       // the title band
// quit panel
#define QUIT_W 212
#define ITEMS_Y (HEAD_H + 8)
#define ITEM_H 15
#define NOTE_Y (ITEMS_Y + ITEM_COUNT * ITEM_H + 6)
#define QUIT_H (NOTE_Y + 10 + 8)
// the PC Settings page
#define PAGE_W 372
#define TABS_Y (HEAD_H + 6)
#define TAB_H 13
#define HINT_W 24                       // the shoulder hints either side of the tabs
#define ROWS_Y (TABS_Y + TAB_H + 6)
#define ROW_H 14
#define APPLY_Y (ROWS_Y + ROWS_FIT * ROW_H + 3)
#define APPLY_W 150
#define DESC_Y (APPLY_Y + ITEM_H + 5)
#define DESC_LINES 4
#define DESC_LH 9
#define BAR_Y (DESC_Y + DESC_LINES * DESC_LH + 7)
#define BAR_H 13
#define PAGE_H (BAR_Y + BAR_H)
#define VALUE_W 190                     // the value column: "<", the text centred, ">"
#define VALUE_X (PAGE_W - MARGIN - VALUE_W - 4)
#define KEY_X 112                       // the Map controls page's keyboard and gamepad columns
#define KEY_W 124
#define PAD_X (KEY_X + KEY_W + 2)
#define PAD_W (PAGE_W - MARGIN - PAD_X)
// the prompts, over the middle of the page
#define BOX_W 260
#define BOX_H 74
#define BOX_X ((PAGE_W - BOX_W) / 2)
#define BOX_Y ((PAGE_H - BOX_H) / 2)
#define BOX_BTN_W 76
_Static_assert(PAGE_H <= REF_H, "the page fits the height a panel is laid out in");

static int panel_w(int screen) { return screen == SCREEN_SETTINGS ? PAGE_W : QUIT_W; }
static int panel_h(int screen) { return screen == SCREEN_SETTINGS ? PAGE_H : QUIT_H + (settings_any_restart_due() ? 10 : 0); }

// ---- UTF-8 text for the panels
// ui_font.c draws every Latin-1 diacritic the six interface languages use (with the system font or its 5x7 bitmap
// fallback), so the text keeps its accents. Only a codepoint outside that set is folded to a safe ASCII stand-in here.
static int panel_cp_ok(uint32_t cp) {
    if (cp >= 0x20 && cp < 0x7f) return 1;
    switch (cp) {
    case 0x00a1: case 0x00bf: case 0x00df:
    case 0x00c0: case 0x00c1: case 0x00c2: case 0x00c3: case 0x00c4: case 0x00c7: case 0x00c8: case 0x00c9:
    case 0x00ca: case 0x00cc: case 0x00cd: case 0x00ce: case 0x00d1: case 0x00d2: case 0x00d3: case 0x00d4:
    case 0x00d5: case 0x00d6: case 0x00d9: case 0x00da: case 0x00db: case 0x00dc:
    case 0x00e0: case 0x00e1: case 0x00e2: case 0x00e3: case 0x00e4: case 0x00e7: case 0x00e8: case 0x00e9:
    case 0x00ea: case 0x00ec: case 0x00ed: case 0x00ee: case 0x00f1: case 0x00f2: case 0x00f3: case 0x00f4:
    case 0x00f5: case 0x00f6: case 0x00f9: case 0x00fa: case 0x00fb: case 0x00fc:
        return 1;
    }
    return 0;
}

// The next codepoint of UTF-8 text s, advancing s; a broken sequence is one character per byte.
static uint32_t panel_cp(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p++;
    int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (more) {
        uint32_t v = c & (0x3f >> more);
        int i = 0;
        for (; i < more && (p[i] & 0xc0) == 0x80; i++) v = v << 6 | (p[i] & 0x3f);
        if (i == more) c = v, p += more;
    }
    *s = (const char *)p;
    return c;
}

// The ASCII stand-in of an out-of-range codepoint
static const char *panel_ascii(uint32_t cp) {
    switch (cp) {
    case 0x00a0: return " ";
    case 0x2018: case 0x2019: case 0x201a: case 0x2032: return "'";
    case 0x00ab: case 0x00bb: case 0x201c: case 0x201d: case 0x201e: return "\"";
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return "-";
    case 0x2026: return "...";
    default: return "?";
    }
}

// s as the panels draw it: UTF-8 text whose codepoints the font covers is returned unchanged; anything else has its
// out-of-range characters folded into safe ASCII (a few buffers in turn, for the window thread).
static const char *T(const char *s) {
    int ok = 1;
    for (const char *p = s; *p;) {
        uint32_t cp = panel_cp(&p);
        if (cp && !panel_cp_ok(cp)) {
            ok = 0;
            break;
        }
    }
    if (ok) return s;
    static char buf[4][1024];
    static int next;
    char *o = buf[next++ & 3];
    size_t k = 0;
    for (const char *p = s; *p && k + 5 < sizeof buf[0];) {
        const char *q = p;
        uint32_t cp = panel_cp(&p);
        if (cp && panel_cp_ok(cp)) {   // keep the original UTF-8 bytes
            size_t n = (size_t)(p - q);
            if (k + n + 1 > sizeof buf[0]) break;
            memcpy(o + k, q, n);
            k += n;
        } else {
            const char *r = panel_ascii(cp);
            size_t n = strlen(r);
            if (k + n + 1 > sizeof buf[0]) break;
            memcpy(o + k, r, n);
            k += n;
        }
    }
    o[k] = 0;
    return o;
}

// Up to max bytes of s into dst (capacity cap), never cutting a UTF-8 character in half; dst is NUL-terminated.
static void text_prefix(char *dst, size_t cap, const char *s, size_t max) {
    if (!cap) return;
    if (max > cap - 1) max = cap - 1;
    size_t n = 0;
    while (s[n] && n < max) {
        unsigned char c = (unsigned char)s[n];
        size_t len = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        size_t k = 1;
        while (k < len && s[n + k]) k++;
        if (n + k > max) break;
        n += k;
    }
    if (n) memcpy(dst, s, n);
    dst[n] = 0;
}

// L reads a key of the locale table; E translates an English label, choice or sentence that settings_schema.c and
// settings_model.c keep in canonical English.
static const char *L(const char *key) { return T(locale_t(key)); }
static const char *E(const char *en) { return T(locale_en(en)); }
static void text_c(const Canvas *cv, float x, float w, float y, const char *s, Rgb c) {
    ui_text_c(cv, x, w, y, s, c, UI_FONT_BODY);
}

// The length of s's first line when lines are broken at spaces to fit w units, at a UTF-8 character boundary
static int wrap_next(const char *s, float w) {
    int n = (int)strlen(s);
    if (ui_text_wn(s, n, UI_FONT_BODY) <= w) return n;
    int fit = 0, space = 0;   // the longest prefix of whole characters that fits, and the last space within it
    while (fit < n) {
        int next = fit + 1;
        while (next < n && ((unsigned char)s[next] & 0xc0) == 0x80) next++;
        if (ui_text_wn(s, next, UI_FONT_BODY) > w) break;
        fit = next;
        if (s[fit] == ' ') space = fit;
    }
    if (space || fit) return space ? space : fit;
    int first = 1;   // not even the first character fits: keep it whole
    while (first < n && ((unsigned char)s[first] & 0xc0) == 0x80) first++;
    return first;
}

// The lines s takes in w units, broken as text_wrap breaks them
static int wrap_lines(const char *s, int w) {
    int l = 0;
    for (; *s; l++) {
        s += wrap_next(s, (float)w);
        while (*s == ' ') s++;
    }
    return l;
}

// Up to `lines` lines of s, broken at spaces to fit w units, from (x, y).
static void text_wrap(const Canvas *cv, int x, int y, int w, int lines, const char *s, Rgb c) {
    for (int l = 0; l < lines && *s; l++, y += DESC_LH) {
        int n = wrap_next(s, (float)w);
        char line[256];
        text_prefix(line, sizeof line, s, (size_t)(n < (int)sizeof line ? n : (int)sizeof line - 1));
        ui_text_at(cv, x, y, line, c);
        s += n;
        while (*s == ' ') s++;
    }
}

// The cursor: the item tinted with the accent and outlined in it
static void cursor(const Canvas *cv, int x, int y, int w, int h) {
    ui_round(cv, x, y, w, h, UI_RADIUS_S, UI_ACCENT, 0.16f);
    ui_round_line(cv, x, y, w, h, UI_RADIUS_S, 0.35f, UI_ACCENT, 0.85f);
}

// A button without the cursor: a faint raised surface, its edge in c when it asks for attention
static void button(const Canvas *cv, int x, int y, int w, int h, const Rgb *edge) {
    ui_round(cv, x, y, w, h, UI_RADIUS_S, UI_WHITE, 0.06f);
    if (edge) ui_round_line(cv, x, y, w, h, UI_RADIUS_S, 0.35f, *edge, 0.75f);
}

// A primary button with the cursor: filled with the accent
static void button_on(const Canvas *cv, int x, int y, int w, int h) {
    ui_round(cv, x, y, w, h, UI_RADIUS_S, UI_ACCENT, 1);
}

static void divider(const Canvas *cv, int x, int y, int w) { ui_round(cv, x, y, w, 0.35f, 0, UI_WHITE, 0.08f); }

// The panel's scale in a window of sw x sh pixels (0: it does not fit), and its size in pixels
static float panel_px(int screen, int sw, int sh, int *w, int *h) {
    return ui_panel_size(panel_w(screen), panel_h(screen), sw, sh, w, h);
}

static float panel_scale(int screen, int sw, int sh) {
    int w, h;
    return panel_px(screen, sw, sh, &w, &h);
}

// ---- the mouse
// Window position (x, y) in window units as panel units (*u, *v); 0 when no panel fits the window. The panel sits in
// the middle of the window's pixels as gfx_present.c draw_menu places it (the swapchain follows the window's size in
// pixels).
static int to_panel(SDL_Window *win, float x, float y, float *u, float *v) {
    int pw = 0, ph = 0, screen = ld(&g_screen);
    if (!win || !SDL_GetWindowSizeInPixels(win, &pw, &ph)) return 0;
    int mw, mh;
    float s = panel_px(screen, pw, ph, &mw, &mh);
    if (!s) return 0;
    float d = SDL_GetWindowPixelDensity(win);
    if (!(d > 0)) d = 1;
    *u = (x * d - (float)((pw - mw) / 2)) / s;
    *v = (y * d - (float)((ph - mh) / 2)) / s;
    return 1;
}

static int inside(float u, float v, int x, int y, int w, int h) { return u >= x && u < x + w && v >= y && v < y + h; }

// The prompt button of count under (u, v) as box_button places them, -1 for none
static int box_button_at(float u, float v, int count) {
    int gap = (BOX_W - count * BOX_BTN_W) / (count + 1);
    for (int i = 0; i < count; i++)
        if (inside(u, v, BOX_X + gap + i * (BOX_BTN_W + gap), BOX_Y + BOX_H - 19, BOX_BTN_W, ITEM_H - 3)) return i;
    return -1;
}

static int bar_hint_at(float u);   // the button bar's hint under u: IN_BACK, IN_OK or IN_NONE (painting, below)

// B or A from the button bar: on the display prompt Revert or Keep
static void bar_act(int in) {
    if (in == IN_NONE) return;
    if (menu_previewing()) preview_finish(in == IN_OK);
    else act(in);
}

// The mouse wheel's step count, positive away from the user (SDL's sign; FLIPPED reversed). High-resolution wheels
// and touchpads send fractions, which accumulate here until they make a whole notch. Window thread.
static int wheel_steps(const SDL_MouseWheelEvent *w) {
    float y = w->direction == SDL_MOUSEWHEEL_FLIPPED ? -w->y : w->y;
    if (y == 0) return 0;
    wheel_acc += y;
    if (wheel_acc > 10) wheel_acc = 10;
    if (wheel_acc < -10) wheel_acc = -10;
    int n = (int)wheel_acc;
    wheel_acc -= (float)n;
    return n;
}

// Moves the first row shown of a tab longer than the page by d, keeping the cursor on a row that is in view (the
// Apply row stays selected when it is).
static void scroll_rows(int d) {
    int tab = ld(&g_tab), n = settings_tabs[tab].n, vis = rows_vis(tab);
    if (n <= vis) return;
    int max = n - vis, sc = ld(&g_scroll) + d;
    if (sc < 0) sc = 0;
    if (sc > max) sc = max;
    st(&g_scroll, sc);
    int sel = ld(&g_row);
    if (sel < n) {   // a row: bring it back inside the shown window
        if (sel < sc) sel = sc;
        else if (sel >= sc + vis) sel = sc + vis - 1;
        st(&g_row, sel);
    }
}

static void page_mouse(const SDL_Event *e, float u, float v, int click, int right, int wheel) {
    if (click || wheel) notice_clear();
    hover_clear();   // set again below for the bar and the tab strip
    if (v >= BAR_Y && v < BAR_Y + BAR_H) {
        int h = right ? IN_NONE : bar_hint_at(u);
        st(&g_hover_bar, h);
        if (click && !right) bar_act(h);
        return;
    }
    if (menu_previewing()) {   // Keep / Revert: hovering picks the button, a click answers
        int i = box_button_at(u, v, 2);
        if (!wheel) st(&g_preview_sel, i >= 0 ? i : 0);
        if (click && !right && i >= 0) preview_finish(i == 0);
        return;
    }
    if (ld(&g_prompt) == PROMPT_LEAVE) {   // hovering picks the button; a right click keeps editing
        int i = box_button_at(u, v, LEAVE_COUNT);
        if (!wheel && i >= 0) st(&g_prompt_sel, i);
        if (click && right) st(&g_prompt, PROMPT_NONE);
        else if (click && i >= 0) prompt_pick();
        return;
    }
    if (ld(&g_prompt) == PROMPT_FAILED) {
        if (click && (right || box_button_at(u, v, 1) == 0)) st(&g_prompt, PROMPT_NONE);
        return;
    }
    int tab = ld(&g_tab);
    const Tab *t = &settings_tabs[tab];
    if (v >= TABS_Y && v < TABS_Y + TAB_H) {   // the tabs, the shoulder hints, or Map controls' way back
        if (click && right) {   // a right click on the tab strip goes back, as anywhere else outside a row
            back();
            return;
        }
        if (tab == TAB_MAP) {
            int on_back = inside(u, v, MARGIN, TABS_Y, 2 + ui_text_w(E("Controls")), TAB_H);
            st(&g_hover_tab, on_back ? HOVER_BACK : HOVER_NONE);
            if (click && on_back) back();
            return;
        }
        int count = settings_tab_count(), tw = (PAGE_W - 2 * MARGIN - 2 * HINT_W) / count, x0 = MARGIN + HINT_W;
        int hover = HOVER_NONE;
        if (u >= MARGIN && u < x0) hover = HOVER_PREV;
        else if (u >= x0 + count * tw && u < PAGE_W - MARGIN) hover = HOVER_NEXT;
        else if (u >= x0 && u < x0 + count * tw) hover = (int)((u - x0) / tw);
        if (wheel) {   // the wheel over the tab strip walks the tabs
            int steps = wheel_steps(&e->wheel);
            if (steps) switch_tab(steps < 0 ? 1 : -1);
            st(&g_hover_tab, hover);
            return;
        }
        st(&g_hover_tab, hover);
        if (!click) return;
        if (hover == HOVER_PREV) switch_tab(-1);
        else if (hover == HOVER_NEXT) switch_tab(1);
        else if (hover >= 0 && hover < count && hover != tab) set_tab(hover);
        return;
    }
    if (wheel) {   // scroll a tab longer than the page; the selection stays in view
        if (t->n > rows_vis(tab)) {
            int steps = wheel_steps(&e->wheel);
            for (int k = 0; k < steps; k++) scroll_rows(-1);
            for (int k = 0; k > steps; k--) scroll_rows(1);
        }
        return;
    }
    int sc = ld(&g_scroll), vis = rows_vis(tab);
    for (int i = sc; i < t->n && i < sc + vis; i++) {
        if (!inside(u, v, MARGIN, ROWS_Y + (i - sc + rows_top(tab)) * ROW_H, PAGE_W - 2 * MARGIN, ROW_H - 2)) continue;
        const Row *r = &t->rows[i];
        st(&g_row, i);
        if (r->bind) {   // a Map controls cell: hovering picks its column, a click waits for its input, a right click clears
            int a = r->bind - 1;
            int col = u >= PAD_X && u < PAD_X + PAD_W ? BIND_PAD : u >= KEY_X && u < KEY_X + KEY_W ? BIND_KEY : -1;
            if (col == BIND_PAD && !input_action_has_pad(a)) col = -1;
            if (col >= 0) st(&g_col, col);
            if (click && col >= 0) {
                if (right) bind_clear();
                else if (!cfg_from_env(input_bind_cfg(a, col))) st(&g_capture, 1);
            }
            return;
        }
        if (!click) return;
        // "<" and ">" step without going round; elsewhere a click is A, which goes round (or picks an action) and a
        // right click cycles the choice backward
        int minus = u >= VALUE_X && u < VALUE_X + 12, plus = u >= VALUE_X + VALUE_W - 12 && u < VALUE_X + VALUE_W;
        if (right) change(-1, minus || r->act ? 0 : 1);
        else if (minus) change(-1, 0);
        else change(1, !plus);
        return;
    }
    if (inside(u, v, (PAGE_W - APPLY_W) / 2, APPLY_Y, APPLY_W, ITEM_H - 3)) {
        st(&g_row, t->n);
        if (click && !right) apply();
        return;
    }
    if (click && right) back();
}

static void mouse(const SDL_Event *e) {
    int click = e->type == SDL_EVENT_MOUSE_BUTTON_DOWN, wheel = e->type == SDL_EVENT_MOUSE_WHEEL;
    if (e->type != SDL_EVENT_MOUSE_MOTION && !click && !wheel) return;
    int right = click && e->button.button == SDL_BUTTON_RIGHT;
    if (click && e->button.button != SDL_BUTTON_LEFT && !right) return;
    float x = wheel ? e->wheel.mouse_x : click ? e->button.x : e->motion.x;
    float y = wheel ? e->wheel.mouse_y : click ? e->button.y : e->motion.y;
    SDL_WindowID id = wheel ? e->wheel.windowID : click ? e->button.windowID : e->motion.windowID;
    float u, v;
    if (!to_panel(SDL_GetWindowFromID(id), x, y, &u, &v)) return;
    if (ld(&g_screen) == SCREEN_SETTINGS) {
        page_mouse(e, u, v, click, right, wheel);
        return;
    }
    if (right || u < MARGIN || u >= QUIT_W - MARGIN) return;
    if (wheel) {   // the quit panel: the wheel walks the items
        int steps = wheel_steps(&e->wheel);
        if (steps) st(&g_sel, ((ld(&g_sel) - steps) % ITEM_COUNT + ITEM_COUNT) % ITEM_COUNT);
        return;
    }
    for (int i = 0; i < ITEM_COUNT; i++) {   // the quit panel: hovering selects an item, a click picks it
        if (v < ITEMS_Y + i * ITEM_H || v >= ITEMS_Y + i * ITEM_H + ITEM_H - 2) continue;
        st(&g_sel, i);
        if (click) pick();
        return;
    }
}

// ---- test hook
// CRAFTED_MENU_TEST=<present>: at that present the quit panel opens, then the PC Settings page at each tab in turn,
// the Map controls page and the leave prompt; each page's window image is saved as menu-test-quit.png,
// menu-test-<tab>.png and menu-test-leave.png in CRAFTED_MENU_TEST_DIR (default: the working directory). A page is
// shot once it is on screen: menu_paint counts the presents that record the panel (g_paints), and the shot is asked for after the
// second paint that began after the page was set (the first may have read the page before), so the present that
// takes it (the one after the request, gfx_present.c present_image) shows that page. The next page waits until the
// shot is saved and at least 10 game presents have passed, so slow presents (after a load, under gamescope) cannot
// shift the pages. 30 presents after the last shot the panel closes. The game's input is left alone (no
// input_release), so a run with an input script keeps its clock; nothing is staged or saved.
static volatile uint32_t g_paints;   // menu_paint: presents that recorded the panel, on the present thread

#define TEST_MIN_PRESENTS 10    // game presents a page stays at least
#define TEST_TIMEOUT 600        // game presents a page waits for its shot before the hook gives it up

static void test_shot_name(int page, int pages, char *name, size_t cap) {
    if (!page) snprintf(name, cap, "quit");
    else if (page == pages) snprintf(name, cap, "leave");
    else snprintf(name, cap, "%s", settings_tabs[page == pages - 1 ? TAB_MAP : page - 1].name);
    for (char *p = name; *p; p++) *p = (char)(*p >= 'A' && *p <= 'Z' ? *p - 'A' + 'a' : *p == ' ' ? '-' : *p);
}

void menu_test_frame(uint64_t n) {
    static uint64_t at = (uint64_t)-1, since, closing;   // since: the present the page was set
    static int page = -1, asked;
    static uint32_t paints0;
    if (at == (uint64_t)-1) {
        const char *e = cfg_get("CRAFTED_MENU_TEST");
        at = e ? strtoull(e, NULL, 10) : 0;
        if (at) rt_log("menu: test hook: open at present %llu", (unsigned long long)at);
    }
    if (!at || n < at) return;
    int pages = settings_tab_count() + 2;   // the quit panel is 0, then the tabs, Map controls and the leave prompt
    if (closing) {
        if (n >= closing) {
            st(&g_prompt, PROMPT_NONE);
            st(&g_open, 0);
            at = 0;
            rt_log("menu: test hook: closed");
        }
        return;
    }
    if (page >= 0) {
        uint32_t painted = __atomic_load_n(&g_paints, __ATOMIC_ACQUIRE) - paints0;
        if (!asked && painted >= 2) {
            const char *dir = cfg_get("CRAFTED_MENU_TEST_DIR");
            char path[1024], name[32];
            test_shot_name(page, pages, name, sizeof name);
            snprintf(path, sizeof path, "%s%smenu-test-%s.png", dir ? dir : "", dir ? "/" : "", name);
            gfx_present_shot(path);
            asked = 1;
        }
        int saved = asked && !gfx_present_shot_pending();
        if (!saved && n - since < TEST_TIMEOUT) return;
        if (!saved) rt_log("menu: test hook: page %d not shot in %d presents (%u painted)", page, TEST_TIMEOUT, painted);
        else if (n - since < TEST_MIN_PRESENTS) return;
        if (page == pages) {
            closing = n + 30;
            return;
        }
    }
    page++;
    st(&g_screen, page ? SCREEN_SETTINGS : SCREEN_QUIT);
    st(&g_sel, ITEM_RESUME);
    st(&g_tab, page == 0 || page == pages ? 0 : page == pages - 1 ? TAB_MAP : page - 1);
    st(&g_row, 0);
    st(&g_scroll, 0);
    st(&g_prompt_sel, LEAVE_APPLY);
    st(&g_prompt, page == pages ? PROMPT_LEAVE : PROMPT_NONE);
    st(&g_open, 1);
    paints0 = __atomic_load_n(&g_paints, __ATOMIC_ACQUIRE);
    since = n;
    asked = 0;
}

// ---- painting
static int paint_screen;   // the present thread: the screen menu_layout sized, which menu_paint then draws

int menu_layout(int sw, int sh, int *w, int *h) {
    if (!ld(&g_open)) return 0;
    int screen = ld(&g_screen);
    if (!panel_px(screen, sw, sh, w, h)) return 0;
    paint_screen = screen;
    return 1;
}

// The title, at the left of the title band over a divider
static void header(const Canvas *cv, int w, const char *title) {
    ui_text_ex(cv, MARGIN + 2, TITLE_Y, title, UI_TEXT, UI_FONT_TITLE);
    divider(cv, MARGIN, HEAD_H, w - 2 * MARGIN);
}

static void paint_quit(const Canvas *cv) {
    int sel = ld(&g_sel);
    header(cv, QUIT_W, "Yoshi");
    for (int i = 0; i < ITEM_COUNT; i++) {
        int y = ITEMS_Y + i * ITEM_H;
        if (i == sel) cursor(cv, MARGIN, y, QUIT_W - 2 * MARGIN, ITEM_H - 3);
        else button(cv, MARGIN, y, QUIT_W - 2 * MARGIN, ITEM_H - 3, NULL);
        ui_text_c(cv, MARGIN, QUIT_W - 2 * MARGIN, y + 2.5f, L(item_text[i]), UI_TEXT,
                  i == sel ? UI_FONT_BOLD : UI_FONT_BODY);
    }
    ui_text_c(cv, 0, QUIT_W, NOTE_Y, CRAFTED_GAME_TITLE, UI_TEXT3, UI_FONT_SMALL);
    if (settings_any_restart_due())
        ui_text_c(cv, 0, QUIT_W, NOTE_Y + 10, L("ui.restart_to_apply"), UI_WARN, UI_FONT_SMALL);
}

// Input names as input.c spells them ("RETURN / SPACE", "D-PAD UP") in title case ("Return / Space", "D-Pad Up"). A
// word of letters keeps only its first capital, unless it is one letter or two without a vowel, which name a button
// ("A", "L", "ZL", "ZR").
static void title_case(char *s) {
    for (char *w = s; *w;) {
        char *e = w;
        int letters = 1, vowel = 0;
        for (; *e && *e != ' ' && *e != '-' && *e != '/'; e++) {
            letters &= (*e >= 'A' && *e <= 'Z') || (*e >= 'a' && *e <= 'z');
            vowel |= strchr("AEIOUaeiou", *e) != NULL;
        }
        if (letters && (e - w > 2 || (e - w == 2 && vowel)))
            for (char *c = w + 1; c < e; c++) *c = (char)(*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
        w = *e ? e + 1 : e;
    }
}

// A Map controls row at y: the action, its keys, its gamepad inputs (a stick direction: the stick, dimmed). The cell
// with the cursor is outlined on the selected row.
static void paint_bind(const Canvas *cv, int a, int y, int selected) {
    char name[32];
    snprintf(name, sizeof name, "%s", input_action_label(a));
    title_case(name);
    ui_text_at(cv, MARGIN + 6, y + 2, E(name), UI_TEXT);
    int col = bind_col(a), capture = selected && ld(&g_capture);
    for (int d = BIND_KEY; d <= BIND_PAD; d++) {
        int x = d == BIND_KEY ? KEY_X : PAD_X, w = d == BIND_KEY ? KEY_W : PAD_W;
        char buf[64];
        const char *v = buf;
        Rgb c = UI_TEXT2;
        if (d == BIND_PAD && !input_action_has_pad(a)) {
            v = input_action_label(a)[0] == 'L' ? L("ui.map.lstick") : L("ui.map.rstick");
            c = UI_TEXT3;
        } else if (capture && d == col) {
            v = d == BIND_KEY ? L("ui.map.press_key") : L("ui.map.press_button");
            c = UI_ACCENT;
        } else {
            int32_t p = settings_shown_bind(a, d);
            input_bind_text(d, p, buf, sizeof buf, w / ADV);
            title_case(buf);
            c = ld(&settings_bind[a][d]) ? UI_CHANGED : cfg_from_env(input_bind_cfg(a, d)) ? UI_WARN :
                p ? (selected ? UI_TEXT : UI_TEXT2) : UI_TEXT3;
        }
        if (selected && d == col) ui_round(cv, x + 2, y + 1.5f, w - 4, ROW_H - 6, UI_RADIUS_S, UI_WHITE, 0.10f);
        ui_text_c(cv, x, w, y + 2, v, c, capture && d == col ? UI_FONT_BOLD : UI_FONT_BODY);
    }
}

// The help line of the Map controls row of action a
static const char *bind_desc(int a, char *buf, size_t cap) {
    char label[32];
    snprintf(label, sizeof label, "%s", input_action_label(a));
    title_case(label);
    const char *name = locale_en(label);
    int dev = bind_col(a);
    char ok[32], clear[32];
    if (ld(&g_capture)) {
        const char *fmt = dev == BIND_KEY ? locale_t("ui.map.press_key_for") : locale_t("ui.map.press_button_for");
        snprintf(buf, cap, fmt, name);
    } else if (ld(&settings_locked_binding) == 1 + a * 2 + dev) {
        snprintf(buf, cap, "%s", locale_t("ui.map.locked"));
    } else if (cfg_from_env(input_bind_cfg(a, dev))) {
        snprintf(buf, cap, locale_t("ui.help.env_override"), input_bind_cfg(a, dev));
    } else {
        snprintf(buf, cap, locale_t("ui.map.hint"),
                 input_button_hint(INPUT_ACT_A, ok, sizeof ok), input_button_hint(INPUT_ACT_X, clear, sizeof clear),
                 input_action_has_pad(a) ? "" : locale_t("ui.map.hint_pad_always"));
    }
    return buf;
}

// A row's help line: an environment override, a restart due, the reason it has no effect, else its description
static void row_help(const Canvas *cv, int tab, int sel, const Row *r) {
    int x = MARGIN + 4, w = PAGE_W - 2 * MARGIN - 8;
    const char *unused = r->act ? NULL : settings_row_unused(r);
    if (!r->act && cfg_from_env(r->key)) {
        char note[192];
        snprintf(note, sizeof note, locale_t("ui.help.env_override"), r->key);
        text_wrap(cv, x, DESC_Y, w, DESC_LINES, T(note), UI_WARN);
    } else if (!r->act && !ld(&settings_pending[tab][sel]) && settings_restart_due(tab, sel)) {
        text_wrap(cv, x, DESC_Y, w, DESC_LINES, L("ui.help.saved_restart"), UI_WARN);
    } else if (unused) {
        text_wrap(cv, x, DESC_Y, w, DESC_LINES, E(unused), UI_WARN);
    } else {
        text_wrap(cv, x, DESC_Y, w, DESC_LINES, r->act ? E(r->desc) : T(locale_help(r->key, r->desc)), UI_TEXT2);
    }
}

// The button bar's hints for what is on the page: B's, A's, and whether the tab switch shows
static void bar_texts(const char **ok_key, const char **back_key, int *tabs) {
    *tabs = 0;
    if (menu_previewing()) *ok_key = "ui.bar.keep", *back_key = "ui.bar.revert";
    else if (ld(&g_prompt) == PROMPT_LEAVE) *ok_key = "ui.bar.confirm", *back_key = "ui.bar.keep_editing";
    else if (ld(&g_prompt) == PROMPT_FAILED) *ok_key = "ui.bar.ok", *back_key = "ui.bar.back";
    else {
        *ok_key = "ui.bar.confirm", *back_key = "ui.bar.back";
        *tabs = ld(&g_tab) != TAB_MAP && settings_tab_count() > 1;
    }
}

// The bar's three texts: B's (Back), A's (Confirm / Keep / OK) and the shoulder hint after them (empty when none)
static void bar_parts(char *back, size_t bcap, char *ok, size_t ocap, char *tail, size_t tcap) {
    const char *ok_key, *back_key;
    int tabs;
    char a[32], b[32];
    bar_texts(&ok_key, &back_key, &tabs);
    snprintf(back, bcap, "%s %s", input_button_hint(INPUT_ACT_B, b, sizeof b), L(back_key));
    snprintf(ok, ocap, "%s %s", input_button_hint(INPUT_ACT_A, a, sizeof a), L(ok_key));
    tail[0] = 0;
    if (tabs) snprintf(tail, tcap, "%s %s", input_shoulder_text(), L("ui.bar.tab"));
}

// The bar's text into line, and the units its B part (*back_w) and its B and A parts (*ok_end) take from its start
static void bar_line(char *line, size_t cap, int *back_w, int *ok_end) {
    char back[64], ok[64], tail[96];
    bar_parts(back, sizeof back, ok, sizeof ok, tail, sizeof tail);
    int n = snprintf(line, cap, "%s   %s", back, ok);
    *back_w = ui_text_w(back);
    *ok_end = ui_text_w(line);
    if (tail[0] && n > 0 && n < (int)cap) snprintf(line + n, cap - n, "   %s", tail);
}

// The button bar: the hint under the pointer (g_hover_bar) gets a soft pill behind it and brighter text
static void hint_bar(const Canvas *cv) {
    char back[64], ok[64], tail[96], line[160];
    bar_parts(back, sizeof back, ok, sizeof ok, tail, sizeof tail);
    int n = snprintf(line, sizeof line, "%s   %s", back, ok);
    if (tail[0] && n > 0 && n < (int)sizeof line) snprintf(line + n, sizeof line - n, "   %s", tail);
    divider(cv, MARGIN, BAR_Y - 2, PAGE_W - 2 * MARGIN);
    int hover = ld(&g_hover_bar);
    if (hover != IN_BACK && hover != IN_OK) {
        ui_text_at(cv, PAGE_W - MARGIN - ui_text_w(line), BAR_Y + 2, line, UI_TEXT2);
        return;
    }
    float x = PAGE_W - MARGIN - ui_text_w(line), sep = ui_text_wf("   ", UI_FONT_BODY);
    float bw = ui_text_wf(back, UI_FONT_BODY), ow = ui_text_wf(ok, UI_FONT_BODY);
    if (hover == IN_BACK) ui_round(cv, x - 2, BAR_Y, bw + 4, BAR_H - 2, UI_RADIUS_S, UI_WHITE, 0.10f);
    else ui_round(cv, x + bw + sep - 2, BAR_Y, ow + 4, BAR_H - 2, UI_RADIUS_S, UI_WHITE, 0.10f);
    ui_text_at(cv, x, BAR_Y + 2, back, hover == IN_BACK ? UI_TEXT : UI_TEXT2);
    ui_text_at(cv, x + bw + sep, BAR_Y + 2, ok, hover == IN_OK ? UI_TEXT : UI_TEXT2);
    if (tail[0]) ui_text_at(cv, x + bw + sep + ow + sep, BAR_Y + 2, tail, UI_TEXT2);
}

static int bar_hint_at(float u) {
    char line[160];
    int back_w, ok_end;
    bar_line(line, sizeof line, &back_w, &ok_end);
    float x = u - (PAGE_W - MARGIN - ui_text_w(line)), sep = ui_text_wf("   ", UI_FONT_BODY);
    return x >= 0 && x < back_w ? IN_BACK : x >= back_w + sep && x < ok_end ? IN_OK : IN_NONE;
}

// The Report a problem notice: a non-blocking banner over the help area, in the accent colour on success or the
// warning colour on failure, with the generated file name.
static void paint_notice(const Canvas *cv) {
    int n = __atomic_load_n(&g_notice, __ATOMIC_ACQUIRE);
    if (!n) return;
    int slot = (n - 1) & 1, ok = ((n - 1) >> 1) == 0;
    const char *fmt = L(ok ? "ui.notice.report_ok" : "ui.notice.report_fail");
    char msg[192];
    if (ok) snprintf(msg, sizeof msg, fmt, notice_file[slot]);
    else snprintf(msg, sizeof msg, "%s", fmt);
    int x = MARGIN + 2, w = PAGE_W - 2 * MARGIN - 4;
    ui_round(cv, x, DESC_Y - 2, w, 30, UI_RADIUS_S, ok ? UI_ACCENT : UI_WARN, 0.14f);
    ui_round_line(cv, x, DESC_Y - 2, w, 30, UI_RADIUS_S, 0.35f, ok ? UI_ACCENT : UI_WARN, 0.75f);
    text_wrap(cv, x + 5, DESC_Y + 1, w - 10, 3, T(msg), ok ? UI_ACCENT : UI_WARN);
}

// A prompt's card over the page, the page behind it dimmed
static void box(const Canvas *cv, const char *title_key) {
    ui_round(cv, 0, 0, PAGE_W, PAGE_H, UI_RADIUS, UI_BLACK, 0.45f);
    ui_round(cv, BOX_X, BOX_Y, BOX_W, BOX_H, UI_RADIUS, UI_CARD_HI, 1);
    ui_round_line(cv, BOX_X, BOX_Y, BOX_W, BOX_H, UI_RADIUS, 0.35f, UI_WHITE, 0.10f);
    ui_text_c(cv, BOX_X, BOX_W, BOX_Y + 6, L(title_key), UI_TEXT, UI_FONT_BOLD);
    divider(cv, BOX_X + 8, BOX_Y + 19, BOX_W - 16);
}

static void box_button(const Canvas *cv, int i, int count, const char *key, int selected) {
    int gap = (BOX_W - count * BOX_BTN_W) / (count + 1), x = BOX_X + gap + i * (BOX_BTN_W + gap), y = BOX_Y + BOX_H - 19;
    if (selected) button_on(cv, x, y, BOX_BTN_W, ITEM_H - 3);
    else button(cv, x, y, BOX_BTN_W, ITEM_H - 3, NULL);
    ui_text_c(cv, x, BOX_BTN_W, y + 2.5f, L(key), selected ? UI_ON_ACCENT : UI_TEXT,
              selected ? UI_FONT_BOLD : UI_FONT_BODY);
}

// The display prompt, the leave prompt or a failed Apply, over the page
static void paint_prompt(const Canvas *cv) {
    char line[128];
    uint64_t until = __atomic_load_n(&settings_preview_until, __ATOMIC_ACQUIRE);
    if (until) {
        uint64_t now = plat_now_ns();
        unsigned left = until > now ? (unsigned)((until - now + 999999999) / 1000000000) : 0;
        box(cv, "ui.prompt.keep_display");
        snprintf(line, sizeof line, locale_t("ui.prompt.reverting"), left);
        text_c(cv, BOX_X, BOX_W, BOX_Y + 27, T(line), UI_CHANGED);
        int sel = ld(&g_preview_sel) == 1 ? 1 : 0;   // Keep unless the pointer is on Revert
        box_button(cv, 0, 2, "ui.bar.keep", sel == 0);
        box_button(cv, 1, 2, "ui.bar.revert", sel == 1);
    } else if (ld(&g_prompt) == PROMPT_LEAVE) {
        int n = settings_pending_count();
        box(cv, "ui.prompt.apply_changes");
        snprintf(line, sizeof line, locale_t(n == 1 ? "ui.prompt.not_applied_one" : "ui.prompt.not_applied_many"), n);
        text_c(cv, BOX_X, BOX_W, BOX_Y + 27, T(line), UI_TEXT2);
        static const char *const leave_key[LEAVE_COUNT] = {"ui.apply", "ui.prompt.discard", "ui.bar.keep_editing"};
        for (int i = 0; i < LEAVE_COUNT; i++)
            box_button(cv, i, LEAVE_COUNT, leave_key[i], i == ld(&g_prompt_sel));
    } else {
        box(cv, "ui.prompt.could_not_apply");
        text_wrap(cv, BOX_X + 8, BOX_Y + 24, BOX_W - 16, 3,
                  L(ld(&settings_save_failed) == 2 ? "ui.prompt.mode_failed" : "ui.prompt.save_failed"), UI_WARN);
        box_button(cv, 0, 1, "ui.bar.ok", 1);
    }
}

// A key or button name in a key cap, centred in w at x; hot for the cap under the pointer
static void keycap(const Canvas *cv, float x, float w, float y, const char *s, int hot) {
    if (!*s) return;
    float tw = ui_text_wf(s, UI_FONT_SMALL_BOLD), cw = tw + 6 < 10 ? 10 : tw + 6;
    ui_round(cv, x + (w - cw) / 2, y, cw, 10, 2, UI_WHITE, hot ? 0.22f : 0.10f);
    ui_text_c(cv, x, w, y + 1.5f, s, hot ? UI_TEXT : UI_TEXT2, UI_FONT_SMALL_BOLD);
}

// The tabs between the shoulder buttons' hints ("L" and "R", "Q" and "E", ...), or on the Map controls page the way
// back. The tab, shoulder hint or back link under the pointer (hover) is tinted while no prompt is over the page.
static void tab_bar(const Canvas *cv, int tab, int prompt) {
    int hover = prompt ? HOVER_NONE : ld(&g_hover_tab);
    if (tab == TAB_MAP) {
        float x = MARGIN + 2;
        const char *controls = L("tab.controls");
        if (hover == HOVER_BACK) {
            float cw = ui_text_wf(controls, UI_FONT_BODY);
            ui_round(cv, x - 2, TABS_Y + 0.5f, cw + 4, TAB_H - 2, UI_RADIUS_S, UI_WHITE, 0.10f);
        }
        ui_text_at(cv, x, TABS_Y + 3, controls, hover == HOVER_BACK ? UI_TEXT : UI_TEXT2);
        x += ui_text_wf(controls, UI_FONT_BODY) + 3;
        ui_text_at(cv, x, TABS_Y + 3, ">", UI_TEXT3);
        x += ui_text_wf(">", UI_FONT_BODY) + 3;
        ui_text_ex(cv, x, TABS_Y + 3, L("tab.map_controls"), UI_TEXT, UI_FONT_BOLD);
        return;
    }
    int count = settings_tab_count(), tw = (PAGE_W - 2 * MARGIN - 2 * HINT_W) / count;
    const char *hint = input_shoulder_text(), *slash = strchr(hint, '/');
    char left[8] = "", right[8] = "";
    if (slash) {
        int n = (int)(slash - hint);
        while (n > 0 && hint[n - 1] == ' ') n--;
        snprintf(left, sizeof left, "%.*s", n, hint);
        snprintf(right, sizeof right, "%s", slash + 1 + strspn(slash + 1, " "));
    }
    keycap(cv, MARGIN, HINT_W, TABS_Y + 1.5f, left, hover == HOVER_PREV);
    keycap(cv, PAGE_W - MARGIN - HINT_W, HINT_W, TABS_Y + 1.5f, right, hover == HOVER_NEXT);
    for (int i = 0; i < count; i++) {
        int x = MARGIN + HINT_W + i * tw;
        const char *name = E(settings_tabs[i].name);
        int hot = i != tab && i == hover;
        if (i == tab) {   // the open tab: bold, a pill of the accent under it
            float w = ui_text_wf(name, UI_FONT_BOLD);
            ui_round(cv, x + (tw - w) / 2, TABS_Y + TAB_H - 1.5f, w, 1.1f, 0.55f, UI_ACCENT, 1);
        } else if (hot) {   // a tab under the pointer: a soft pill behind it
            float w = ui_text_wf(name, UI_FONT_BOLD) + 8;
            ui_round(cv, x + (tw - w) / 2, TABS_Y + 0.5f, w, TAB_H - 2, UI_RADIUS_S, UI_WHITE, 0.10f);
        }
        ui_text_c(cv, x, tw, TABS_Y + 3, name, i == tab || hot ? UI_TEXT : UI_TEXT2,
                  i == tab || hot ? UI_FONT_BOLD : UI_FONT_BODY);
    }
}

static void paint_row(const Canvas *cv, int tab, int i, int y, int on) {
    const Row *r = &settings_tabs[tab].rows[i];
    if (on) cursor(cv, MARGIN + 2, y, PAGE_W - 2 * MARGIN - 4, ROW_H - 3);
    if (r->bind) {
        paint_bind(cv, r->bind - 1, y, on);
        return;
    }
    int unused = !r->act && settings_row_unused(r) != NULL;
    ui_text_at(cv, MARGIN + 6, y + 2, E(r->label), unused ? UI_TEXT3 : UI_TEXT);
    char buf[48];
    if (r->act) {
        const char *v = E(r->act->text(buf, sizeof buf));
        text_c(cv, VALUE_X, VALUE_W, y + 2, v, r->act == &settings_map_act ? UI_TEXT3 : on ? UI_TEXT : UI_TEXT2);   // Open is a hint
        if (on && r->act->step) {
            ui_text_at(cv, VALUE_X + 2, y + 2, "<", UI_TEXT);
            ui_text_at(cv, VALUE_X + VALUE_W - 6, y + 2, ">", UI_TEXT);
        }
        return;
    }
    int idx = settings_shown_index(tab, i), due = !ld(&settings_pending[tab][i]) && settings_restart_due(tab, i);
    char lbuf[128];   // the value in the active interface language, with its live state
    const char *v = T(locale_value(settings_row_text(r, idx, buf, sizeof buf), lbuf, sizeof lbuf));
    char vbuf[96];
    if (due) {
        char shortv[48];
        text_prefix(shortv, sizeof shortv, v, 21);
        snprintf(vbuf, sizeof vbuf, "%s (%s)", shortv, T(locale_t("ui.restart_marker")));
        v = vbuf;
    }
    Rgb vc = ld(&settings_pending[tab][i]) ? UI_CHANGED : cfg_from_env(r->key) || due ? UI_WARN : unused ? UI_TEXT3 :
             on ? UI_TEXT : UI_TEXT2;
    text_c(cv, VALUE_X, VALUE_W, y + 2, v, vc);
    if (on && !unused) {
        ui_text_at(cv, VALUE_X + 2, y + 2, "<", idx > 0 || idx < 0 ? UI_TEXT : UI_TEXT3);
        ui_text_at(cv, VALUE_X + VALUE_W - 6, y + 2, ">", idx < r->n - 1 ? UI_TEXT : UI_TEXT3);
    }
}

static void paint_settings(const Canvas *cv) {
    int tab = ld(&g_tab), sel = ld(&g_row), prompt = ld(&g_prompt) || menu_previewing();
    const Tab *t = &settings_tabs[tab];
    header(cv, PAGE_W, tab == TAB_MAP ? L("tab.map_controls") : L("ui.pc_settings"));
    tab_bar(cv, tab, prompt);
    divider(cv, MARGIN, TABS_Y + TAB_H + 1, PAGE_W - 2 * MARGIN);
    int sc = ld(&g_scroll), vis = rows_vis(tab);
    if (t->controls) {
        ui_text_c(cv, KEY_X, KEY_W, ROWS_Y + 2, L("ui.map.keyboard"), UI_TEXT3, UI_FONT_SMALL_BOLD);
        ui_text_c(cv, PAD_X, PAD_W, ROWS_Y + 2, L("ui.map.gamepad"), UI_TEXT3, UI_FONT_SMALL_BOLD);
    }
    if (t->n > vis) {   // the scroll bar, in the right margin
        int top = ROWS_Y + rows_top(tab) * ROW_H, h = vis * ROW_H - 3;
        ui_round(cv, PAGE_W - MARGIN + 3, top, 1.4f, h, 0.7f, UI_WHITE, 0.06f);
        ui_round(cv, PAGE_W - MARGIN + 3, top + (float)h * sc / t->n, 1.4f, (float)h * vis / t->n, 0.7f, UI_WHITE, 0.30f);
    }
    for (int i = sc; i < t->n && i < sc + vis; i++)
        paint_row(cv, tab, i, ROWS_Y + (i - sc + rows_top(tab)) * ROW_H, i == sel && !prompt);
    // Apply (N changes), shared by every tab
    int pending = settings_pending_count(), ax = (PAGE_W - APPLY_W) / 2, on = sel == t->n && !prompt;
    char apply_text[64];
    if (!pending) snprintf(apply_text, sizeof apply_text, "%s", L("ui.apply"));
    else snprintf(apply_text, sizeof apply_text, locale_t(pending == 1 ? "ui.apply_one" : "ui.apply_many"), pending);
    if (on) button_on(cv, ax, APPLY_Y, APPLY_W, ITEM_H - 3);
    else button(cv, ax, APPLY_Y, APPLY_W, ITEM_H - 3, pending ? &UI_CHANGED : NULL);
    ui_text_c(cv, ax, APPLY_W, APPLY_Y + 2.5f, T(apply_text), on ? UI_ON_ACCENT : pending ? UI_CHANGED : UI_TEXT3,
              on || pending ? UI_FONT_BOLD : UI_FONT_BODY);
    // the help line, or the Report a problem notice
    divider(cv, MARGIN, DESC_Y - 4, PAGE_W - 2 * MARGIN);
    if (__atomic_load_n(&g_notice, __ATOMIC_ACQUIRE)) {
        paint_notice(cv);
    } else if (sel < t->n && t->rows[sel].bind) {
        char d[360];
        int a = t->rows[sel].bind - 1;
        text_wrap(cv, MARGIN + 4, DESC_Y, PAGE_W - 2 * MARGIN - 8, DESC_LINES, T(bind_desc(a, d, sizeof d)),
                  ld(&g_capture) ? UI_ACCENT : cfg_from_env(input_bind_cfg(a, bind_col(a))) ? UI_WARN : UI_TEXT2);
    } else if (sel < t->n) {
        row_help(cv, tab, sel, &t->rows[sel]);
    } else {
        text_wrap(cv, MARGIN + 4, DESC_Y, PAGE_W - 2 * MARGIN - 8, DESC_LINES, L("ui.help.apply_row"), UI_TEXT2);
    }
    if (prompt) paint_prompt(cv);
    hint_bar(cv);   // over a prompt's dimming: it names the prompt's buttons
}

void menu_paint(uint8_t *dst, int w, int h, int bgra) {
    int W = panel_w(paint_screen), H = panel_h(paint_screen);
    Canvas cv = {dst, w, h, (float)w / (float)W, bgra, W};
    ui_clear(&cv);
    ui_round(&cv, 0, 0, W, H, UI_RADIUS, UI_CARD, UI_CARD_ALPHA);
    ui_round_line(&cv, 0, 0, W, H, UI_RADIUS, 0.35f, UI_WHITE, 0.10f);
    if (paint_screen == SCREEN_SETTINGS) paint_settings(&cv);
    else paint_quit(&cv);
    // the test hook's sign that the page is on screen: the recording without pixels (gfx_present.c stage_panel) comes
    // once every present, the painting itself only when the page changed
    if (!dst) __atomic_fetch_add(&g_paints, 1, __ATOMIC_RELEASE);
}
