// The launcher's window: the garden art (art.c), a sidebar with Play and the pages, and three pages: Home (what the
// launcher is doing: ready, the running task's progress and log, an error), Game files (the three file choices and
// Install) and Settings (the game's PC settings by tab, prefs.c, and a Launcher tab with NVIDIA DLSS, Safe display and
// Reset). The mouse, the keyboard and a gamepad all work it. Also a headless mode for scripts and tests:
//
//   CraftedRecomp.exe (CraftedRecomp on Linux)               the window
//   CraftedRecomp.exe --do TASK                         start that task in the window: install, update, check, play, dlss
//   CraftedRecomp.exe --headless --do TASK              no window; the exit code says how it went (log: logs/)
//   ... -- ARGS                                    with play: extra arguments for the game
//   --shot FILE.bmp [--shot-after MS]              save the window once to a BMP (for docs and checks)
//   --page home|files|settings [--tab N]           open that page (and Settings tab, 0 Display .. 5 Launcher) at start
//   --settings                                     the same as --page settings --tab 5 (the Launcher tab)
//   --preview-install [STEP]                       show made-up install progress from STEP (1-10); nothing runs
//   --after PID                                    wait up to 15 s for that process to end first (relaunch)
#include "launcher.h"
#include "locale.h"
#include "pad_tester.h"
#include "ui_layout.h"
#include "../../runtime/game_profile.h"
#include "../../runtime/settings_ini.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// tasks.c: the optional shader precompilation step, which the window can skip while it runs.
int tasks_precompile_active(void);
void tasks_skip_precompile(void);

#define W 1280
#define H 720

static SDL_Window *g_win;
static SDL_Renderer *g_ren;
static SDL_Texture *g_bg;
static SDL_Texture *g_logo;
static int g_logo_w, g_logo_h;
static SDL_Texture *g_ic_play, *g_ic_files, *g_ic_settings, *g_ic_updates, *g_ic_folder;
static int g_bg_file;   // the background is background.png from the launcher's folder
static const char *g_shot;
static Uint64 g_shot_at;

// ---- colours: dark frosted slate glass over the bright crafted world art, crisp white primary pills, warm amber-gold
// accent for focus and badges.
static const SDL_Color C_TEXT = {248, 250, 252, 255}, C_DIM = {203, 213, 225, 255}, C_FAINT = {148, 163, 184, 255},
                       C_LEAF = {110, 231, 130, 255}, C_LEAF_DARK = {14, 34, 20, 255}, C_GOLD = {255, 194, 62, 255},
                       C_GOLD_TOP = {255, 255, 255, 255}, C_GOLD_BOT = {236, 240, 246, 255},
                       C_GOLD_INK = {16, 20, 28, 255}, C_RED = {248, 92, 82, 255}, C_BLUE = {86, 164, 250, 255},
                       C_AMBER = {255, 196, 92, 255}, C_LINE = {255, 255, 255, 28};

static SDL_Color alpha(SDL_Color c, int a) { return (SDL_Color){c.r, c.g, c.b, (Uint8)a}; }

// ---- input: the mouse, and the keyboard and gamepad as moves between focusable controls

static float g_mx = -1, g_my = -1;
static int g_click, g_rclick, g_moved, g_mouse_held;
static float g_wheel_y;
static float g_scroll[6];
static int g_sb_drag;
static float g_sb_drag_dy;
enum { NAV_UP, NAV_DOWN, NAV_LEFT, NAV_RIGHT, NAV_OK, NAV_BACK, NAV_TAB_PREV, NAV_TAB_NEXT };
static int g_nav[16], g_nav_n;
static int g_kb;             // the last input was the keyboard or a gamepad: draw the focus ring
static int g_focus;          // the focused control, by its order this frame
static int g_fcount, g_fcount_last;
static int g_activate, g_step;   // this frame: OK on the focused control; Left / Right on it
static int g_digit = -2;         // a digit typed this frame (-1 Backspace), for the frame limit
static int g_pointer = 0;         // 1 when the mouse hovers a clickable control this frame
static SDL_Cursor *g_cur_default = NULL, *g_cur_pointer = NULL;
static int g_cur_is_pointer = 0;

static int hit(SDL_FRect r) { return g_mx >= r.x && g_mx < r.x + r.w && g_my >= r.y && g_my < r.y + r.h; }

// A focusable control's number this frame; the mouse moving over it focuses it.
static int focus_id(SDL_FRect r) {
    int id = g_fcount++;
    if (g_moved && hit(r)) g_focus = id, g_kb = 0;
    return id;
}

// ---- modal dialogs, drawn in the window

enum { MODAL_NONE, MODAL_DLSS, MODAL_RESET, MODAL_LEAVE, MODAL_QUIT, MODAL_RESULT };
static struct {
    int what;
    char title[96], text[700];
    const char *btn[3];
    int n, primary, cancel, focus;
} g_modal;
static int g_quit;

static void modal(int what, const char *title, const char *text, const char *b0, const char *b1, const char *b2,
                  int primary, int cancel) {
    g_modal.what = what;
    str_copy(g_modal.title, sizeof g_modal.title, title);
    str_copy(g_modal.text, sizeof g_modal.text, text);
    g_modal.btn[0] = b0, g_modal.btn[1] = b1, g_modal.btn[2] = b2;
    g_modal.n = b2 ? 3 : b1 ? 2 : 1;
    g_modal.primary = primary, g_modal.cancel = cancel, g_modal.focus = primary;
}

// ---- toast: a short line that says what just happened

static char g_toast[160];
static Uint64 g_toast_until;
static int g_toast_bad;
static void toast(int bad, const char *msg) {
    str_copy(g_toast, sizeof g_toast, msg);
    g_toast_until = SDL_GetTicks() + 3500;
    g_toast_bad = bad;
}

// ---- widgets

enum { BTN_PRIMARY, BTN_GLASS, BTN_GHOST, BTN_DANGER };

static void card(SDL_FRect r, float radius) {
    draw_shadow(r, radius, 28, 12, (SDL_Color){0, 0, 0, 125});
    draw_rrect_grad(r, radius, (SDL_Color){16, 22, 32, 212}, (SDL_Color){10, 14, 22, 228});
    draw_rrect_line(r, radius, 1, (SDL_Color){255, 255, 255, 32});
}

static void pill(SDL_FRect r, float radius) {
    draw_shadow(r, radius, 16, 6, (SDL_Color){0, 0, 0, 100});
    draw_rrect_grad(r, radius, (SDL_Color){12, 16, 24, 196}, (SDL_Color){8, 12, 18, 212});
    draw_rrect_line(r, radius, 1, (SDL_Color){255, 255, 255, 28});
}

static void focus_ring(SDL_FRect r, float radius) {
    draw_rrect_line((SDL_FRect){r.x - 4, r.y - 4, r.w + 8, r.h + 8}, radius + 4, 2.5f, C_GOLD);
}

// A button; returns 1 when pressed (a click, or OK while focused).
static int button(SDL_FRect r, const char *label, int icon, int style, int enabled) {
    int id = focus_id(r);
    int focused = id == g_focus, hover = enabled && hit(r);
    float rad = r.h / 2 < 24 ? r.h / 2 : 24;
    if (style == BTN_PRIMARY) {
        if (enabled) {
            draw_shadow(r, rad, 14, 5, (SDL_Color){0, 0, 0, hover ? 130 : 95});
            SDL_Color top = hover ? (SDL_Color){255, 255, 255, 255} : C_GOLD_TOP;
            SDL_Color bot = hover ? (SDL_Color){244, 247, 252, 255} : C_GOLD_BOT;
            draw_rrect_grad(r, rad, top, bot);
            draw_rrect_line(r, rad, 1, (SDL_Color){255, 255, 255, 200});
        } else draw_rrect(r, rad, (SDL_Color){255, 255, 255, 26});
    } else if (style == BTN_GLASS || style == BTN_DANGER) {
        SDL_Color fill = style == BTN_DANGER ? (SDL_Color){238, 84, 70, (Uint8)(hover ? 85 : 46)}
                                             : (SDL_Color){14, 20, 30, (Uint8)(hover ? 185 : 138)};
        if (!enabled) fill = (SDL_Color){255, 255, 255, 14};
        draw_rrect(r, rad, fill);
        draw_rrect_line(r, rad, 1, (SDL_Color){255, 255, 255, (Uint8)(enabled ? (hover ? 68 : 40) : 16)});
    } else if (hover) draw_rrect(r, rad, (SDL_Color){255, 255, 255, 26});
    if (focused && g_kb && enabled) focus_ring(r, rad);
    SDL_Color ink = !enabled ? alpha(C_FAINT, 200) : style == BTN_PRIMARY ? C_GOLD_INK
                    : style == BTN_DANGER ? (SDL_Color){255, 200, 190, 255} : C_TEXT;
    float size = r.h >= 50 ? 20 : 17, tw = text_width(size, label), iw = icon >= 0 ? size + 8 : 0;
    float x = r.x + (r.w - tw - iw) / 2;
    if (icon >= 0) draw_icon(icon, x + size / 2, r.y + r.h / 2, size, ink);
    text_draw(x + iw, text_base(r.y + r.h / 2, size), size, ink, label);
    int pressed = enabled && ((g_click && hover) || (focused && g_activate));
    if (hover) g_pointer = 1;
    if (pressed && focused) g_activate = 0;
    return pressed;
}

// Compact secondary pill button sized to fit localized labels cleanly at 13 px without crowding progress bars.
static float compact_button_width(const char *label) {
    float w = text_width(13, label) + 28.0f;
    return w < 96.0f ? 96.0f : w > 280.0f ? 280.0f : w;
}

static int compact_button(SDL_FRect r, const char *label, int enabled) {
    int id = focus_id(r);
    int focused = id == g_focus, hover = enabled && hit(r);
    float rad = r.h * 0.5f;
    draw_shadow(r, rad, 14, 5, (SDL_Color){0, 0, 0, 88});
    SDL_Color fill = hover ? (SDL_Color){28, 36, 48, 224} : (SDL_Color){12, 16, 24, 196};
    if (!enabled) fill = (SDL_Color){255, 255, 255, 14};
    draw_rrect(r, rad, fill);
    draw_rrect_line(r, rad, 1, (SDL_Color){255, 255, 255, (Uint8)(enabled ? (hover ? 72 : 28) : 16)});
    if (focused && g_kb && enabled) focus_ring(r, rad);
    SDL_Color ink = !enabled ? alpha(C_FAINT, 200) : hover ? C_TEXT : (SDL_Color){226, 232, 240, 238};
    char fit[128];
    const char *shown = text_fit(13, label, r.w - 20.0f, 0, fit, sizeof fit);
    float tw = text_width(13, shown);
    text_draw(r.x + (r.w - tw) * 0.5f, text_base(r.y + r.h * 0.5f, 13), 13, ink, shown);
    int pressed = enabled && ((g_click && hover) || (focused && g_activate));
    if (hover) g_pointer = 1;
    if (pressed && focused) g_activate = 0;
    return pressed;
}

// ---- file choices

typedef enum { PICK_BASE, PICK_UPDATE, PICK_KEYS } Pick;

static void SDLCALL picked(void *ud, const char *const *files, int filter) {
    (void)filter;
    if (!files || !files[0]) return;
    Pick what = (Pick)(intptr_t)ud;
    SDL_LockMutex(g_status.mu);
    if (what == PICK_BASE) str_copy(g_settings.base, PATH_CAP, files[0]);
    else if (what == PICK_KEYS) str_copy(g_settings.keys, PATH_CAP, files[0]);
    else {
        g_settings.update_count = 0;
        for (int i = 0; files[i] && i < MAX_UPDATES; i++) str_copy(g_settings.updates[g_settings.update_count++], PATH_CAP, files[i]);
    }
    if (settings_save(&g_settings, g_settings_path)) launcher_log("cannot write %s", g_settings_path);
    SDL_UnlockMutex(g_status.mu);
}

static void choose(Pick what) {
    SDL_DialogFileFilter game[] = {{ui_text(UI_FILTER_GAME), "nup;nsp;xci"}, {ui_text(UI_FILTER_ALL_FILES), "*"}};
    SDL_DialogFileFilter upd[] = {{ui_text(UI_FILTER_UPDATE), "nsp"}, {ui_text(UI_FILTER_ALL_FILES), "*"}};
    SDL_DialogFileFilter keys[] = {{ui_text(UI_FILTER_KEYS), "keys;txt"}, {ui_text(UI_FILTER_ALL_FILES), "*"}};
    const SDL_DialogFileFilter *f = what == PICK_BASE ? game : what == PICK_UPDATE ? upd : keys;
    SDL_ShowOpenFileDialog(picked, (void *)(intptr_t)what, g_win, f, 2, NULL, what == PICK_UPDATE);
}

// ---- launcher settings: NVIDIA DLSS, Safe display, Reset

static int g_ngx;   // the driver has NVIDIA's NGX core: DLSS can run on this PC

static void set_dlss(const char *v) {
    SDL_LockMutex(g_status.mu);
    str_copy(g_settings.dlss, sizeof g_settings.dlss, v);
    if (settings_save(&g_settings, g_settings_path)) launcher_log("cannot write %s", g_settings_path);
    SDL_UnlockMutex(g_status.mu);
    launcher_log("DLSS: %s", v);
}

// The Download button asks first: what will be fetched, from where and under whose license; it downloads only on a
// yes (tasks.c do_dlss). The yes is kept in launcher.toml, so an install or update that finds the DLL gone fetches it
// again (tasks.c ensure_dlss).
static void ask_dlss(void) {
    char text[700];
    snprintf(text, sizeof text, ui_text(UI_DLSS_MODAL_TEXT), DLSS_VERSION);
    modal(MODAL_DLSS, ui_text(UI_DLSS_MODAL_TITLE), text, ui_text(UI_DOWNLOAD), ui_text(UI_READ_LICENSE),
          ui_text(UI_CANCEL), 0, 2);
}

// Safe display: a 1280x720 window at 60 FPS with the plainest graphics, for when the game shows nothing. Turning it
// on keeps the values it replaces in profile/safe-display.ini; turning it off puts back each of those whose setting
// still has its safe value, so a setting changed in the meantime keeps its new value. It is on while that file is
// there. Other profile lines, bindings and comments stay (runtime/settings_ini.h ini_edit).
static const CfgEdit SAFE[] = {
    {"CRAFTED_WINDOW_MODE", "windowed"}, {"CRAFTED_WINDOW_SIZE", "1280x720"}, {"CRAFTED_FPS_LIMIT", "60"},
    {"CRAFTED_VK_PRESENT", "fifo"},      {"CRAFTED_ASPECT", "fit"},
    {"CRAFTED_SCENE_SCALE", "100"},      {"CRAFTED_UPSCALER", "game"},        {"CRAFTED_DYNAMIC_RES", "0"},
    {"CRAFTED_BRIGHTNESS", "100"},       {"CRAFTED_SATURATION", "100"},
};
#define SAFE_N (int)(sizeof SAFE / sizeof *SAFE)

static void safe_backup_path(char *out, size_t cap) { path_join(out, cap, g_dir, "profile/safe-display.ini"); }

static int safe_display_on(void) {
    char path[PATH_CAP];
    safe_backup_path(path, sizeof path);
    return file_exists(path);
}

// Writes edits into profile/settings.ini; 1 when it did.
static int edit_settings(const CfgEdit *edits, int n) {
    char folder[PATH_CAP], path[PATH_CAP];
    path_join(folder, sizeof folder, g_dir, "profile");
    path_join(path, sizeof path, folder, "settings.ini");
    if (mkdirs(folder)) return 0;
    size_t len = 0;
    char *old = read_file(path, &len);
    if ((!old && file_exists(path)) || (old && memchr(old, 0, len))) {
        free(old);
        return 0;
    }
    char *out = ini_edit(old, len, edits, n, &len);
    int ok = out && !write_file_atomic(path, out, len);
    free(out);
    free(old);
    return ok;
}

// 1 when Safe display is now as asked.
static int set_safe_display(int on) {
    char backup[PATH_CAP];
    safe_backup_path(backup, sizeof backup);
    prefs_load();
    if (on) {
        // The backup holds one `CRAFTED_NAME = value` line per safe setting; an empty value means it was not set.
        char text[2048];
        size_t len = (size_t)snprintf(text, sizeof text, "# Settings Safe display replaced; the launcher puts them back when it is turned off.\n");
        for (int i = 0; i < SAFE_N; i++) {
            const char *v = prefs_file_value(SAFE[i].name);
            len += (size_t)snprintf(text + len, sizeof text - len, "%s = %s\n", SAFE[i].name, v ? v : "");
        }
        if (write_file_atomic(backup, text, len)) return 0;
        if (!edit_settings(SAFE, SAFE_N)) {
            SDL_RemovePath(backup);
            return 0;
        }
        return 1;
    }
    size_t len = 0;
    char *text = read_file(backup, &len);
    static char vals[SAFE_N][64];
    CfgEdit edits[SAFE_N];
    int n = 0;
    for (char *line = text, *next; line && *line; line = next) {
        next = line + strcspn(line, "\n");
        if (*next) *next++ = 0;
        char *eq = strstr(line, " = ");
        if (line[0] == '#' || !eq) continue;
        *eq = 0;
        for (int i = 0; i < SAFE_N; i++) {
            if (strcmp(line, SAFE[i].name)) continue;
            const char *now = prefs_file_value(SAFE[i].name);
            if (!now || strcmp(now, SAFE[i].value)) break;   // changed since: the new value stays
            str_copy(vals[n], sizeof vals[n], eq + 3);
            vals[n][strcspn(vals[n], "\r")] = 0;
            edits[n] = (CfgEdit){SAFE[i].name, vals[n]};
            n++;
            break;
        }
    }
    free(text);
    if (n && !edit_settings(edits, n)) return 0;
    SDL_RemovePath(backup);
    return 1;
}

// A switch, as on a phone: returns 1 when flipped (a click, OK, or left / right towards the other side).
static int toggle(SDL_FRect r, int on, int enabled) {
    int id = focus_id(r);
    int focused = id == g_focus, hover = enabled && hit(r);
    static float knob_at[64];   // eases the knob to its side; indexed by focus id
    float *k = &knob_at[id & 63], want = on ? 1.f : 0.f;
    *k += (want - *k) * 0.3f;
    if (SDL_fabsf(want - *k) < 0.01f) *k = want;
    SDL_Color off_c = {255, 255, 255, (Uint8)(hover ? 46 : 30)};
    SDL_Color on_top = {176, 236, 104, 255}, on_bot = {112, 196, 60, 255};
    if (!enabled) off_c.a = 14, on_top.a = on_bot.a = 90;
    if (*k > 0.5f) draw_rrect_grad(r, r.h / 2, on_top, on_bot);
    else draw_rrect(r, r.h / 2, off_c);
    draw_rrect_line(r, r.h / 2, 1, (SDL_Color){255, 255, 255, (Uint8)(enabled ? 40 : 16)});
    float rad = r.h / 2 - 4, cx = r.x + 4 + rad + *k * (r.w - 8 - 2 * rad), cy = r.y + r.h / 2;
    draw_shadow((SDL_FRect){cx - rad, cy - rad, rad * 2, rad * 2}, rad, 6, 2, (SDL_Color){0, 20, 0, 90});
    draw_circle(cx, cy, rad, enabled ? (SDL_Color){255, 255, 255, 255} : (SDL_Color){200, 210, 200, 160});
    if (*k > 0.5f) draw_icon(ICON_CHECK, cx, cy, rad * 0.95f, C_LEAF_DARK);
    if (focused && g_kb && enabled) focus_ring(r, r.h / 2);
    int flip = enabled && ((g_click && hover) || (focused && g_activate) ||
                           (focused && ((g_step > 0 && !on) || (g_step < 0 && on))));
    if (hover) g_pointer = 1;
    if (focused && flip) g_activate = 0, g_step = 0;
    return flip;
}

// Reset game settings (after the dialog's yes): removes every setting from profile/settings.ini (the PC Settings
// page's, the launcher's and bindings) and keeps comments and other lines (runtime/settings_ini.h ini_reset). 1 when
// it reset, -1 when the file could not be read or written; *count is the number removed.
static int reset_game_settings(int *count) {
    char path[PATH_CAP];
    *count = 0;
    path_join(path, sizeof path, g_dir, "profile/settings.ini");
    if (!file_exists(path)) return 1;
    size_t len = 0;
    char *old = read_file(path, &len);
    if (!old || memchr(old, 0, len)) {
        free(old);
        return -1;
    }
    char *out = ini_reset(old, len, count, &len);
    int ok = out && (!*count || !write_file_atomic(path, out, len));
    free(out);
    free(old);
    return ok ? 1 : -1;
}

// ---- pages

enum { PAGE_HOME, PAGE_FILES, PAGE_SETTINGS };
static int g_page = PAGE_HOME, g_leave_to = -1;
static int g_tab;   // the Settings tab: 0 .. prefs_tabs() - 1, then the Launcher tab
#define TAB_LAUNCHER prefs_tabs()
#define SIDEBAR_FOCUS 6   // Play and the five sidebar items come first in the focus order

static void go(int page) {
    if (page == g_page) return;
    if (g_page == PAGE_SETTINGS && prefs_pending_count()) {
        g_leave_to = page;
        char msg[240];
        int pending = prefs_pending_count();
        snprintf(msg, sizeof msg, ui_text(UI_LEAVE_MODAL_TEXT), pending, ui_count_suffix(UI_LEAVE_MODAL_TEXT, pending));
        modal(MODAL_LEAVE, ui_text(UI_LEAVE_MODAL_TITLE), msg, ui_text(UI_APPLY), ui_text(UI_DISCARD),
              ui_text(UI_KEEP_EDITING), 0, 2);
        return;
    }
    if (page == PAGE_SETTINGS) prefs_load();
    prefs_typing_done();
    g_page = page;
    g_focus = page != PAGE_HOME ? SIDEBAR_FOCUS : g_focus < SIDEBAR_FOCUS ? g_focus : 0;
}

static PadEscapeHold g_pad_escape;
static SDL_FRect g_rumble_rect;

static void set_tab(int t) {
    int n = prefs_tabs() + 1;
    g_tab = (t + n) % n;
    g_sb_drag = 0;
    pad_escape_hold_reset(&g_pad_escape);
    prefs_typing_done();
    g_focus = (g_tab == 3 && g_kb) ? (SIDEBAR_FOCUS + prefs_rows(3)) : SIDEBAR_FOCUS;
}

// ---- the sidebar

// A compact icon button inside the floating left pill sidebar.
static int rail_icon(float cx, float cy, int icon, int selected, int enabled, int dot) {
    SDL_FRect r = {cx - 21, cy - 21, 42, 42};
    int id = focus_id(r), focused = id == g_focus, hover = enabled && hit(r);
    if (selected) {
        draw_circle(cx, cy, 20, (SDL_Color){255, 255, 255, 240});
    } else if (hover) {
        draw_circle(cx, cy, 20, (SDL_Color){255, 255, 255, 34});
    }
    if (focused && g_kb && enabled) focus_ring(r, 21);
    SDL_Color ink = !enabled ? alpha(C_FAINT, 130) : selected ? C_GOLD_INK : (SDL_Color){236, 242, 248, 255};
    draw_icon(icon, cx, cy, 20, ink);
    if (dot) draw_circle(cx + 12, cy - 12, 4.5f, C_GOLD);
    int chosen = enabled && ((g_click && hover) || (focused && g_activate));
    if (hover) g_pointer = 1;
    if (chosen && focused) g_activate = 0;
    return chosen;
}

static int files_chosen(const Settings *se) {
    return se->base[0] && (!input_needs_keys(se->base) || se->keys[0]);
}

static void sidebar(const Status *st, const Settings *se) {
    int busy = st->running != TASK_NONE, installed = tasks_installed();
    // Top-left brand chip
    SDL_FRect brand = {22, 20, 128, 42};
    pill(brand, 21);
    draw_circle(43, 41, 13, (SDL_Color){255, 255, 255, 240});
    draw_icon(ICON_SPROUT, 43, 41, 16, C_GOLD_INK);
    char ver[48];
    snprintf(ver, sizeof ver, "v%s", g_version);
    text_draw(64, text_base(41, 15), 15, C_TEXT, ver);

    // Floating vertical pill rail (left)
    SDL_FRect rail = {22, 186, 56, 294};
    pill(rail, 28);
    float cx = 50, ry = 221;
    if (rail_icon(cx, ry, ICON_SPROUT, g_page == PAGE_HOME, 1, 0)) go(PAGE_HOME);
    ry += 56;
    if (rail_icon(cx, ry, ICON_CART, g_page == PAGE_FILES, 1, !files_chosen(se) && !installed)) go(PAGE_FILES);
    ry += 56;
    if (rail_icon(cx, ry, ICON_GEAR, g_page == PAGE_SETTINGS, 1, 0)) go(PAGE_SETTINGS);
    ry += 56;
    if (rail_icon(cx, ry, st->update_available ? ICON_DOWNLOAD : ICON_REFRESH, 0, !busy && !is_recomp_launcher(),
                  st->update_available && !is_recomp_launcher()))
        task_start(st->update_available ? TASK_UPDATE : TASK_CHECK);
    ry += 56;
    if (rail_icon(cx, ry, ICON_FOLDER, 0, 1, 0)) plat_open_folder(g_dir);

    // Subtle flat GitHub star link beside the top-right status pill (high contrast on bright sky, no glass box)
    const char *star_lbl = ui_text(UI_STAR_GITHUB);
    float stw = text_width(13, star_lbl);
    float sw = stw + 26;
    SDL_FRect star_pill = {994 - sw - 18, 20, sw, 42};
    int sh = hit(star_pill);
    if (sh) g_pointer = 1;
    SDL_Color star_ink = sh ? (SDL_Color){12, 14, 22, 255} : (SDL_Color){30, 34, 44, 235};
    SDL_Color star_icon = sh ? (SDL_Color){210, 118, 0, 255} : (SDL_Color){176, 104, 0, 235};
    draw_icon(ICON_STAR, star_pill.x + 8, star_pill.y + 22, 15, (SDL_Color){255, 255, 255, 115});
    draw_icon(ICON_STAR, star_pill.x + 8, star_pill.y + 21, 15, star_icon);
    float sbase = text_base(star_pill.y + 21, 13);
    text_draw(star_pill.x + 22, sbase + 1, 13, (SDL_Color){255, 255, 255, 120}, star_lbl);
    text_draw(star_pill.x + 22, sbase, 13, star_ink, star_lbl);
    if (sh) draw_rect((SDL_FRect){star_pill.x + 22, sbase + 3, stw, 1.5f}, star_ink);
    if (g_click && sh) SDL_OpenURL("https://github.com/" CRAFTED_REPO);

    // Top-right floating status & profile pill (matching the reference)
    const char *st_label = st->running == TASK_PLAY ? ui_text(UI_STATUS_PLAYING)
                         : busy ? ui_text(UI_STATUS_WORKING)
                         : st->update_available ? ui_text(UI_STATUS_UPDATE_READY)
                         : installed ? ui_text(UI_STATUS_READY)
                         : ui_text(UI_STATUS_SETUP);
    SDL_Color st_dot = st->running == TASK_PLAY ? C_LEAF : busy ? C_GOLD : st->update_available ? C_GOLD
                     : installed ? C_LEAF : C_AMBER;
    SDL_FRect top_pill = {994, 20, 260, 42};
    pill(top_pill, 21);
    draw_circle(1022, 41, 13, (SDL_Color){255, 255, 255, 26});
    draw_circle(1022, 41, 5.5f, st_dot);
    text_draw(1044, text_base(34, 14), 14, C_TEXT, ui_text(UI_APP_NAME));
    text_draw(1044, text_base(50, 12), 12, C_DIM, st_label);
    // Tiny quick-settings icon inside top-right pill
    SDL_FRect qs = {1208, 25, 32, 32};
    int qh = hit(qs);
    if (qh) {
        g_pointer = 1;
        draw_circle(1224, 41, 15, (SDL_Color){255, 255, 255, 32});
    }
    draw_icon(ICON_GEAR, 1224, 41, 16, C_DIM);
    if (g_click && qh) go(PAGE_SETTINGS);
}

// ---- the task's state: ready, progress and log, an error, a notice

static void dismiss_error(void) {
    SDL_LockMutex(g_status.mu);
    g_status.failed = 0;
    g_status.error[0] = 0;
    SDL_UnlockMutex(g_status.mu);
}

// Draws the running task's progress (and the end of its log) or its error in r; returns the height used.
static float status_block(SDL_FRect r, const Status *st, int measure_only, int show_log) {
    int busy = st->running != TASK_NONE;
    float y = r.y;
    if (st->failed) {
        int n = text_wrap(0, 0, r.w - 70, 15, 21, C_TEXT, st->error, 7, 0);
        float h = 64 + 21.0f * (float)n + 52;
        if (measure_only) return h;
        SDL_FRect b = {r.x, y, r.w, h};
        draw_rrect(b, 18, (SDL_Color){120, 30, 24, 150});
        draw_rrect_line(b, 18, 1, (SDL_Color){255, 140, 120, 70});
        draw_circle(b.x + 30, b.y + 30, 16, C_RED);
        draw_icon(ICON_ALERT, b.x + 30, b.y + 30, 22, (SDL_Color){255, 240, 236, 255});
        text_draw(b.x + 56, text_base(b.y + 30, 20), 20, C_TEXT, ui_text(UI_SOMETHING_WRONG));
        text_wrap(b.x + 56, b.y + 66, r.w - 70, 15, 21, (SDL_Color){255, 226, 218, 255}, st->error, 7, 1);
        float by = b.y + h - 46;
        if (button((SDL_FRect){b.x + 56, by, 170, 36}, ui_text(UI_OPEN_LOGS), ICON_FOLDER, BTN_GLASS, 1)) {
            char logs[PATH_CAP];
            path_join(logs, sizeof logs, g_dir, "logs");
            plat_open_folder(logs);
        }
        if (button((SDL_FRect){b.x + 236, by, 120, 36}, ui_text(UI_DISMISS), -1, BTN_GHOST, 1)) dismiss_error();
        return h;
    }
    if (!busy) return 0;
    int lines = show_log ? 5 : 0;
    float h = 92 + (lines ? 14.0f + 19.0f * (float)lines : 0);
    if (measure_only) return h;
    char head[220];
    if (st->step_n > 1) snprintf(head, sizeof head, ui_text(UI_STEP_OF), st->step_i, st->step_n);
    else snprintf(head, sizeof head, "%s", ui_text(st->running == TASK_PLAY ? UI_GAME_RUNNING : UI_WORKING));
    text_draw(r.x, text_base(y + 12, 14), 14, C_LEAF, head);
    const char *skip_lbl = ui_text(UI_PRECOMPILE_SKIP);
    int can_skip = tasks_precompile_active();
    float skip_w = can_skip ? compact_button_width(skip_lbl) : 0.0f;
    char fit[256];
    text_draw(r.x, text_base(y + 38, 22), 22, C_TEXT,
              text_fit(22, st->step, r.w - 84 - (can_skip ? skip_w + 16.0f : 0.0f), 0, fit, sizeof fit));
    if (can_skip) {
        SDL_FRect sk = {r.x + r.w - skip_w, y - 4, skip_w, 30};
        if (compact_button(sk, skip_lbl, 1)) tasks_skip_precompile();
    }
    if (st->frac >= 0) {
        char pc[16];
        snprintf(pc, sizeof pc, "%d%%", (int)(st->frac * 100 + 0.5f));
        text_right(r.x + r.w, y + 38, 20, C_GOLD, pc);
    }
    SDL_FRect bar = {r.x, y + 62, r.w, 12};
    draw_rrect(bar, 6, (SDL_Color){0, 0, 0, 90});
    if (st->frac < 0) {   // unknown: a sliding segment
        float t = (float)(SDL_GetTicks() % 1600) / 1600.0f, sw = 160;
        draw_rrect_grad((SDL_FRect){bar.x + t * (bar.w - sw), bar.y, sw, bar.h}, 6, (SDL_Color){190, 240, 120, 255},
                        (SDL_Color){96, 186, 60, 255});
    } else if (st->frac > 0)
        draw_rrect_grad((SDL_FRect){bar.x, bar.y, fmaxf(bar.w * st->frac, 12), bar.h}, 6, (SDL_Color){190, 240, 120, 255},
                        (SDL_Color){96, 186, 60, 255});
    if (lines) {
        SDL_FRect lg = {r.x, y + 88, r.w, 14 + 19.0f * (float)lines};
        draw_rrect(lg, 12, (SDL_Color){0, 0, 0, 70});
        float ly = lg.y + 22;
        for (int i = st->line_count - lines; i < st->line_count; i++, ly += 19) {
            if (i < 0) continue;
            text_draw(lg.x + 14, ly, 13, C_FAINT,
                      text_fit(13, st->lines[(st->line_head + i) % LOG_LINES], lg.w - 28, 0, fit, sizeof fit));
        }
    }
    return h;
}

static int quick_card(SDL_FRect r, const char *badge, const char *title, int icon, SDL_Texture *art_tex, SDL_Color tint, int enabled) {
    int id = focus_id(r), focused = id == g_focus, hover = enabled && hit(r);
    draw_shadow(r, 14, 14, 4, (SDL_Color){0, 0, 0, 75});
    draw_rrect_grad(r, 14,
                    hover ? (SDL_Color){30, 38, 52, 212} : (SDL_Color){16, 22, 34, 188},
                    hover ? (SDL_Color){20, 26, 38, 224} : (SDL_Color){10, 14, 24, 206});
    draw_rrect_line(r, 14, 1, (SDL_Color){255, 255, 255, (Uint8)(hover ? 64 : 28)});
    if (focused && g_kb && enabled) focus_ring(r, 14);
    // Left crafted icon tile
    SDL_FRect tile = {r.x + 8, r.y + 8, 48, 48};
    if (art_tex) {
        SDL_RenderTexture(g_ren, art_tex, NULL, &tile);
    } else {
        draw_rrect(tile, 10, alpha(tint, 56));
        draw_rrect_line(tile, 10, 1, alpha(tint, 110));
        draw_icon(icon, tile.x + 24, tile.y + 24, 21, tint);
    }
    // Small pill tag + title, fitted strictly inside the card width for all locales.
    float max_tw = r.w - 76.0f;
    char bfit[64], tfit[128];
    const char *shown_badge = text_fit(11, badge, max_tw - 14.0f, 0, bfit, sizeof bfit);
    float tw = text_width(11, shown_badge) + 14.0f;
    draw_rrect((SDL_FRect){r.x + 66, r.y + 12, tw, 18}, 9, (SDL_Color){255, 255, 255, 24});
    text_center(r.x + 66 + tw / 2, r.y + 21, 11, C_DIM, shown_badge);
    float tsize = text_width(16, title) <= max_tw ? 16.0f : 15.0f;
    const char *shown_title = text_fit(tsize, title, max_tw, 0, tfit, sizeof tfit);
    text_draw(r.x + 66, text_base(r.y + 44, tsize), tsize, C_TEXT, shown_title);
    int chosen = enabled && ((g_click && hover) || (focused && g_activate));
    if (hover) g_pointer = 1;
    if (chosen && focused) g_activate = 0;
    return chosen;
}

static void page_home(const Status *st, const Settings *se) {
    int busy = st->running != TASK_NONE, installed = tasks_installed();
    int update_pending = installed && st->update_available;

    // ---- Hero column (left) matching the reference layout
    const float hx = 114;
    const char *hero_badge = st->running == TASK_PLAY ? ui_text(UI_NOW_PLAYING)
                           : busy ? ui_text(UI_WORKING)
                           : st->update_available ? ui_text(UI_UPDATE_AVAILABLE)
                           : installed ? ui_text(UI_READY_TO_PLAY)
                           : ui_text(UI_SETUP_REQUIRED);
    float bw = text_width(13, hero_badge) + 26;
    SDL_FRect bp = {hx, 118, bw, 28};
    draw_rrect(bp, 14, (SDL_Color){10, 14, 22, 160});
    draw_rrect_line(bp, 14, 1, (SDL_Color){255, 255, 255, 110});
    text_center(bp.x + bw / 2, bp.y + 14, 13, C_TEXT, hero_badge);

    // Logo (logo.png) or crisp fallback title
    float after_logo_y = 330;
    if (g_logo && g_logo_w > 0 && g_logo_h > 0) {
        float lw = 420.0f;
        float lh = lw * (float)g_logo_h / (float)g_logo_w;
        if (lh > 224.0f) {
            lh = 224.0f;
            lw = lh * (float)g_logo_w / (float)g_logo_h;
        }
        SDL_FRect lr = {hx - 6, 154, lw, lh};
        SDL_RenderTexture(g_ren, g_logo, NULL, &lr);
        after_logo_y = lr.y + lr.h + 14;
    } else {
        text_draw(hx, text_base(220, 62), 62, C_TEXT, ui_text(UI_HERO_CRAFTED));
        text_draw(hx, text_base(278, 54), 54, C_GOLD, ui_text(UI_HERO_RECOMP));
        after_logo_y = 326;
    }

    // Crisp description with subtle dark shadow for readability
    const char *desc = ui_text(installed ? UI_DESC_INSTALLED : UI_DESC_NOT_INSTALLED);
    text_wrap(hx + 1, after_logo_y + 1, 410, 16, 23, (SDL_Color){0, 0, 0, 180}, desc, 3, 1);
    text_wrap(hx, after_logo_y, 410, 16, 23, (SDL_Color){248, 250, 252, 245}, desc, 3, 1);

    // Primary white pill PLAY button + secondary ghost action
    float by = after_logo_y + 88;
    SDL_FRect pr = {hx, by, 174, 52};
    const char *play_label = st->running == TASK_PLAY ? ui_text(UI_BTN_PLAYING)
                           : busy ? ui_text(UI_BTN_WORKING)
                           : installed ? ui_text(update_pending ? UI_BTN_UPDATE_FIRST : UI_BTN_PLAY)
                           : files_chosen(se) ? ui_text(UI_BTN_INSTALL) : ui_text(UI_BTN_SET_UP);
    int play_icon = installed && update_pending ? ICON_DOWNLOAD
                    : installed || busy ? ICON_PLAY : files_chosen(se) ? ICON_DOWNLOAD : ICON_SPROUT;
    if (button(pr, play_label, play_icon, BTN_PRIMARY, !busy && !update_pending)) {
        if (installed) task_start(TASK_PLAY);
        else if (files_chosen(se)) task_start(TASK_INSTALL);
        else go(PAGE_FILES);
    }
    if (st->running == TASK_PLAY) {
        float t = 0.5f + 0.5f * sinf((float)SDL_GetTicks() / 400.0f);
        draw_rrect_line((SDL_FRect){pr.x - 4, pr.y - 4, pr.w + 8, pr.h + 8}, 30, 2, alpha(C_LEAF, (int)(90 + 130 * t)));
    }
    if (button((SDL_FRect){hx + 190, by, 180, 52}, ui_text(installed ? UI_BTN_SETTINGS : UI_BTN_GAME_FILES),
               installed ? ICON_GEAR : ICON_CART, BTN_GLASS, 1)) {
        go(installed ? PAGE_SETTINGS : PAGE_FILES);
    }
    if (update_pending)
        text_draw(hx + 2, text_base(by + 66, 13), 13, C_GOLD, ui_text(UI_UPDATE_HINT));

    // ---- Right stack of frosted glass quick cards (matching the reference)
    float rx = 972, rw = 282, ry = 132;
    if (quick_card((SDL_FRect){rx, ry, rw, 64}, ui_text(installed ? UI_INSTALLED : UI_BADGE_PENDING),
                   installed ? ui_text(update_pending ? UI_UPDATE_REQUIRED : UI_READY_TO_PLAY) : ui_text(UI_SETUP_GAME),
                   ICON_PLAY, g_ic_play, installed ? (update_pending ? C_GOLD : C_LEAF) : C_GOLD,
                   !busy && !update_pending)) {
        if (installed) task_start(TASK_PLAY);
        else go(PAGE_FILES);
    }
    ry += 72;
    if (quick_card((SDL_FRect){rx, ry, rw, 64}, ui_text(UI_UPDATE_1_0_1), ui_text(UI_GAME_FILES_TITLE), ICON_CART, g_ic_files, C_RED, 1))
        go(PAGE_FILES);
    ry += 72;
    if (quick_card((SDL_FRect){rx, ry, rw, 64}, ui_text(UI_PC_OPTIONS), ui_text(UI_GRAPHICS_AUDIO), ICON_GEAR, g_ic_settings, C_BLUE, 1))
        go(PAGE_SETTINGS);
    ry += 72;
    if (is_recomp_launcher()) {
        quick_card((SDL_FRect){rx, ry, rw, 64}, ui_text(UI_BADGE_RECOMPLAUNCHER),
                   ui_text(UI_UPDATES_BY_RECOMPLAUNCHER), ICON_CHECK, g_ic_updates, C_FAINT, 0);
    } else if (quick_card((SDL_FRect){rx, ry, rw, 64}, st->update_available ? st->latest : ui_text(UI_RELEASES),
                          ui_text(st->update_available ? UI_INSTALL_UPDATE : UI_CHECK_UPDATES),
                          st->update_available ? ICON_DOWNLOAD : ICON_REFRESH, g_ic_updates, C_GOLD, !busy))
        task_start(st->update_available ? TASK_UPDATE : TASK_CHECK);
    ry += 72;
    if (quick_card((SDL_FRect){rx, ry, rw, 64}, ui_text(UI_LOCAL_FOLDER), ui_text(UI_SAVES_LOGS), ICON_FOLDER, g_ic_folder, C_LEAF, 1))
        plat_open_folder(g_dir);
    ry += 74;
    if (button((SDL_FRect){rx + 28, ry, 226, 40}, ui_text(UI_OPEN_SETTINGS), -1, BTN_GLASS, 1))
        go(PAGE_SETTINGS);

    // ---- Minimalist status indicator when working/failed (never covers hero when Playing)
    if (st->failed) {
        const float x = 114, w = 824, pad = 20;
        SDL_FRect inner = {x + pad, 0, w - 2 * pad, 0};
        float body = status_block(inner, st, 1, 0);
        float h = body + 2 * pad;
        SDL_FRect c = {x, 696 - h, w, h};
        card(c, 22);
        inner.y = c.y + pad;
        status_block(inner, st, 0, 0);
    } else if (busy && st->running != TASK_PLAY) {
        int can_skip = tasks_precompile_active();
        const float x = 114, w = 440, h = 44;
        SDL_FRect c = {x, 650, w, h};
        pill(c, 22);
        char fit[128];
        float pct_w = st->frac >= 0 ? 48.0f : 0.0f;
        text_draw(c.x + 18, text_base(c.y + 17, 13), 13, C_TEXT,
                  text_fit(13, st->step, w - 36 - pct_w, 0, fit, sizeof fit));
        if (st->frac >= 0) {
            char pc[16];
            snprintf(pc, sizeof pc, "%d%%", (int)(st->frac * 100 + 0.5f));
            text_right(c.x + w - 18, c.y + 17, 12, C_GOLD, pc);
        }
        SDL_FRect bar = {c.x + 18, c.y + 31, w - 36, 3};
        draw_rrect(bar, 1.5f, (SDL_Color){255, 255, 255, 28});
        if (st->frac < 0) {
            float t = (float)(SDL_GetTicks() % 1400) / 1400.0f, sw = 84;
            draw_rrect((SDL_FRect){bar.x + t * (bar.w - sw), bar.y, sw, bar.h}, 1.5f, C_LEAF);
        } else if (st->frac > 0) {
            draw_rrect((SDL_FRect){bar.x, bar.y, fmaxf(bar.w * st->frac, 3), bar.h}, 1.5f, C_LEAF);
        }
        if (can_skip) {
            const char *skip_lbl = ui_text(UI_PRECOMPILE_SKIP);
            float skip_w = compact_button_width(skip_lbl);
            SDL_FRect sk = {c.x + c.w + 10, c.y + 4, skip_w, 36};
            if (compact_button(sk, skip_lbl, 1)) tasks_skip_precompile();
        }
    } else if (st->notice[0]) {
        const float x = 114, w = 520, h = 42;
        SDL_FRect c = {x, 652, w, h};
        pill(c, 21);
        draw_icon(ICON_CHECK, c.x + 22, c.y + 21, 16, C_LEAF);
        char fit[200];
        text_draw(c.x + 40, text_base(c.y + 21, 13), 13, C_LEAF, text_fit(13, st->notice, w - 60, 0, fit, sizeof fit));
    }
}

static void page_files(const Status *st, const Settings *se) {
    SDL_FRect c = {104, 80, 1150, 616};
    card(c, 26);
    int busy = st->running != TASK_NONE, installed = tasks_installed();
    float x = c.x + 32, w = c.w - 64;
    text_draw(x, text_base(c.y + 46, 30), 30, C_TEXT, ui_text(UI_GAME_FILES_HEADING));
    text_draw(x, text_base(c.y + 80, 15), 15, C_DIM, ui_text(UI_GAME_FILES_SUB));

    char upd[PATH_CAP * 2] = "";
    for (int i = 0; i < se->update_count; i++) {
        size_t k = strlen(upd);
        snprintf(upd + k, sizeof upd - k, "%s%s", i ? " + " : "", se->updates[i]);
    }
    static const UiKey labels[3] = {UI_BASE_GAME, UI_UPDATE_1_0_1, UI_KEYS};
    static const UiKey hints[3] = {UI_HINT_BASE, UI_HINT_UPDATE, UI_HINT_KEYS};
    static const int icons[3] = {ICON_CART, ICON_LAYERS, ICON_KEY};
    const SDL_Color tints[3] = {C_RED, C_BLUE, C_GOLD};
    const char *vals[3] = {se->base, upd, se->keys};
    float y = c.y + 110;
    for (int i = 0; i < 3; i++, y += 92) {
        SDL_FRect row = {x, y, w, 80};
        draw_rrect(row, 18, (SDL_Color){255, 255, 255, 12});
        draw_rrect_line(row, 18, 1, (SDL_Color){255, 255, 255, 16});
        float cy = y + 40;
        draw_circle(x + 40, cy, 24, alpha(tints[i], 60));
        draw_icon(icons[i], x + 40, cy, 26, tints[i]);
        if (vals[i][0]) {
            draw_circle(x + 58, cy + 17, 10, C_LEAF);
            draw_icon(ICON_CHECK, x + 58, cy + 17, 13, C_LEAF_DARK);
        }
        text_draw(x + 80, text_base(y + 22, 18), 18, C_TEXT, ui_text(labels[i]));
        float lw = text_width(18, ui_text(labels[i]));
        char fit[PATH_CAP];
        text_draw(x + 92 + lw, text_base(y + 22, 13), 13, C_FAINT,
                  text_fit(13, ui_text(hints[i]), w - 320 - lw, 0, fit, sizeof fit));
        const char *v = vals[i][0] ? vals[i] : ui_text(i == PICK_UPDATE ? UI_NOT_CHOSEN_OPTIONAL : UI_NOT_CHOSEN);
        text_draw(x + 80, text_base(y + 52, 15), 15, vals[i][0] ? C_DIM : alpha(C_FAINT, 220),
                  text_fit(15, v, w - 260, 1, fit, sizeof fit));
        if (button((SDL_FRect){x + w - 136, cy - 21, 120, 42}, ui_text(UI_CHOOSE), -1, BTN_GLASS, !busy)) choose((Pick)i);
    }

    // What the install needs, as three small facts.
    static const UiKey facts[3] = {UI_FACT_DISK, UI_FACT_MEMORY, UI_FACT_TIME};
    float fx = x;
    for (int i = 0; i < 3; i++) {
        draw_icon(ICON_INFO, fx + 9, y + 12, 16, C_FAINT);
        text_draw(fx + 24, text_base(y + 12, 14), 14, C_FAINT, ui_text(facts[i]));
        fx += text_width(14, ui_text(facts[i])) + 52;
    }

    // The running task or its error; when there is none, the three steps from here to playing.
    SDL_FRect sb = {x, y + 44, w, 0};
    float need = status_block(sb, st, 1, 0);
    if (need > 0 && sb.y + need < c.y + c.h - 92) status_block(sb, st, 0, 0);
    else if (need <= 0) {
        static const UiKey steps[3][2] = {{UI_STEP_CHOOSE_FILES, UI_STEP_CHOOSE_FILES_SUB},
                                          {UI_INSTALL, UI_STEP_INSTALL_SUB},
                                          {UI_PLAY, UI_STEP_PLAY_SUB}};
        const SDL_Color dots[3] = {C_RED, C_GOLD, C_BLUE};
        int done[3] = {files_chosen(se), installed, 0};
        float sw = (w - 32) / 3, sy = y + 60;
        for (int i = 0; i < 3; i++) {
            float sx = x + (sw + 16) * (float)i;
            SDL_FRect s = {sx, sy, sw, 76};
            draw_rrect(s, 18, (SDL_Color){0, 0, 0, 50});
            draw_circle(sx + 38, sy + 38, 20, done[i] ? C_LEAF : dots[i]);
            if (done[i]) draw_icon(ICON_CHECK, sx + 38, sy + 38, 20, C_LEAF_DARK);
            else {
                char num[4];
                snprintf(num, sizeof num, "%d", i + 1);
                text_center(sx + 38, sy + 38, 20, i == 1 ? C_GOLD_INK : (SDL_Color){255, 255, 255, 255}, num);
            }
            text_draw(sx + 72, text_base(sy + 28, 18), 18, C_TEXT, ui_text(steps[i][0]));
            text_draw(sx + 72, text_base(sy + 52, 14), 14, C_FAINT, ui_text(steps[i][1]));
        }
    }
    SDL_FRect ib = {x + w - 260, c.y + c.h - 84, 260, 56};
    int ready = files_chosen(se);
    if (button(ib, ui_text(installed ? UI_REBUILD : UI_INSTALL), installed ? ICON_REFRESH : ICON_DOWNLOAD,
               installed ? BTN_GLASS : BTN_PRIMARY, !busy && ready))
        task_start(TASK_INSTALL);
    text_wrap(x, text_base(ib.y + 28, 14) - 9, w - 300, 14, 19, C_FAINT,
              ui_text(installed ? UI_REBUILD_NOTE : ready ? UI_INSTALL_NOTE_READY : UI_INSTALL_NOTE_NEED), 2, 1);
}

// ---- Settings

static void value_control(SDL_FRect r, int t, int k, int enabled, int focused, int allow_mouse) {
    char buf[96];
    const char *v = prefs_value(t, k, buf, sizeof buf);
    int pending = prefs_pending(t, k), typing = prefs_typing(t, k);
    const float btn = 28.0f;
    SDL_FRect lb = {r.x, r.y + (r.h - btn) * 0.5f, btn, btn}, rb = {r.x + r.w - btn, lb.y, btn, btn};
    int i, n;
    prefs_position(t, k, &i, &n);
    for (int side = 0; side < 2; side++) {
        SDL_FRect b = side ? rb : lb;
        int can = enabled && (side ? i < n - 1 || i < 0 : i > 0 || i < 0);
        int hv = allow_mouse && can && hit(b);
        if (hv) g_pointer = 1;
        draw_circle(b.x + btn * 0.5f, b.y + btn * 0.5f, btn * 0.5f,
                    (SDL_Color){255, 255, 255, (Uint8)(hv ? 46 : focused && can ? 26 : 14)});
        draw_icon(side ? ICON_RIGHT : ICON_LEFT, b.x + btn * 0.5f, b.y + btn * 0.5f, 14,
                  can ? C_TEXT : alpha(C_FAINT, 120));
        if (hv && g_click) prefs_step(t, k, side ? 1 : -1, 0);
    }
    SDL_Color ink = !enabled ? C_FAINT : typing ? C_GOLD : pending ? C_GOLD : C_TEXT;
    char fit[96];
    float val_cy = r.y + 18.0f;
    text_center(r.x + r.w * 0.5f, val_cy, 16, ink, text_fit(16, v, r.w - 74.0f, 0, fit, sizeof fit));
    // Indicator track cleanly separated below the value text (descender bottom ~28, track at y=40 on a 50 px row).
    float tw = r.w - 92.0f;
    if (tw < 48.0f) tw = 48.0f;
    float tx = r.x + (r.w - tw) * 0.5f, ty = r.y + r.h - 10.0f;
    if (i >= 0 && n > 1) {
        int is_range = prefs_is_range(t, k);
        SDL_Color active = enabled ? (pending ? C_GOLD : C_LEAF) : C_FAINT;
        if (!is_range && n <= 5) {
            float gap = tw / (float)(n - 1);
            if (gap > 16.0f) gap = 16.0f;
            tx = r.x + (r.w - gap * (float)(n - 1)) * 0.5f;
            for (int d = 0; d < n; d++)
                draw_circle(tx + gap * (float)d, ty, d == i ? 3.2f : 2.1f,
                            d == i ? active : (SDL_Color){255, 255, 255, 44});
        } else {
            float frac = (float)i / (float)(n - 1);
            draw_rrect((SDL_FRect){tx, ty - 2.0f, tw, 4.0f}, 2.0f, (SDL_Color){255, 255, 255, 34});
            if (frac > 0.0f)
                draw_rrect((SDL_FRect){tx, ty - 2.0f, fmaxf(tw * frac, 4.0f), 4.0f}, 2.0f, active);
            draw_circle(tx + tw * frac, ty, 4.5f, active);
        }
    }
    // A click on the value steps forward and goes round.
    SDL_FRect mid = {lb.x + btn + 4.0f, r.y, r.w - 2.0f * (btn + 4.0f), r.h};
    if (allow_mouse && enabled && hit(mid)) {
        g_pointer = 1;
        if (g_click) prefs_step(t, k, 1, 1);
    }
}

static void settings_rows(SDL_FRect area, int locked, char *help, size_t help_cap, int *help_warn) {
    int t = g_tab;
    int n_rows = prefs_rows(t);
    float note_h = t == 3 ? UI_CONTROLS_NOTE_H : 0.0f;
    SDL_FRect list = {area.x, area.y, area.w, area.h - note_h};
    if (list.h < 0.0f) list.h = 0.0f;
    float content_h = n_rows > 0 ? (float)n_rows * UI_SETTINGS_ROW_PITCH - UI_SETTINGS_ROW_GAP : 0.0f;
    float max_scroll = content_h > list.h ? content_h - list.h : 0.0f;
    int in_list = hit(list);
    if (in_list && g_wheel_y != 0.0f && max_scroll > 0.0f) {
        g_scroll[t] -= g_wheel_y * 42.0f;
        g_wheel_y = 0.0f;
    }
    if (g_scroll[t] < 0.0f) g_scroll[t] = 0.0f;
    if (g_scroll[t] > max_scroll) g_scroll[t] = max_scroll;

    float bar_reserve = max_scroll > 0.0f ? 14.0f : 0.0f;
    float vc_w = (list.w - bar_reserve) < 700.0f ? 252.0f : 336.0f;

    // Pre-assign focus IDs and ensure keyboard focus scrolls the active row cleanly into view.
    int first_id = g_fcount;
    if (g_kb && g_focus >= first_id && g_focus < first_id + n_rows) {
        int fk = g_focus - first_id;
        float ry = (float)fk * UI_SETTINGS_ROW_PITCH;
        if (ry < g_scroll[t]) g_scroll[t] = ry;
        else if (ry + UI_SETTINGS_ROW_H > g_scroll[t] + list.h)
            g_scroll[t] = ry + UI_SETTINGS_ROW_H - list.h;
        if (g_scroll[t] < 0.0f) g_scroll[t] = 0.0f;
        if (g_scroll[t] > max_scroll) g_scroll[t] = max_scroll;
    }

    // Reserve scrollbar track hit area so clicks on the thumb do not interact with rows.
    SDL_FRect track = {list.x + list.w - 6.0f, list.y + 2.0f, 6.0f, list.h > 4.0f ? list.h - 4.0f : 0.0f};
    int over_bar = max_scroll > 0.0f && hit((SDL_FRect){track.x - 4.0f, track.y, 12.0f, track.h});
    if (max_scroll > 0.0f && track.h > 0.0f) {
        float thumb_h = fmaxf(track.h * (list.h / content_h), 28.0f);
        if (thumb_h > track.h) thumb_h = track.h;
        float thumb_range = track.h - thumb_h;
        float thumb_y = track.y + (max_scroll > 0.0f ? (g_scroll[t] / max_scroll) * thumb_range : 0.0f);
        SDL_FRect thumb = {track.x, thumb_y, track.w, thumb_h};
        if (g_click && over_bar) {
            if (hit((SDL_FRect){thumb.x - 4.0f, thumb.y, 12.0f, thumb.h})) {
                g_sb_drag = 1;
                g_sb_drag_dy = g_my - thumb_y;
            } else if (thumb_range > 0.0f) {
                float ny = g_my - track.y - thumb_h * 0.5f;
                g_scroll[t] = fminf(fmaxf(ny / thumb_range, 0.0f), 1.0f) * max_scroll;
                g_sb_drag = 1;
                g_sb_drag_dy = thumb_h * 0.5f;
            }
            g_click = 0;
        }
        if (g_sb_drag && g_mouse_held && thumb_range > 0.0f) {
            float ny = g_my - g_sb_drag_dy - track.y;
            g_scroll[t] = fminf(fmaxf(ny / thumb_range, 0.0f), 1.0f) * max_scroll;
        } else if (!g_mouse_held) {
            g_sb_drag = 0;
        }
    } else {
        g_sb_drag = 0;
    }

    int allow_mouse = in_list && !over_bar && !g_sb_drag;
    draw_clip(list);
    for (int k = 0; k < n_rows; k++) {
        float y = list.y + (float)k * UI_SETTINGS_ROW_PITCH - g_scroll[t];
        SDL_FRect r = {list.x + 2.0f, y, list.w - bar_reserve - 4.0f, UI_SETTINGS_ROW_H};
        int id = g_fcount++;
        int visible = r.y + r.h > list.y && r.y < list.y + list.h;
        if (g_moved && visible && allow_mouse && hit(r)) g_focus = id, g_kb = 0;
        int focused = id == g_focus;
        const char *unused = prefs_unused(t, k);
        int enabled = !locked && !unused;
        int hover = visible && allow_mouse && hit(r);
        if (focused && enabled) {
            if (g_step) prefs_step(t, k, g_step, 0), g_step = 0;
            if (g_activate) prefs_step(t, k, 1, 1), g_activate = 0;
            if (g_digit > -2) prefs_type(t, k, g_digit), g_digit = -2;
        }
        if (focused || (hover && !g_kb)) {
            if (unused) str_copy(help, help_cap, unused), *help_warn = 1;
            else prefs_help(t, k, help, help_cap), *help_warn = 0;
        }
        if (!visible) continue;
        if (focused || hover) draw_rrect(r, 12, (SDL_Color){255, 255, 255, (Uint8)(focused ? 22 : 14)});
        if (focused && g_kb)
            draw_rrect_line((SDL_FRect){r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f}, 12, 1.5f, alpha(C_GOLD, 200));
        int pending = prefs_pending(t, k);
        if (pending) draw_circle(r.x + 12, r.y + r.h * 0.5f, 4, C_GOLD);
        char lfit[128];
        float label_max_w = r.w - vc_w - 44.0f;
        if (label_max_w < 80.0f) label_max_w = 80.0f;
        const char *lbl = text_fit(17, prefs_label(t, k), label_max_w, 0, lfit, sizeof lfit);
        text_draw(r.x + 24, text_base(r.y + r.h * 0.5f, 17), 17,
                  unused ? C_FAINT : pending ? (SDL_Color){255, 236, 170, 255} : C_TEXT, lbl);
        value_control((SDL_FRect){r.x + r.w - vc_w - 8.0f, r.y, vc_w, r.h}, t, k, enabled, focused, allow_mouse);
    }
    draw_clip_reset();

    // Slim scrollbar rendered outside the row clip area.
    if (max_scroll > 0.0f && track.h > 0.0f) {
        float thumb_h = fmaxf(track.h * (list.h / content_h), 28.0f);
        if (thumb_h > track.h) thumb_h = track.h;
        float thumb_y = track.y + (g_scroll[t] / max_scroll) * (track.h - thumb_h);
        draw_rrect(track, 3.0f, (SDL_Color){255, 255, 255, 24});
        draw_rrect((SDL_FRect){track.x, thumb_y, track.w, thumb_h}, 3.0f,
                   (SDL_Color){255, 255, 255, (Uint8)(g_sb_drag || over_bar ? 150 : 92)});
        if (over_bar || g_sb_drag) g_pointer = 1;
    }

    if (t == 3) {   // Controls: pinned below the scrollable list so it never collides with rows.
        float ny = list.y + list.h + 18.0f;
        char nfit[240];
        draw_icon(ICON_INFO, area.x + 12, ny, 14, C_FAINT);
        text_draw(area.x + 28, text_base(ny, 12), 12, C_FAINT,
                  text_fit(12, ui_text(UI_CONTROLS_NOTE), area.w - 34.0f, 0, nfit, sizeof nfit));
    }
}

// The Launcher tab: things the launcher does at once rather than settings to apply.
static void launcher_rows(SDL_FRect area, const UiSettingsLayout *lay, const Status *st, int locked, char *help,
                          size_t help_cap) {
    char dll[PATH_CAP];
    path_join(dll, sizeof dll, g_dir, "game/nvngx_dlss.dll");   // any nvngx_dlss.dll counts, ours or the player's
    int have = file_exists(dll), busy = st->running != TASK_NONE;
    char progress[64];
    snprintf(progress, sizeof progress, "%s", ui_text(UI_DOWNLOADING));
    if (st->running == TASK_DLSS && st->frac >= 0)
        snprintf(progress, sizeof progress, ui_text(UI_DOWNLOADING_PCT), (int)(st->frac * 100 + 0.5f));
#ifdef _WIN32
    const char *no_ngx = ui_text(UI_NO_NGX_WIN);
#else
    const char *no_ngx = ui_text(UI_NO_NGX_LINUX);
#endif
    const char *dlss_state = have ? ui_text(UI_DLSS_INSTALLED_STATE)
                             : !g_ngx ? no_ngx
                             : is_recomp_launcher() ? ui_text(UI_DLSS_BY_RECOMPLAUNCHER)
                             : st->running == TASK_DLSS ? progress
                                                        : ui_text(UI_DLSS_NOT_DOWNLOADED);
    struct { const char *title, *desc; int icon; SDL_Color tint; } rows[] = {
        {ui_text(UI_DLSS_ROW_TITLE), dlss_state, ICON_DOWNLOAD, C_LEAF},
        {ui_text(UI_SAFE_DISPLAY), ui_text(safe_display_on() ? UI_SAFE_ON_DESC : UI_SAFE_OFF_DESC), ICON_CHECK, C_BLUE},
        {ui_text(UI_RESET_ALL_SETTINGS), ui_text(UI_RESET_ALL_DESC), ICON_REFRESH, C_RED},
        {ui_text(UI_PROFILE_FOLDER), ui_text(UI_PROFILE_FOLDER_DESC), ICON_FOLDER, C_GOLD},
    };
    float ch = lay->launcher_card_h, gap = lay->launcher_card_gap;
    float y = area.y;
    for (int i = 0; i < 4; i++, y += ch + gap) {
        SDL_FRect r = {area.x, y, area.w, ch};
        int f_before = g_fcount;
        draw_rrect(r, 18, (SDL_Color){255, 255, 255, 12});
        draw_rrect_line(r, 18, 1, (SDL_Color){255, 255, 255, 16});
        draw_circle(r.x + 38, r.y + ch * 0.5f, 22, alpha(rows[i].tint, 56));
        draw_icon(rows[i].icon, r.x + 38, r.y + ch * 0.5f, 22, rows[i].tint);
        text_draw(r.x + 74, text_base(r.y + 25.0f, 18), 18, C_TEXT, rows[i].title);
        text_wrap(r.x + 74, r.y + 50.0f, area.w - 360.0f, 14, 18, i == 0 && have ? C_LEAF : C_DIM, rows[i].desc, 2, 1);
        float bx = r.x + r.w - 16.0f, by = r.y + (ch - 42.0f) * 0.5f;
        if (i == 0) {
            if (button((SDL_FRect){bx - 110, by, 110, 42}, ui_text(UI_LICENSE), -1, BTN_GHOST, 1)) SDL_OpenURL(DLSS_LICENSE_URL);
            if (have) {
                SDL_FRect b = {bx - 270, by, 150, 42};
                draw_rrect(b, 14, (SDL_Color){0, 0, 0, 120});
                draw_icon(ICON_CHECK, b.x + 30, b.y + 21, 16, C_FAINT);
                text_draw(b.x + 44, text_base(b.y + 21, 16), 16, C_FAINT, ui_text(UI_INSTALLED));
            } else if (button((SDL_FRect){bx - 270, by, 150, 42}, ui_text(UI_DOWNLOAD), ICON_DOWNLOAD, BTN_PRIMARY,
                              g_ngx && !busy && !is_recomp_launcher()))
                ask_dlss();
        } else if (i == 1) {
            int on = safe_display_on();
            text_right(bx - 90, by + 21, 16, on ? C_LEAF : C_FAINT, ui_text(on ? UI_ON : UI_OFF));
            if (toggle((SDL_FRect){bx - 76, by + 3, 76, 36}, on, !locked)) {
                if (!set_safe_display(!on)) toast(1, ui_text(UI_WRITE_SETTINGS_FAIL));
                else if (!on) toast(0, ui_text(UI_SAFE_ON_TOAST));
                else toast(0, ui_text(UI_SAFE_OFF_TOAST));
                prefs_load();
            }
        } else if (i == 2) {
            if (button((SDL_FRect){bx - 200, by, 200, 42}, ui_text(UI_RESET_ELLIPSIS), -1, BTN_DANGER, !locked))
                modal(MODAL_RESET, ui_text(UI_RESET_MODAL_TITLE), ui_text(UI_RESET_MODAL_TEXT),
                      ui_text(UI_RESET_BUTTON), ui_text(UI_CANCEL), NULL, 1, 1);
        } else if (button((SDL_FRect){bx - 200, by, 200, 42}, ui_text(UI_OPEN), ICON_FOLDER, BTN_GLASS, 1)) {
            char prof[PATH_CAP];
            path_join(prof, sizeof prof, g_dir, "profile");
            mkdirs(prof);
            plat_open_folder(prof);
        }
        int child_focused = g_focus >= f_before && g_focus < g_fcount;
        if (hit(r) || child_focused) str_copy(help, help_cap, rows[i].desc);
    }
}

static void page_settings(const Status *st) {
    SDL_FRect c = {104, 80, 1150, 616};
    card(c, 26);
    int locked = st->running != TASK_NONE;
    UiSettingsLayout lay = ui_settings_layout(c.x, c.y, c.w, c.h, 0);
    float x = lay.area_x, w = lay.area_w;
    text_draw(x + 8, text_base(c.y + 46, 30), 30, C_TEXT, ui_text(UI_SETTINGS));
    const char *state = locked ? ui_text(st->running == TASK_PLAY ? UI_STATE_CLOSE_GAME : UI_STATE_WAIT_TASK)
                               : ui_text(UI_STATE_CHANGES_NEXT);
    float sw = text_width(14, state) + 40;
    SDL_FRect chip = {x + w - sw, c.y + 30, sw, 30};
    draw_rrect(chip, 15, locked ? (SDL_Color){255, 196, 92, 40} : (SDL_Color){255, 255, 255, 16});
    draw_icon(locked ? ICON_ALERT : ICON_INFO, chip.x + 17, chip.y + 15, 15, locked ? C_AMBER : C_DIM);
    text_draw(chip.x + 30, text_base(chip.y + 15, 14), 14, locked ? C_AMBER : C_DIM, state);

    // The tabs: Q and E, or the shoulder buttons, go through them too.
    float tx = x + 4, ty = c.y + 80;
    for (int t = 0; t <= TAB_LAUNCHER; t++) {
        const char *name = t == TAB_LAUNCHER ? ui_text(UI_LAUNCHER) : prefs_tab_name(t);
        float tw = text_width(16, name) + 32;
        SDL_FRect r = {tx, ty, tw, 38};
        int on = t == g_tab, hv = hit(r);
        if (hv) g_pointer = 1;
        if (on) draw_rrect_grad(r, 19, (SDL_Color){176, 236, 104, 255}, (SDL_Color){120, 200, 64, 255});
        else if (hv) draw_rrect(r, 19, (SDL_Color){255, 255, 255, 26});
        text_center(r.x + tw / 2, r.y + 19, 16, on ? C_LEAF_DARK : C_DIM, name);
        if (hv && g_click && !on) set_tab(t);
        tx += tw + 6;
    }
    if (g_tab == 3) {
        float max_hw = (x + w - 4.0f) - (tx + 12.0f);
        if (max_hw > 80.0f) {
            char hint_fit[128];
            text_right(x + w - 4, ty + 19, 13, C_DIM,
                       text_fit(13, ui_text(UI_PAD_TEST_ESCAPE_HINT), max_hw, 0, hint_fit, sizeof hint_fit));
        }
    } else if (g_kb) {
        text_right(x + w - 4, ty + 19, 13, C_FAINT, ui_text(UI_SWITCH_TABS));
    }
    draw_rect((SDL_FRect){x, ty + 52, w, 1}, C_LINE);

    char help[600] = "";
    int warn = 0;
    SDL_FRect area = {lay.area_x, lay.area_y, lay.area_w, lay.area_h};
    if (g_tab == TAB_LAUNCHER) {
        launcher_rows(area, &lay, st, locked, help, sizeof help);
    } else if (g_tab == 3) {
        UiControlsSplit sp = ui_controls_split(area.x, area.y, area.w, area.h);
        SDL_FRect left = {sp.left_x, sp.top_y, sp.left_w, sp.left_h};
        SDL_FRect right = {sp.right_x, sp.stacked ? sp.top_y + sp.left_h + 18.0f : sp.top_y, sp.right_w, sp.right_h};
        settings_rows(left, locked, help, sizeof help, &warn);
        SDL_FRect rb_guess = g_rumble_rect.w > 0 ? g_rumble_rect
                                                 : (SDL_FRect){right.x + right.w - 140.0f, right.y + right.h - 38.0f, 126.0f, 28.0f};
        int rid = focus_id(rb_guess);
        int consumed = 0;
        pad_tester_draw(right, g_mx, g_my, g_click, &g_pointer, rid == g_focus, g_activate, g_kb, &consumed, &g_rumble_rect);
        if (consumed) g_activate = 0;
    } else {
        settings_rows(area, locked, help, sizeof help, &warn);
    }

    // Notice banner sized cleanly to 1 or 2 wrapped lines and anchored strictly above the footer.
    if (help[0]) {
        int nlines = text_wrap(0, 0, w - 60.0f, 14, 19, C_DIM, help, 2, 0);
        if (nlines < 1) nlines = 1;
        UiSettingsLayout nlay = ui_settings_layout(c.x, c.y, c.w, c.h, nlines);
        SDL_FRect hb = {x, nlay.notice_y, w, nlay.notice_h};
        draw_rrect(hb, 14, warn ? (SDL_Color){255, 196, 92, 26} : (SDL_Color){0, 0, 0, 68});
        draw_rrect_line(hb, 14, 1, warn ? (SDL_Color){255, 196, 92, 54} : (SDL_Color){255, 255, 255, 18});
        float iy = nlines == 1 ? hb.y + hb.h * 0.5f : hb.y + 19.0f;
        float ty_base = nlines == 1 ? text_base(hb.y + hb.h * 0.5f, 14) : hb.y + 23.0f;
        draw_icon(warn ? ICON_ALERT : ICON_INFO, hb.x + 22, iy, 17, warn ? C_AMBER : C_LEAF);
        text_wrap(hb.x + 42, ty_base, hb.w - 58.0f, 14, 19,
                  warn ? (SDL_Color){255, 226, 170, 255} : C_DIM, help, 2, 1);
    }

    // Restore defaults, Discard, Apply.
    float by = lay.footer_y;
    if (tasks_precompile_active()) {
        const char *skip_lbl = ui_text(UI_PRECOMPILE_SKIP);
        float skip_w = compact_button_width(skip_lbl);
        float sx = g_tab != TAB_LAUNCHER ? x + 224.0f : x;
        SDL_FRect sk = {sx, by + 4, skip_w, 36};
        if (compact_button(sk, skip_lbl, 1)) tasks_skip_precompile();
    }
    if (g_tab != TAB_LAUNCHER) {
        if (button((SDL_FRect){x, by, 210, 44}, ui_text(UI_RESTORE_DEFAULTS), ICON_REFRESH, BTN_GHOST, !locked)) {
            prefs_reset_tab(g_tab);
            toast(0, ui_text(UI_TAB_DEFAULT_TOAST));
        }
        int pend = prefs_pending_count();
        char al[48];
        if (pend) snprintf(al, sizeof al, ui_text(UI_APPLY_CHANGES), pend, ui_count_suffix(UI_APPLY_CHANGES, pend));
        else snprintf(al, sizeof al, "%s", ui_text(UI_ALL_SAVED));
        if (button((SDL_FRect){x + w - 230, by, 230, 44}, al, pend ? ICON_CHECK : -1, BTN_PRIMARY, pend && !locked)) {
            if (prefs_apply()) toast(0, ui_text(UI_SAVED_TOAST));
            else toast(1, ui_text(UI_SAVE_BAD_TOAST));
        }
        if (pend && button((SDL_FRect){x + w - 360, by, 120, 44}, ui_text(UI_DISCARD), -1, BTN_GHOST, 1)) prefs_discard();
    } else {
        float fx = tasks_precompile_active() ? x + compact_button_width(ui_text(UI_PRECOMPILE_SKIP)) + 14.0f : x + 8.0f;
        float fw = (x + w - 8.0f) - fx;
        char note_fit[192];
        const char *note = ui_text(is_recomp_launcher() ? UI_RL_SETTINGS_SHARED_NOTE : UI_LAUNCHER_TAB_NOTE);
        if (fw > 40.0f)
            text_draw(fx, text_base(by + 22, 14), 14, is_recomp_launcher() ? C_DIM : C_FAINT,
                      text_fit(14, note, fw, 0, note_fit, sizeof note_fit));
    }
}

// ---- the dialog and the toast over everything

static void modal_answer(int b) {
    int what = g_modal.what;
    g_modal.what = MODAL_NONE;
    if (what == MODAL_DLSS) {
        if (b == 1) {
            SDL_OpenURL(DLSS_LICENSE_URL);
            g_modal.what = MODAL_DLSS;   // stays open, as before
        } else if (b == 0) {
            set_dlss("yes");
            task_start(TASK_DLSS);
        }
    } else if (what == MODAL_RESET && b == 0) {
        int count, r = reset_game_settings(&count);
        if (r > 0) {   // with every setting at its default there is nothing for Safe display to put back
            char backup[PATH_CAP];
            safe_backup_path(backup, sizeof backup);
            SDL_RemovePath(backup);
        }
        prefs_discard();
        prefs_load();
        if (r > 0) toast(0, ui_text(count ? UI_RESET_DONE_TOAST : UI_NOTHING_TO_RESET_TOAST));
        else toast(1, ui_text(UI_RESET_FAILED_TOAST));
    } else if (what == MODAL_LEAVE) {
        int to = g_leave_to;
        g_leave_to = -1;
        if (b == 0 && !prefs_apply()) {
            toast(1, ui_text(UI_SAVE_KEPT_TOAST));
            return;
        }
        if (b == 0) toast(0, ui_text(UI_SAVED_TOAST));
        if (b == 1) prefs_discard();
        if (b <= 1 && to >= 0) go(to);
    } else if (what == MODAL_QUIT && b == 0) g_quit = 1;
}

static void draw_modal(void) {
    draw_rect((SDL_FRect){0, 0, W, H}, (SDL_Color){0, 10, 4, 150});
    float w = 560;
    int lines = text_wrap(0, 0, w - 64, 16, 23, C_TEXT, g_modal.text, 8, 0);
    float h = 150 + 23.0f * (float)lines;
    SDL_FRect r = {(W - w) / 2, (H - h) / 2, w, h};
    draw_shadow(r, 24, 40, 14, (SDL_Color){0, 0, 0, 160});
    draw_rrect_grad(r, 24, (SDL_Color){20, 26, 38, 250}, (SDL_Color){12, 16, 26, 252});
    draw_rrect_line(r, 24, 1, (SDL_Color){255, 255, 255, 34});
    text_draw(r.x + 32, text_base(r.y + 42, 24), 24, C_TEXT, g_modal.title);
    text_wrap(r.x + 32, r.y + 82, w - 64, 16, 23, C_DIM, g_modal.text, 8, 1);
    float bx = r.x + r.w - 28;
    for (int i = g_modal.n - 1; i >= 0; i--) {
        float bw = text_width(17, g_modal.btn[i]) + 44;
        SDL_FRect b = {bx - bw, r.y + r.h - 66, bw, 44};
        int style = i == g_modal.primary ? (g_modal.what == MODAL_RESET || g_modal.what == MODAL_QUIT ? BTN_DANGER : BTN_PRIMARY)
                                         : BTN_GHOST;
        int hv = hit(b);
        if (hv) g_pointer = 1;
        if (g_moved && hv) g_modal.focus = i, g_kb = 0;
        // Drawn as a button, answered here: the dialog keeps its own focus.
        int save_focus = g_focus, save_act = g_activate, save_click = g_click;
        g_focus = -100, g_activate = 0, g_click = 0;
        button(b, g_modal.btn[i], -1, style, 1);
        g_focus = save_focus, g_activate = save_act, g_click = save_click;
        if (g_kb && g_modal.focus == i) focus_ring(b, 14);
        if (g_click && hv) {
            g_click = 0;
            modal_answer(i);
            return;
        }
        bx -= bw + 10;
    }
    if (g_activate) {
        g_activate = 0;
        modal_answer(g_modal.focus);
    }
}

static void draw_toast(void) {
    if (!g_toast[0] || SDL_GetTicks() > g_toast_until) return;
    float left = (float)(g_toast_until - SDL_GetTicks()), a = left < 400 ? left / 400 : 1;
    float w = text_width(16, g_toast) + 64;
    SDL_FRect r = {408 + (848 - w) / 2, 30, w, 44};
    draw_shadow(r, 22, 16, 6, (SDL_Color){0, 0, 0, (Uint8)(120 * a)});
    draw_rrect(r, 22, g_toast_bad ? (SDL_Color){120, 34, 28, (Uint8)(245 * a)} : (SDL_Color){24, 70, 40, (Uint8)(245 * a)});
    draw_rrect_line(r, 22, 1, (SDL_Color){255, 255, 255, (Uint8)(40 * a)});
    draw_icon(g_toast_bad ? ICON_ALERT : ICON_CHECK, r.x + 26, r.y + 22, 18, alpha(g_toast_bad ? C_RED : C_LEAF, (int)(255 * a)));
    text_draw(r.x + 44, text_base(r.y + 22, 16), 16, alpha(C_TEXT, (int)(255 * a)), g_toast);
}

// ---- drifting pollen over the art

static void pollen(void) {
    float t = (float)SDL_GetTicks() / 1000.0f;
    for (int i = 0; i < 34; i++) {
        float ph = (float)i * 2.39996f, speed = 6 + (float)(i % 5) * 3;
        float y = fmodf(700 - t * speed + (float)(i * 97 % 640), 700) + 10;
        float x = 400 + fmodf((float)(i * 211 % 900) + sinf(t * 0.4f + ph) * 30, 880);
        float r = 1.2f + (float)(i % 3) * 0.7f, tw = 0.6f + 0.4f * sinf(t * 1.3f + ph);
        draw_circle(x, y, r * 4, (SDL_Color){255, 246, 200, (Uint8)(22 * tw)});
        draw_circle(x, y, r, (SDL_Color){255, 250, 225, (Uint8)(190 * tw)});
    }
}

// ---- the frame

static void handle_nav(void) {
    for (int i = 0; i < g_nav_n; i++) {
        int n = g_nav[i];
        g_kb = 1;
        if (g_modal.what) {
            if (n == NAV_LEFT || n == NAV_UP) g_modal.focus = (g_modal.focus + g_modal.n - 1) % g_modal.n;
            else if (n == NAV_RIGHT || n == NAV_DOWN) g_modal.focus = (g_modal.focus + 1) % g_modal.n;
            else if (n == NAV_OK) g_activate = 1;
            else if (n == NAV_BACK) modal_answer(g_modal.cancel);
            continue;
        }
        if (n == NAV_UP && g_focus > 0) g_focus--;
        else if (n == NAV_DOWN && g_focus < g_fcount_last - 1) g_focus++;
        else if (n == NAV_LEFT) g_step = -1;
        else if (n == NAV_RIGHT) g_step = 1;
        else if (n == NAV_OK) g_activate = 1;
        else if (n == NAV_BACK && g_page != PAGE_HOME) go(PAGE_HOME);
        else if (g_page == PAGE_SETTINGS && (n == NAV_TAB_PREV || n == NAV_TAB_NEXT))
            set_tab(g_tab + (n == NAV_TAB_NEXT ? 1 : -1));
    }
    g_nav_n = 0;
}

// --preview-install: the window as it looks during a first install, going round the real steps (tasks.c
// build_and_install) with made-up progress and log lines, to check the look. Nothing runs and nothing is written.
static int g_preview;   // 0, or the step the preview starts at
static Uint64 g_preview_t0;
static void preview_install(Status *st) {
    enum { PLAIN, FILES, CHUNKS, NINJA, PRECOMPILE };
    static const struct { UiKey step; float secs; int kind; const char *lines[4]; } steps[] = {
        {UI_STEP_CHECK_SPACE, 3, PLAIN, {"free disk 212.4 GB (need 60), memory 21.3 of 31.9 GB free"}},
        {UI_STEP_TOOLCHAIN, 3, PLAIN, {"toolchain 3f9a1c2e7b4d8a10 is there", "work/src synced from versions/" CRAFTED_VERSION ": 0 files changed"}},
        {UI_STEP_CHECK_FILES, 4, PLAIN, {"checking the update's version", "the base game and update 1.0.1 match"}},
        {UI_STEP_EXTRACT, 7, FILES, {0}},
        {UI_STEP_GENERATE, 8, CHUNKS, {0}},
        {UI_STEP_COMPILE, 14, NINJA, {0}},
        {UI_STEP_TRANSLATOR, 2, PLAIN, {"translator from versions/" CRAFTED_VERSION "/xlate"}},
        {UI_STEP_INSTALLING, 3, PLAIN, {"copying the game into game/", "committed version " CRAFTED_VERSION}},
        {UI_STEP_PRECOMPILE, 5, PRECOMPILE, {0}},
        {UI_STEP_PREWARM, 3, PLAIN, {"pipeline keys loaded", "pipelines prewarmed"}},
    };
    enum { N = (int)(sizeof steps / sizeof *steps) };
    float total = 0;
    for (int i = 0; i < N; i++) total += steps[i].secs;
    float t = 0;
    for (int i = 0; i < g_preview - 1 && i < N; i++) t += steps[i].secs;   // --preview-install STEP starts there
    t = fmodf(t + (float)(SDL_GetTicks() - g_preview_t0) / 1000.0f, total);
    int i = 0;
    while (i < N - 1 && t >= steps[i].secs) t -= steps[i++].secs;
    float u = t / steps[i].secs;
    st->running = TASK_INSTALL, st->failed = 0, st->notice[0] = 0;
    st->step_i = i + 1, st->step_n = N;
    if (steps[i].kind == PRECOMPILE) {
        int done = (int)(u * 23497), eta = (int)((1 - u) * 136);
        snprintf(st->step, sizeof st->step, ui_text(UI_PRECOMPILE_PROGRESS), done, 23497, eta);
    } else str_copy(st->step, sizeof st->step, ui_text(steps[i].step));
    st->frac = steps[i].kind == PLAIN ? -1 : u;
    st->line_head = 0, st->line_count = 0;
    // The log holds the steps before this one too, as a real install's does.
#define LINE(...) snprintf(st->lines[st->line_count++], sizeof st->lines[0], __VA_ARGS__)
    for (int j = 0; j <= i; j++) {
        float uj = j < i ? 1 : u;
        LINE("== %s", ui_text(steps[j].step));
        if (steps[j].kind == PLAIN) {
            for (int k = 0; k < 4 && steps[j].lines[k] && uj * 3 >= k; k++) LINE("%s", steps[j].lines[k]);
            continue;
        }
        for (int k = 3; k >= 0; k--) {
            float f = uj - (float)k * 0.012f;
            if (f <= 0) continue;
            if (steps[j].kind == FILES) LINE(" %d files, %.2f GiB", (int)(f * 41230), f * 11.84f);
            else if (steps[j].kind == CHUNKS) LINE("emitted %d/%d chunks", (int)(f * 1536), 1536);
            else if (steps[j].kind == PRECOMPILE)
                LINE("PRECOMPILE %d/%d %d%% ETA %ds", (int)(f * 23497), 23497, (int)(f * 100), (int)((1 - f) * 136));
            else LINE("[%d/%d] CC generated/chunk_%04d.c", (int)(f * 1612), 1612, (int)(f * 1536));
        }
    }
#undef LINE
}

static void frame(void) {
    SDL_SetRenderDrawColor(g_ren, 10, 14, 22, 255);
    SDL_RenderClear(g_ren);
    SDL_SetRenderDrawBlendMode(g_ren, SDL_BLENDMODE_BLEND);
    if (g_bg) SDL_RenderTexture(g_ren, g_bg, NULL, &(SDL_FRect){0, 0, W, H});
    // Atmospheric dark scrim (smooth top-to-bottom fade, zero hard seam) so logo, copy and floating glass pills stay crisp
    draw_grad((SDL_FRect){0, 0, W, H}, (SDL_Color){8, 12, 20, 52}, (SDL_Color){8, 12, 20, 152});
    if (!g_bg_file) pollen();

    SDL_LockMutex(g_status.mu);
    Status st = g_status;   // a copy to draw from
    Settings se = g_settings;
    SDL_UnlockMutex(g_status.mu);
    if (g_preview) preview_install(&st);

    handle_nav();
    // While a dialog is open, the window under it takes no clicks and shows no hover.
    int click = g_click, moved = g_moved, act = g_activate;
    float mx = g_mx, my = g_my;
    if (g_modal.what) g_click = 0, g_moved = 0, g_activate = 0, g_mx = g_my = -1;
    g_fcount = 0;
    g_pointer = 0;
    sidebar(&st, &se);
    if (g_page == PAGE_HOME) page_home(&st, &se);
    else if (g_page == PAGE_FILES) page_files(&st, &se);
    else page_settings(&st);
    g_fcount_last = g_fcount;
    if (g_focus >= g_fcount) g_focus = g_fcount - 1;
    draw_toast();
    if (g_modal.what) {
        g_click = click, g_moved = moved, g_activate = act, g_mx = mx, g_my = my;
        draw_modal();
    }
    if (!g_cur_default) g_cur_default = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
    if (!g_cur_pointer) g_cur_pointer = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
    if (g_pointer != g_cur_is_pointer) {
        g_cur_is_pointer = g_pointer;
        SDL_SetCursor(g_pointer ? g_cur_pointer : g_cur_default);
    }
    if (g_shot && SDL_GetTicks() >= g_shot_at) {
        SDL_Surface *shot = SDL_RenderReadPixels(g_ren, NULL);
        if (!shot || !SDL_SaveBMP(shot, g_shot)) launcher_log("--shot %s: %s", g_shot, SDL_GetError());
        else launcher_log("saved the window to %s", g_shot);
        SDL_DestroySurface(shot);
        g_shot = NULL;
    }
    SDL_RenderPresent(g_ren);
    g_click = g_rclick = g_moved = g_activate = g_step = 0;
    g_wheel_y = 0.0f;
    g_digit = -2;
}

// ---- the art, at the window's pixel size

static SDL_Texture *load_png_tex(const char *name) {
    char p[PATH_CAP];
    path_join(p, sizeof p, g_dir, name);
    if (!file_exists(p)) return NULL;
    SDL_Surface *s = SDL_LoadPNG(p);
    if (!s) return NULL;
    SDL_Texture *t = SDL_CreateTextureFromSurface(g_ren, s);
    SDL_DestroySurface(s);
    if (t) SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    return t;
}

static void make_background(void) {
    float px = draw_scale();
    if (g_bg) SDL_DestroyTexture(g_bg);
    g_bg = NULL;
    if (g_ic_play) SDL_DestroyTexture(g_ic_play);
    if (g_ic_files) SDL_DestroyTexture(g_ic_files);
    if (g_ic_settings) SDL_DestroyTexture(g_ic_settings);
    if (g_ic_updates) SDL_DestroyTexture(g_ic_updates);
    if (g_ic_folder) SDL_DestroyTexture(g_ic_folder);
    g_ic_play = load_png_tex("icon_play.png");
    g_ic_files = load_png_tex("icon_files.png");
    g_ic_settings = load_png_tex("icon_settings.png");
    g_ic_updates = load_png_tex("icon_updates.png");
    g_ic_folder = load_png_tex("icon_folder.png");
    if (g_logo) SDL_DestroyTexture(g_logo);
    g_logo = NULL;
    char logo_path[PATH_CAP];
    path_join(logo_path, sizeof logo_path, g_dir, "logo.png");
    if (file_exists(logo_path)) {
        SDL_Surface *ls = SDL_LoadPNG(logo_path);
        if (ls) {
            g_logo_w = ls->w;
            g_logo_h = ls->h;
            g_logo = SDL_CreateTextureFromSurface(g_ren, ls);
            SDL_DestroySurface(ls);
            if (g_logo) SDL_SetTextureScaleMode(g_logo, SDL_SCALEMODE_LINEAR);
        }
    }
    char art[PATH_CAP];
    path_join(art, sizeof art, g_dir, "background.png");
    if (file_exists(art)) {   // the player's own picture, stretched over the window
        SDL_Surface *s = SDL_LoadPNG(art);
        if (s) {
            g_bg = SDL_CreateTextureFromSurface(g_ren, s);
            SDL_DestroySurface(s);
        }
        if (g_bg) {
            SDL_SetTextureScaleMode(g_bg, SDL_SCALEMODE_LINEAR);
            g_bg_file = 1;
            return;
        }
        launcher_log("background: %s: %s", art, SDL_GetError());
    }
    g_bg_file = 0;
    g_bg = art_background(g_ren, (int)(W * px + 0.5f), (int)(H * px + 0.5f), px);
}

static void update_scale(int remake) {
    int ow = W, oh = H;
    SDL_GetCurrentRenderOutputSize(g_ren, &ow, &oh);
    float px = fminf((float)ow / W, (float)oh / H);
    if (px < 0.5f) px = 0.5f;
    if (fabsf(px - draw_scale()) < 0.001f && !remake) return;
    draw_set_scale(px);
    make_background();
}

static TaskKind parse_task(const char *s) {
    return !strcmp(s, "install") ? TASK_INSTALL : !strcmp(s, "update") ? TASK_UPDATE : !strcmp(s, "check") ? TASK_CHECK
           : !strcmp(s, "play")  ? TASK_PLAY : !strcmp(s, "dlss") ? TASK_DLSS : TASK_NONE;
}

static void nav(int n) {
    if (g_nav_n < (int)(sizeof g_nav / sizeof *g_nav)) g_nav[g_nav_n++] = n;
}

static void key(SDL_Keycode k) {
    switch (k) {
    case SDLK_UP: nav(NAV_UP); break;
    case SDLK_DOWN: nav(NAV_DOWN); break;
    case SDLK_LEFT: nav(NAV_LEFT); break;
    case SDLK_RIGHT: nav(NAV_RIGHT); break;
    case SDLK_TAB: nav((SDL_GetModState() & SDL_KMOD_SHIFT) ? NAV_UP : NAV_DOWN); break;
    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: nav(NAV_OK); break;
    case SDLK_ESCAPE: nav(NAV_BACK); break;
    case SDLK_Q: case SDLK_PAGEUP: nav(NAV_TAB_PREV); break;
    case SDLK_E: case SDLK_PAGEDOWN: nav(NAV_TAB_NEXT); break;
    case SDLK_BACKSPACE: g_digit = -1; break;
    default:
        if (k >= SDLK_0 && k <= SDLK_9) g_digit = (int)(k - SDLK_0);
        else if (k >= SDLK_KP_1 && k <= SDLK_KP_0) g_digit = k == SDLK_KP_0 ? 0 : (int)(k - SDLK_KP_1) + 1;
    }
}

static void pad_button(Uint8 b) {
    switch (b) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: nav(NAV_UP); break;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: nav(NAV_DOWN); break;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: nav(NAV_LEFT); break;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: nav(NAV_RIGHT); break;
    case SDL_GAMEPAD_BUTTON_SOUTH: nav(NAV_OK); break;
    case SDL_GAMEPAD_BUTTON_EAST: nav(NAV_BACK); break;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: nav(NAV_TAB_PREV); break;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: nav(NAV_TAB_NEXT); break;
    default: break;
    }
}

static const char *match_opt(int argc, char **argv, int *i, const char *flag) {
    const char *a = argv[*i];
    size_t fl = strlen(flag);
    if (!strcmp(a, flag) && *i + 1 < argc) return argv[++(*i)];
    if (!strncmp(a, flag, fl) && a[fl] == '=') return a + fl + 1;
    return NULL;
}

int main(int argc, char **argv) {
    int headless = 0, prepare = 0, play_direct = 0, page = PAGE_HOME, tab = 0;
    unsigned long after = 0;
    const char *cli_game = NULL, *cli_keys = NULL;
    const char *cli_updates[MAX_UPDATES];
    int cli_update_count = 0;
    TaskKind first = TASK_NONE;
    for (int i = 1, n = 0; i < argc; i++) {
        const char *v;
        if (!strcmp(argv[i], "--")) {
            for (i++; i < argc && n < 31; i++) g_game_args[n++] = argv[i];
            break;
        }
        if (!strcmp(argv[i], "--headless")) headless = 1;
        else if (!strcmp(argv[i], "--prepare")) prepare = 1;
        else if (!strcmp(argv[i], "--play")) play_direct = 1;
        else if ((v = match_opt(argc, argv, &i, "--game")) != NULL) cli_game = v;
        else if ((v = match_opt(argc, argv, &i, "--base")) != NULL) cli_game = v;
        else if ((v = match_opt(argc, argv, &i, "--update")) != NULL) {
            if (cli_update_count < MAX_UPDATES && *v) cli_updates[cli_update_count++] = v;
        } else if ((v = match_opt(argc, argv, &i, "--keys")) != NULL) cli_keys = v;
        else if (!strcmp(argv[i], "--do") && i + 1 < argc) first = parse_task(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc) g_shot = argv[++i];
        else if (!strcmp(argv[i], "--shot-after") && i + 1 < argc) g_shot_at = (Uint64)atoll(argv[++i]);
        else if (!strcmp(argv[i], "--settings")) page = PAGE_SETTINGS, tab = 5;
        else if (!strcmp(argv[i], "--preview-install")) {
            g_preview = 1;
            if (i + 1 < argc && argv[i + 1][0] >= '1' && argv[i + 1][0] <= '9') g_preview = atoi(argv[++i]);
        }
        else if (!strcmp(argv[i], "--page") && i + 1 < argc) {
            const char *p = argv[++i];
            page = !strcmp(p, "files") ? PAGE_FILES : !strcmp(p, "settings") ? PAGE_SETTINGS : PAGE_HOME;
        } else if (!strcmp(argv[i], "--tab") && i + 1 < argc) tab = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--after") && i + 1 < argc) after = strtoul(argv[++i], NULL, 10);
    }
    // Started by relaunch: let the launcher that started us end first, so its log and files are free.
    int after_rc = after ? plat_wait_pid(after, 15000) : 0;
    plat_init();
    const char *base = SDL_GetBasePath();
    str_copy(g_dir, sizeof g_dir, base ? base : ".");
    size_t n = strlen(g_dir);
    while (n > 1 && (g_dir[n - 1] == '\\' || g_dir[n - 1] == '/')) g_dir[--n] = 0;
    path_join(g_settings_path, sizeof g_settings_path, g_dir, "launcher.toml");
    tasks_startup();
    if (after_rc) launcher_log("the launcher that started this one (process %lu) is still running", after);
    settings_load(&g_settings, g_settings_path);
    if (!prepare && !play_direct && !file_exists(g_settings_path)) settings_save(&g_settings, g_settings_path);
    if (g_status.restart && !headless && !prepare && !play_direct) {   // a journal replaced the launcher: the new one takes over
        relaunch();
        return 0;
    }
    g_status.restart = 0;
    if (prepare) {
        prepare_set_overrides(cli_game, cli_updates, cli_update_count, cli_keys);
        return task_prepare();
    }
    if (play_direct) return task_play_direct();
    prefs_load();
    if (headless) return first == TASK_NONE ? 2 : task_run(first) ? 1 : 0;

    // The gamepad drives the window and feeds the live Controls tab tester; audio names output devices.
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_JOYSTICK)) {
        launcher_log("SDL_Init: %s", SDL_GetError());
        return 1;
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) launcher_log("SDL audio (device names only): %s", SDL_GetError());
    pad_tester_init();
    if (!SDL_CreateWindowAndRenderer(CRAFTED_GAME_TITLE, W, H, SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN, &g_win, &g_ren)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, CRAFTED_GAME_TITLE, SDL_GetError(), NULL);
        return 1;
    }
    SDL_SetRenderLogicalPresentation(g_ren, W, H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderVSync(g_ren, 1);
    draw_init(g_ren);
    update_scale(1);
    prefs_load();
    g_ngx = plat_ngx_core();
    launcher_log("NVIDIA NGX core: %s", g_ngx ? "found, DLSS is offered" : "not found");
    g_page = page;
    if (page == PAGE_SETTINGS) set_tab(tab);
    SDL_ShowWindow(g_win);
    g_preview_t0 = SDL_GetTicks();
    if (first != TASK_NONE) task_start(first);
    if (first == TASK_NONE && !g_preview && !g_shot && !is_recomp_launcher()) task_check_auto();
    TaskKind was_running = TASK_NONE;
    float stick[2] = {0, 0};
    while (!g_quit) {
        SDL_Event e;
        if (SDL_WaitEventTimeout(&e, 33)) {
            do {
                SDL_ConvertEventToRenderCoordinates(g_ren, &e);
                pad_tester_event(&e);
                int isolate_pad = (g_page == PAGE_SETTINGS && g_tab == 3 && !g_modal.what);
                if (isolate_pad) stick[0] = stick[1] = 0.0f;
                if (e.type == SDL_EVENT_QUIT) {
                    if (!g_status.running || g_status.running == TASK_PLAY) g_quit = 1;
                    else
                        modal(MODAL_QUIT, ui_text(UI_QUIT_MODAL_TITLE), ui_text(UI_QUIT_MODAL_TEXT),
                              ui_text(UI_STOP_AND_QUIT), ui_text(UI_KEEP_GOING), NULL, 0, 1);
                } else if (e.type == SDL_EVENT_KEY_DOWN) {
                    key(e.key.key);
                } else if (e.type == SDL_EVENT_MOUSE_MOTION) {
                    g_mx = e.motion.x, g_my = e.motion.y, g_moved = 1;
                } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    g_mx = e.button.x, g_my = e.button.y, g_moved = 1;
                    if (e.button.button == SDL_BUTTON_LEFT) g_click = 1, g_mouse_held = 1;
                    if (e.button.button == SDL_BUTTON_RIGHT) g_rclick = 1;
                } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                    g_mx = e.button.x, g_my = e.button.y;
                    if (e.button.button == SDL_BUTTON_LEFT) g_mouse_held = 0, g_sb_drag = 0;
                } else if (e.type == SDL_EVENT_MOUSE_WHEEL) {
                    g_wheel_y += e.wheel.y;
                } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    if (!isolate_pad) {
                        pad_button(e.gbutton.button);
                    } else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH &&
                               g_kb && g_focus == SIDEBAR_FOCUS + prefs_rows(3) && pad_tester_can_rumble()) {
                        nav(NAV_OK);
                    }
                } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
                           (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)) {
                    if (!isolate_pad) {
                        // The left stick as the d-pad: one move each time it is pushed past the middle.
                        int ax = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY;
                        float v = (float)e.gaxis.value / 32767.0f;
                        if (fabsf(v) > 0.6f && fabsf(stick[ax]) <= 0.6f)
                            nav(ax ? (v < 0 ? NAV_UP : NAV_DOWN) : (v < 0 ? NAV_LEFT : NAV_RIGHT));
                        stick[ax] = v;
                    }
                } else if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
                    update_scale(0);
                }
            } while (SDL_PollEvent(&e));
        }
        // Chord escape out of Controls test mode: hold LB + RB together for 700 ms (leaves single LB/RB testable).
        if (g_page == PAGE_SETTINGS && g_tab == 3 && !g_modal.what) {
            int lb = 0, rb = 0;
            pad_tester_shoulders_held(&lb, &rb);
            if (pad_escape_hold_update(&g_pad_escape, lb, rb, SDL_GetTicks(), 700)) {
                g_kb = 1;
                set_tab(g_tab + 1);
            }
        } else {
            pad_escape_hold_reset(&g_pad_escape);
        }
        // The game or a task ended: settings.ini may have changed under the Settings page.
        if (was_running && !g_status.running) prefs_load();
        was_running = g_status.running;
        if (g_status.restart && !g_status.running) {
            task_wait();
            frame();
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, CRAFTED_GAME_TITLE, g_status.notice, g_win);
            relaunch();
            g_quit = 1;
        }
        frame();
    }
    // A running build ends with us (the job); the game keeps running.
    pad_tester_shutdown();
    SDL_DestroyRenderer(g_ren);
    SDL_DestroyWindow(g_win);
    SDL_Quit();
    return 0;
}
