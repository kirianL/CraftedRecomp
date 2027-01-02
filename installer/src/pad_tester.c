// Live SDL3 physical gamepad visualizer & universal raw joystick tester (launcher.h, pad_tester.h).
#include "pad_tester.h"
#include "launcher.h"
#include "locale.h"

#include <stdio.h>
#include <stdlib.h>

#define PAD_MAX 8

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
static const unsigned char pad_shell_nintendo_png[] = {
#embed "../assets/pad_shell_nintendo.png"
};
static const unsigned char pad_shell_xbox_png[] = {
#embed "../assets/pad_shell_xbox.png"
};
static const unsigned char pad_shell_playstation_png[] = {
#embed "../assets/pad_shell_playstation.png"
};
#pragma clang diagnostic pop

typedef struct {
    SDL_JoystickID id;
    int is_gamepad;
    SDL_Gamepad *gp;
    SDL_Joystick *joy;
    char name[96];
    SDL_GamepadType type;
    int has_rumble;
} PadDevice;

static PadDevice g_pads[PAD_MAX];
static int g_pad_n;
static int g_last_touched;
static Uint64 g_rumble_until;
static SDL_Texture *g_shells[PAD_SHELL_COUNT];

static SDL_Texture *pad_shell_tex(PadShellKind kind) {
    if (kind < 0 || kind >= PAD_SHELL_COUNT) kind = PAD_SHELL_XBOX;
    if (!g_shells[kind]) {
        const void *src = kind == PAD_SHELL_NINTENDO ? pad_shell_nintendo_png
                        : kind == PAD_SHELL_PLAYSTATION ? pad_shell_playstation_png
                        : pad_shell_xbox_png;
        size_t len = kind == PAD_SHELL_NINTENDO ? sizeof pad_shell_nintendo_png
                   : kind == PAD_SHELL_PLAYSTATION ? sizeof pad_shell_playstation_png
                   : sizeof pad_shell_xbox_png;
        g_shells[kind] = draw_load_png_mem(src, len);
    }
    return g_shells[kind];
}

static int pad_find(SDL_JoystickID id) {
    for (int i = 0; i < g_pad_n; i++)
        if (g_pads[i].id == id) return i;
    return -1;
}

static void pad_close_slot(int i) {
    if (g_pads[i].gp) SDL_CloseGamepad(g_pads[i].gp);
    else if (g_pads[i].joy) SDL_CloseJoystick(g_pads[i].joy);
    memset(&g_pads[i], 0, sizeof g_pads[i]);
}

static void pad_remove_id(SDL_JoystickID id) {
    int idx = pad_find(id);
    if (idx < 0) return;
    pad_close_slot(idx);
    for (int i = idx; i < g_pad_n - 1; i++) g_pads[i] = g_pads[i + 1];
    g_pad_n--;
    if (g_last_touched == idx) g_last_touched = 0;
    else if (g_last_touched > idx) g_last_touched--;
    if (g_last_touched >= g_pad_n) g_last_touched = g_pad_n > 0 ? g_pad_n - 1 : 0;
}

static void pad_add_or_upgrade(SDL_JoystickID id) {
    int idx = pad_find(id);
    int is_gp = SDL_IsGamepad(id);
    if (idx >= 0) {
        if (g_pads[idx].is_gamepad || !is_gp) return;
        pad_close_slot(idx);
    } else {
        if (g_pad_n >= PAD_MAX) return;
        idx = g_pad_n++;
        memset(&g_pads[idx], 0, sizeof g_pads[idx]);
    }
    PadDevice *d = &g_pads[idx];
    d->id = id;
    if (is_gp) {
        d->gp = SDL_OpenGamepad(id);
        if (!d->gp) {
            if (idx == g_pad_n - 1) g_pad_n--;
            return;
        }
        d->is_gamepad = 1;
        d->type = SDL_GetGamepadType(d->gp);
        const char *nm = SDL_GetGamepadName(d->gp);
        str_copy(d->name, sizeof d->name, nm && *nm ? nm : "Gamepad");
        SDL_PropertiesID props = SDL_GetGamepadProperties(d->gp);
        d->has_rumble = props ? SDL_GetBooleanProperty(props, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, true) : 1;
    } else {
        d->joy = SDL_OpenJoystick(id);
        if (!d->joy) {
            if (idx == g_pad_n - 1) g_pad_n--;
            return;
        }
        d->is_gamepad = 0;
        d->type = SDL_GAMEPAD_TYPE_UNKNOWN;
        const char *nm = SDL_GetJoystickName(d->joy);
        str_copy(d->name, sizeof d->name, nm && *nm ? nm : "HID Controller");
        SDL_PropertiesID props = SDL_GetJoystickProperties(d->joy);
        d->has_rumble = props ? SDL_GetBooleanProperty(props, SDL_PROP_JOYSTICK_CAP_RUMBLE_BOOLEAN, false) : 0;
    }
}

void pad_tester_init(void) {
    pad_tester_shutdown();
    int n = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&n);
    if (ids) {
        for (int i = 0; i < n; i++) pad_add_or_upgrade(ids[i]);
        SDL_free(ids);
    }
}

void pad_tester_shutdown(void) {
    for (int i = 0; i < g_pad_n; i++) pad_close_slot(i);
    for (int i = 0; i < PAD_SHELL_COUNT; i++) {
        if (g_shells[i]) SDL_DestroyTexture(g_shells[i]);
        g_shells[i] = NULL;
    }
    g_pad_n = 0;
    g_last_touched = 0;
    g_rumble_until = 0;
}

void pad_tester_event(const SDL_Event *e) {
    if (!e) return;
    switch (e->type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        pad_add_or_upgrade(e->gdevice.which);
        break;
    case SDL_EVENT_JOYSTICK_ADDED:
        pad_add_or_upgrade(e->jdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        pad_remove_id(e->gdevice.which);
        break;
    case SDL_EVENT_JOYSTICK_REMOVED:
        pad_remove_id(e->jdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
        int i = pad_find(e->gbutton.which);
        if (i >= 0) g_last_touched = i;
        break;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (e->gaxis.value > 6000 || e->gaxis.value < -6000) {
            int i = pad_find(e->gaxis.which);
            if (i >= 0) g_last_touched = i;
        }
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN: {
        int i = pad_find(e->jbutton.which);
        if (i >= 0) g_last_touched = i;
        break;
    }
    case SDL_EVENT_JOYSTICK_HAT_MOTION:
        if (e->jhat.value != SDL_HAT_CENTERED) {
            int i = pad_find(e->jhat.which);
            if (i >= 0) g_last_touched = i;
        }
        break;
    case SDL_EVENT_JOYSTICK_AXIS_MOTION:
        if (e->jaxis.value > 8000 || e->jaxis.value < -8000) {
            int i = pad_find(e->jaxis.which);
            if (i >= 0) g_last_touched = i;
        }
        break;
    default:
        break;
    }
}

static SDL_Color pc_a(SDL_Color c, int a) { return (SDL_Color){c.r, c.g, c.b, (Uint8)a}; }

static float read_axis_norm(SDL_Gamepad *gp, SDL_GamepadAxis ax) {
    if (!gp) return 0.0f;
    float v = (float)SDL_GetGamepadAxis(gp, ax) / 32767.0f;
    return v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v;
}

static void draw_face_glyph(float cx, float cy, float r, PadGlyphStyle style, int pos, int pressed, int dim) {
    // pos: 0 = North, 1 = South, 2 = West, 3 = East
    static const SDL_Color c_leaf = {110, 231, 130, 255};
    static const SDL_Color c_dark = {14, 34, 20, 255};
    static const SDL_Color c_text = {236, 242, 248, 255};
    int bg_a = dim ? 90 : pressed ? 245 : 210;
    SDL_Color fill = pressed ? c_leaf : pc_a((SDL_Color){42, 52, 70, 255}, bg_a);
    SDL_Color rim = pressed ? c_leaf : (SDL_Color){255, 255, 255, (Uint8)(dim ? 36 : 70)};
    draw_circle(cx, cy, r, fill);
    draw_circle_line(cx, cy, r, 1.2f, rim);

    if (style == PAD_STYLE_PLAYSTATION) {
        SDL_Color ink = pressed ? c_dark :
                        pos == 0 ? pc_a((SDL_Color){92, 224, 170, 255}, dim ? 120 : 240) :
                        pos == 1 ? pc_a((SDL_Color){106, 176, 255, 255}, dim ? 120 : 240) :
                        pos == 2 ? pc_a((SDL_Color){244, 143, 177, 255}, dim ? 120 : 240) :
                                   pc_a((SDL_Color){255, 118, 112, 255}, dim ? 120 : 240);
        float g = r * 0.44f;
        if (pos == 0) {   // Triangle
            draw_line(cx, cy - g, cx - g, cy + g * 0.8f, 1.8f, ink);
            draw_line(cx - g, cy + g * 0.8f, cx + g, cy + g * 0.8f, 1.8f, ink);
            draw_line(cx + g, cy + g * 0.8f, cx, cy - g, 1.8f, ink);
        } else if (pos == 1) {   // Cross
            draw_line(cx - g, cy - g, cx + g, cy + g, 1.8f, ink);
            draw_line(cx + g, cy - g, cx - g, cy + g, 1.8f, ink);
        } else if (pos == 2) {   // Square
            draw_rrect_line((SDL_FRect){cx - g, cy - g, g * 2.0f, g * 2.0f}, 1.5f, 1.8f, ink);
        } else {   // Circle
            draw_circle_line(cx, cy, g, 1.8f, ink);
        }
        return;
    }

    static const char *const nin_lbl[4] = {"X", "B", "Y", "A"};
    static const char *const xbx_lbl[4] = {"Y", "A", "X", "B"};
    const char *lbl = style == PAD_STYLE_NINTENDO ? nin_lbl[pos] : xbx_lbl[pos];
    SDL_Color ink = pressed ? c_dark : pc_a(c_text, dim ? 120 : 245);
    if (!pressed && style == PAD_STYLE_XBOX) {
        static const SDL_Color xbx_col[4] = {
            {255, 206, 86, 255},    // Y (amber)
            {110, 231, 130, 255},   // A (green)
            {106, 176, 255, 255},   // X (blue)
            {255, 118, 112, 255},   // B (red)
        };
        ink = pc_a(xbx_col[pos], dim ? 120 : 245);
    }
    text_center(cx, cy, fmaxf(9.0f, r * 1.12f), ink, lbl);
}

static void draw_stick_well(float cx, float cy, float r, float raw_x, float raw_y, float dz_frac, int inv_x, int inv_y,
                            int clicked, int connected) {
    static const SDL_Color c_leaf = {110, 231, 130, 255};
    static const SDL_Color c_gold = {255, 194, 62, 255};
    static const SDL_Color c_amber = {255, 196, 92, 255};

    // Subtle well ring + L3/R3 press halo (shell PNG provides the recessed cavity underneath).
    draw_circle_line(cx, cy, r, clicked ? 2.4f : 1.1f,
                     clicked ? c_gold : (SDL_Color){255, 255, 255, (Uint8)(connected ? 42 : 24)});

    // Subtle crosshair ticks
    draw_line(cx - r + 3.0f, cy, cx + r - 3.0f, cy, 1.0f, (SDL_Color){255, 255, 255, 22});
    draw_line(cx, cy - r + 3.0f, cx, cy + r - 3.0f, 1.0f, (SDL_Color){255, 255, 255, 22});

    // Live inner deadzone ring synced directly to settings (always visible so users can preview changes live).
    float dz_r = r * dz_frac;
    if (dz_r > 1.5f) {
        draw_circle(cx, cy, dz_r, pc_a(c_amber, connected ? 44 : 28));
        draw_circle_line(cx, cy, dz_r, 1.5f, pc_a(c_amber, connected ? 235 : 170));
    }

    float cap_r = fmaxf(4.5f, r * 0.34f);
    if (!connected) {
        draw_circle(cx, cy, cap_r, (SDL_Color){42, 52, 70, 140});
        draw_circle_line(cx, cy, cap_r, 1.0f, (SDL_Color){255, 255, 255, 42});
        return;
    }

    float travel = r - cap_r * 0.55f;
    float px_raw = raw_x, py_raw = raw_y;
    float raw_mag = sqrtf(px_raw * px_raw + py_raw * py_raw);
    if (raw_mag > 1.0f) px_raw /= raw_mag, py_raw /= raw_mag;

    PadStickOut out = pad_apply_deadzone(px_raw, py_raw, dz_frac);
    int inverted = inv_x || inv_y;
    PadStickOut shown = inverted ? pad_apply_right_invert(out, inv_x, inv_y) : out;

    if (out.active) {
        if (inverted) {
            draw_circle(cx + px_raw * travel, cy + py_raw * travel, 3.0f, (SDL_Color){148, 163, 184, 130});
        }
        float sx = cx + shown.x * travel;
        float sy = cy + shown.y * travel;
        draw_line(cx, cy, sx, sy, 2.0f, pc_a(c_leaf, 195));
        draw_circle(sx, sy, cap_r, c_leaf);
        draw_circle_line(sx, sy, cap_r, 1.2f, (SDL_Color){14, 34, 20, 220});
    } else {
        float sx = cx + px_raw * travel;
        float sy = cy + py_raw * travel;
        SDL_Color cap_col = raw_mag > 0.04f ? pc_a(c_amber, 235) : (SDL_Color){68, 82, 108, 220};
        draw_circle(sx, sy, cap_r * 0.82f, cap_col);
        draw_circle_line(sx, sy, cap_r * 0.82f, 1.1f, (SDL_Color){255, 255, 255, 90});
    }
}

static void draw_gamepad_silhouette(SDL_FRect body, const PadDevice *dev, PadGlyphStyle style, PadShellKind shell,
                                    float dz_l, float dz_r, int inv_x, int inv_y) {
    static const SDL_Color c_leaf = {110, 231, 130, 255};
    static const SDL_Color c_gold = {255, 194, 62, 255};
    static const SDL_Color c_cyan = {106, 205, 255, 255};
    static const SDL_Color c_dim = {203, 213, 225, 255};
    int conn = dev && dev->gp;
    SDL_Gamepad *gp = conn ? dev->gp : NULL;

    // Fit aspect-locked shell rect cleanly inside body (leave room below for empty hint when disconnected).
    float avail_w = body.w - 16.0f;
    float avail_h = body.h - (conn ? 8.0f : 34.0f);
    float sw = avail_w;
    float sh = sw / PAD_SHELL_ASPECT;
    if (sh > avail_h) {
        sh = avail_h;
        sw = sh * PAD_SHELL_ASPECT;
    }
    SDL_FRect sr = {
        body.x + (body.w - sw) * 0.5f,
        body.y + (avail_h - sh) * 0.5f + (conn ? 4.0f : 2.0f),
        sw, sh,
    };

    SDL_Texture *tex = pad_shell_tex(shell);
    if (tex) draw_texture(tex, sr, conn ? 255 : 132);

    const PadShellLayout *L = &PAD_SHELL_LAYOUTS[shell];
    const char *tl = style == PAD_STYLE_NINTENDO ? "ZL" : style == PAD_STYLE_PLAYSTATION ? "L2" : "LT";
    const char *tr = style == PAD_STYLE_NINTENDO ? "ZR" : style == PAD_STYLE_PLAYSTATION ? "R2" : "RT";
    const char *bl = style == PAD_STYLE_NINTENDO ? "L" : style == PAD_STYLE_PLAYSTATION ? "L1" : "LB";
    const char *br = style == PAD_STYLE_NINTENDO ? "R" : style == PAD_STYLE_PLAYSTATION ? "R1" : "RB";

    // Analog triggers (clean pressure fill bars aligned directly above shell triggers)
    float lt = read_axis_norm(gp, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    float rt = read_axis_norm(gp, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    if (lt < 0.0f) lt = 0.0f;
    if (rt < 0.0f) rt = 0.0f;
    SDL_FRect ltr = {sr.x + (L->lt_x - L->lt_w * 0.5f) * sr.w, sr.y + (L->lt_y - L->lt_h * 0.5f) * sr.h,
                     L->lt_w * sr.w, fmaxf(11.0f, L->lt_h * sr.h)};
    SDL_FRect rtr = {sr.x + (L->rt_x - L->rt_w * 0.5f) * sr.w, sr.y + (L->rt_y - L->rt_h * 0.5f) * sr.h,
                     L->rt_w * sr.w, fmaxf(11.0f, L->rt_h * sr.h)};
    draw_rrect(ltr, ltr.h * 0.5f, (SDL_Color){10, 14, 22, (Uint8)(conn ? 215 : 135)});
    draw_rrect(rtr, rtr.h * 0.5f, (SDL_Color){10, 14, 22, (Uint8)(conn ? 215 : 135)});
    if (lt > 0.02f) draw_rrect((SDL_FRect){ltr.x, ltr.y, fmaxf(ltr.w * lt, ltr.h), ltr.h}, ltr.h * 0.5f, c_leaf);
    if (rt > 0.02f) {
        float rw = fmaxf(rtr.w * rt, rtr.h);
        draw_rrect((SDL_FRect){rtr.x + rtr.w - rw, rtr.y, rw, rtr.h}, rtr.h * 0.5f, c_leaf);
    }
    draw_rrect_line(ltr, ltr.h * 0.5f, 1.0f, (SDL_Color){255, 255, 255, (Uint8)(conn ? 54 : 26)});
    draw_rrect_line(rtr, rtr.h * 0.5f, 1.0f, (SDL_Color){255, 255, 255, (Uint8)(conn ? 54 : 26)});
    text_right(ltr.x - 6.0f, ltr.y + ltr.h * 0.5f, 10.0f, pc_a(c_dim, conn ? 230 : 125), tl);
    text_draw(rtr.x + rtr.w + 6.0f, text_base(rtr.y + rtr.h * 0.5f, 10.0f), 10.0f, pc_a(c_dim, conn ? 230 : 125), tr);

    // Bumpers (aligned with shell shoulder contours)
    int lb_on = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    int rb_on = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    SDL_FRect lbr = {sr.x + (L->lb_x - L->lb_w * 0.5f) * sr.w, sr.y + (L->lb_y - L->lb_h * 0.5f) * sr.h,
                     L->lb_w * sr.w, fmaxf(13.0f, L->lb_h * sr.h)};
    SDL_FRect rbr = {sr.x + (L->rb_x - L->rb_w * 0.5f) * sr.w, sr.y + (L->rb_y - L->rb_h * 0.5f) * sr.h,
                     L->rb_w * sr.w, fmaxf(13.0f, L->rb_h * sr.h)};
    if (lb_on) draw_rrect(lbr, lbr.h * 0.5f, c_leaf);
    if (rb_on) draw_rrect(rbr, rbr.h * 0.5f, c_leaf);
    draw_rrect_line(lbr, lbr.h * 0.5f, 1.0f, (SDL_Color){255, 255, 255, (Uint8)(lb_on ? 210 : conn ? 48 : 22)});
    draw_rrect_line(rbr, rbr.h * 0.5f, 1.0f, (SDL_Color){255, 255, 255, (Uint8)(rb_on ? 210 : conn ? 48 : 22)});
    text_center(lbr.x + lbr.w * 0.5f, lbr.y + lbr.h * 0.5f, 9.5f,
                lb_on ? (SDL_Color){14, 34, 20, 255} : pc_a(c_dim, conn ? 230 : 125), bl);
    text_center(rbr.x + rbr.w * 0.5f, rbr.y + rbr.h * 0.5f, 9.5f,
                rb_on ? (SDL_Color){14, 34, 20, 255} : pc_a(c_dim, conn ? 230 : 125), br);

    // PlayStation Touchpad live click + multi-touch finger dot overlay
    if (L->touch_w > 0.0f && L->touch_h > 0.0f) {
        SDL_FRect tpr = {sr.x + L->touch_x * sr.w, sr.y + L->touch_y * sr.h, L->touch_w * sr.w, L->touch_h * sr.h};
        int tp_click = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_TOUCHPAD);
        if (tp_click) {
            draw_rrect(tpr, 6.0f, pc_a(c_leaf, 95));
            draw_rrect_line(tpr, 6.0f, 1.6f, c_leaf);
        }
        if (gp && SDL_GetNumGamepadTouchpads(gp) > 0) {
            int nf = SDL_GetNumGamepadTouchpadFingers(gp, 0);
            if (nf > 4) nf = 4;
            for (int f = 0; f < nf; f++) {
                bool down = false;
                float fx = 0.0f, fy = 0.0f, pressure = 0.0f;
                if (SDL_GetGamepadTouchpadFinger(gp, 0, f, &down, &fx, &fy, &pressure) && down) {
                    float px = tpr.x + fx * tpr.w;
                    float py = tpr.y + fy * tpr.h;
                    draw_circle(px, py, 4.5f, c_cyan);
                    draw_circle_line(px, py, 6.5f, 1.2f, pc_a(c_cyan, 160));
                }
            }
        }
    }

    // Center Back / Start / Guide buttons
    int back_on = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_BACK);
    int start_on = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_START);
    int guide_on = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_GUIDE);
    float bkx = sr.x + L->back_x * sr.w, bky = sr.y + L->back_y * sr.h;
    float stx = sr.x + L->start_x * sr.w, sty = sr.y + L->start_y * sr.h;
    float gdx = sr.x + L->guide_x * sr.w, gdy = sr.y + L->guide_y * sr.h;
    if (shell == PAD_SHELL_PLAYSTATION) {
        SDL_FRect bkr = {bkx - 3.5f, bky - 6.5f, 7.0f, 13.0f};
        SDL_FRect str = {stx - 3.5f, sty - 6.5f, 7.0f, 13.0f};
        draw_rrect(bkr, 3.5f, back_on ? c_gold : (SDL_Color){255, 255, 255, (Uint8)(conn ? 40 : 20)});
        draw_rrect(str, 3.5f, start_on ? c_gold : (SDL_Color){255, 255, 255, (Uint8)(conn ? 40 : 20)});
    } else {
        float cr = fmaxf(5.5f, sr.h * 0.024f);
        draw_circle(bkx, bky, cr, back_on ? c_gold : (SDL_Color){56, 68, 88, (Uint8)(conn ? 200 : 110)});
        draw_circle(stx, sty, cr, start_on ? c_gold : (SDL_Color){56, 68, 88, (Uint8)(conn ? 200 : 110)});
        if (shell == PAD_SHELL_NINTENDO) {
            text_center(bkx, bky, 9.0f, back_on ? (SDL_Color){16, 20, 28, 255} : pc_a(c_dim, conn ? 225 : 115), "-");
            text_center(stx, sty, 9.0f, start_on ? (SDL_Color){16, 20, 28, 255} : pc_a(c_dim, conn ? 225 : 115), "+");
        }
    }
    if (guide_on) {
        float gr = fmaxf(7.5f, sr.h * 0.032f);
        draw_circle(gdx, gdy, gr, pc_a(c_gold, 210));
        draw_circle_line(gdx, gdy, gr + 2.0f, 1.5f, c_gold);
    }

    // 4-way D-Pad directional segment highlights (aligned to shell D-Pad)
    float dpx = sr.x + L->dpad_x * sr.w, dpy = sr.y + L->dpad_y * sr.h;
    float dpr = L->dpad_r * sr.h;
    int du = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_DPAD_UP);
    int dd = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    int dl = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    int dr = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    float arm_w = dpr * 0.52f, arm_l = dpr * 0.62f, gap = dpr * 0.30f;
    if (du) draw_rrect((SDL_FRect){dpx - arm_w * 0.5f, dpy - gap - arm_l, arm_w, arm_l}, 2.5f, c_leaf);
    if (dd) draw_rrect((SDL_FRect){dpx - arm_w * 0.5f, dpy + gap, arm_w, arm_l}, 2.5f, c_leaf);
    if (dl) draw_rrect((SDL_FRect){dpx - gap - arm_l, dpy - arm_w * 0.5f, arm_l, arm_w}, 2.5f, c_leaf);
    if (dr) draw_rrect((SDL_FRect){dpx + gap, dpy - arm_w * 0.5f, arm_l, arm_w}, 2.5f, c_leaf);

    // Face button diamond (aligned to shell face bezels)
    float fx = sr.x + L->face_x * sr.w, fy = sr.y + L->face_y * sr.h;
    float fo = L->face_off * sr.h, fr = L->face_r * sr.h;
    int bn = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_NORTH);
    int bs = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_SOUTH);
    int bw = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_WEST);
    int be = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_EAST);
    draw_face_glyph(fx, fy - fo, fr, style, 0, bn, !conn);
    draw_face_glyph(fx, fy + fo, fr, style, 1, bs, !conn);
    draw_face_glyph(fx - fo, fy, fr, style, 2, bw, !conn);
    draw_face_glyph(fx + fo, fy, fr, style, 3, be, !conn);

    // Left & Right analog sticks with live deadzone rings (aligned to shell stick wells)
    float lx_raw = read_axis_norm(gp, SDL_GAMEPAD_AXIS_LEFTX);
    float ly_raw = read_axis_norm(gp, SDL_GAMEPAD_AXIS_LEFTY);
    float rx_raw = read_axis_norm(gp, SDL_GAMEPAD_AXIS_RIGHTX);
    float ry_raw = read_axis_norm(gp, SDL_GAMEPAD_AXIS_RIGHTY);
    int l3 = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_LEFT_STICK);
    int r3 = gp && SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
    draw_stick_well(sr.x + L->ls_x * sr.w, sr.y + L->ls_y * sr.h, L->ls_r * sr.h, lx_raw, ly_raw, dz_l, 0, 0, l3, conn);
    draw_stick_well(sr.x + L->rs_x * sr.w, sr.y + L->rs_y * sr.h, L->rs_r * sr.h, rx_raw, ry_raw, dz_r, inv_x, inv_y, r3, conn);
}

static void draw_raw_joystick(SDL_FRect body, const PadDevice *dev) {
    static const SDL_Color c_leaf = {110, 231, 130, 255};
    static const SDL_Color c_dim = {203, 213, 225, 255};
    static const SDL_Color c_faint = {148, 163, 184, 255};
    SDL_Joystick *joy = dev->joy;
    if (!joy) return;

    int na = SDL_GetNumJoystickAxes(joy);
    if (na > 8) na = 8;
    int nb = SDL_GetNumJoystickButtons(joy);
    if (nb > 24) nb = 24;
    int nh = SDL_GetNumJoystickHats(joy);

    float x = body.x + 16.0f, w = body.w - 32.0f, y = body.y + 4.0f;
    text_draw(x, text_base(y + 8.0f, 12.0f), 12.0f, c_dim, ui_text(UI_PAD_RAW_AXES));
    y += 20.0f;
    float col_w = (w - 14.0f) * 0.5f;
    for (int i = 0; i < na; i++) {
        int col = i & 1, row = i >> 1;
        float ax = x + (col ? col_w + 14.0f : 0.0f);
        float ay = y + (float)row * 22.0f;
        float v = (float)SDL_GetJoystickAxis(joy, i) / 32767.0f;
        if (v < -1.0f) v = -1.0f;
        if (v > 1.0f) v = 1.0f;
        char lbl[16];
        snprintf(lbl, sizeof lbl, "A%d", i);
        text_draw(ax, text_base(ay + 7.0f, 11.0f), 11.0f, c_faint, lbl);
        SDL_FRect bar = {ax + 24.0f, ay + 2.0f, col_w - 26.0f, 10.0f};
        draw_rrect(bar, 5.0f, (SDL_Color){10, 14, 22, 220});
        float mid = bar.x + bar.w * 0.5f;
        draw_line(mid, bar.y, mid, bar.y + bar.h, 1.0f, (SDL_Color){255, 255, 255, 45});
        if (fabsf(v) > 0.02f) {
            float fw = fabsf(v) * (bar.w * 0.5f);
            float fx = v < 0.0f ? mid - fw : mid;
            draw_rrect((SDL_FRect){fx, bar.y + 1.0f, fmaxf(fw, 3.0f), bar.h - 2.0f}, 4.0f, c_leaf);
        }
    }
    int axis_rows = (na + 1) / 2;
    y += (float)(axis_rows > 0 ? axis_rows : 1) * 22.0f + 8.0f;

    char btn_hdr[64];
    if (nh > 0) snprintf(btn_hdr, sizeof btn_hdr, "%s (H0: 0x%X)", ui_text(UI_PAD_RAW_BUTTONS), SDL_GetJoystickHat(joy, 0));
    else str_copy(btn_hdr, sizeof btn_hdr, ui_text(UI_PAD_RAW_BUTTONS));
    text_draw(x, text_base(y + 8.0f, 12.0f), 12.0f, c_dim, btn_hdr);
    y += 20.0f;
    int per_row = 8;
    float gap = 5.0f;
    float bw = (w - gap * (float)(per_row - 1)) / (float)per_row;
    float bh = 22.0f;
    for (int i = 0; i < nb; i++) {
        int r = i / per_row, c = i % per_row;
        float bx = x + (float)c * (bw + gap);
        float by = y + (float)r * (bh + gap);
        if (by + bh > body.y + body.h) break;
        int on = SDL_GetJoystickButton(joy, i);
        draw_rrect((SDL_FRect){bx, by, bw, bh}, 6.0f, on ? c_leaf : (SDL_Color){255, 255, 255, 20});
        char lbl[16];
        snprintf(lbl, sizeof lbl, "B%d", i);
        text_center(bx + bw * 0.5f, by + bh * 0.5f, 10.5f, on ? (SDL_Color){14, 34, 20, 255} : c_dim, lbl);
    }
}

int pad_tester_shoulders_held(int *lb_out, int *rb_out) {
    int lb = 0, rb = 0;
    for (int i = 0; i < g_pad_n; i++) {
        if (!g_pads[i].is_gamepad || !g_pads[i].gp) continue;
        if (SDL_GetGamepadButton(g_pads[i].gp, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) lb = 1;
        if (SDL_GetGamepadButton(g_pads[i].gp, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) rb = 1;
    }
    if (lb_out) *lb_out = lb;
    if (rb_out) *rb_out = rb;
    return lb && rb;
}

int pad_tester_can_rumble(void) {
    int slot_pref = atoi(prefs_shown_value("CRAFTED_CONTROLLER"));
    int rumble_pct = atoi(prefs_shown_value("CRAFTED_RUMBLE"));
    int idx = pad_select_index(g_pad_n, slot_pref, g_last_touched);
    if (idx < 0 || !g_pads[idx].has_rumble) return 0;
    return pad_rumble_strength(rumble_pct, NULL, NULL);
}

void pad_tester_draw(SDL_FRect area, float mx, float my, int click, int *pointer_out,
                     int focused, int activate, int kb, int *consumed_activate, SDL_FRect *out_rumble_rect) {
    static const SDL_Color c_text = {248, 250, 252, 255};
    static const SDL_Color c_dim = {203, 213, 225, 255};
    static const SDL_Color c_faint = {148, 163, 184, 255};
    static const SDL_Color c_leaf = {110, 231, 130, 255};
    static const SDL_Color c_amber = {255, 196, 92, 255};

    // Sub-card container
    draw_rrect_grad(area, 18.0f, (SDL_Color){14, 20, 30, 196}, (SDL_Color){9, 13, 21, 214});
    draw_rrect_line(area, 18.0f, 1.0f, (SDL_Color){255, 255, 255, 30});

    // Live settings (reflects staged edits before Apply!)
    int slot_pref = atoi(prefs_shown_value("CRAFTED_CONTROLLER"));
    int dz_l_pct = atoi(prefs_shown_value("CRAFTED_LEFT_DEADZONE"));
    int dz_r_pct = atoi(prefs_shown_value("CRAFTED_RIGHT_DEADZONE"));
    int inv_x = pad_flag_on(prefs_shown_value("CRAFTED_INVERT_RIGHT_X"));
    int inv_y = pad_flag_on(prefs_shown_value("CRAFTED_INVERT_RIGHT_Y"));
    int rumble_pct = atoi(prefs_shown_value("CRAFTED_RUMBLE"));
    const char *cfg_glyphs = prefs_shown_value("CRAFTED_GLYPHS");

    int idx = pad_select_index(g_pad_n, slot_pref, g_last_touched);
    const PadDevice *dev = idx >= 0 ? &g_pads[idx] : NULL;
    SDL_GamepadType dev_type = dev ? dev->type : SDL_GAMEPAD_TYPE_UNKNOWN;
    PadGlyphStyle style = pad_resolve_glyph_style(cfg_glyphs, dev_type);
    PadShellKind shell = pad_resolve_shell_kind(cfg_glyphs, dev_type);

    // Header row
    float hx = area.x + 16.0f, hw = area.w - 32.0f;
    char title_fit[128];
    const char *title_raw = dev ? dev->name : ui_text(UI_PAD_TEST_TITLE);
    text_draw(hx, text_base(area.y + 23.0f, 15.0f), 15.0f, c_text,
              text_fit(15.0f, title_raw, hw, 0, title_fit, sizeof title_fit));

    // Status + slot + generic + invert pills
    float px = hx, py = area.y + 38.0f;
    const char *st_txt = ui_text(dev ? UI_PAD_CONNECTED : UI_PAD_DISCONNECTED);
    float sw = text_width(11.0f, st_txt) + 22.0f;
    draw_rrect((SDL_FRect){px, py, sw, 19.0f}, 9.5f,
               dev ? (SDL_Color){110, 231, 130, 34} : (SDL_Color){255, 255, 255, 18});
    draw_circle(px + 9.0f, py + 9.5f, 3.0f, dev ? c_leaf : c_faint);
    text_draw(px + 16.0f, text_base(py + 9.5f, 11.0f), 11.0f, dev ? c_leaf : c_dim, st_txt);
    px += sw + 6.0f;

    char badge[64];
    if (dev && !dev->is_gamepad) {
        str_copy(badge, sizeof badge, ui_text(UI_PAD_GENERIC_BADGE));
    } else if (dev) {
        snprintf(badge, sizeof badge, ui_text(UI_PAD_SLOT_FMT), idx + 1);
    } else if (slot_pref > 0) {
        snprintf(badge, sizeof badge, ui_text(UI_PAD_SLOT_FMT), slot_pref);
    } else {
        str_copy(badge, sizeof badge, ui_text(UI_AUTO));
    }
    float bw = text_width(11.0f, badge) + 14.0f;
    if (px + bw <= area.x + area.w - 14.0f) {
        draw_rrect((SDL_FRect){px, py, bw, 19.0f}, 9.5f, (SDL_Color){255, 255, 255, 20});
        text_center(px + bw * 0.5f, py + 9.5f, 11.0f, c_dim, badge);
        px += bw + 6.0f;
    }

    if (inv_x || inv_y) {
        const char *inv_txt = ui_text(UI_PAD_INVERTED_TAG);
        float iw = text_width(11.0f, inv_txt) + 14.0f;
        if (px + iw <= area.x + area.w - 14.0f) {
            draw_rrect((SDL_FRect){px, py, iw, 19.0f}, 9.5f, (SDL_Color){255, 196, 92, 34});
            text_center(px + iw * 0.5f, py + 9.5f, 11.0f, c_amber, inv_txt);
        }
    }

    // Center content area
    SDL_FRect body = {area.x + 12.0f, area.y + 62.0f, area.w - 24.0f, area.h - 110.0f};
    if (dev && !dev->is_gamepad) {
        draw_raw_joystick(body, dev);
    } else {
        draw_gamepad_silhouette(body, dev, style, shell, (float)dz_l_pct / 100.0f, (float)dz_r_pct / 100.0f, inv_x, inv_y);
        if (!dev) {
            text_wrap(body.x + 12.0f, body.y + body.h - 22.0f, body.w - 24.0f, 12.0f, 15.0f, c_faint,
                      ui_text(UI_PAD_EMPTY_HINT), 2, 1);
        }
    }

    // Bottom readout + rumble test button
    float foot_cy = area.y + area.h - 24.0f;
    char dz_buf[80], dz_fit[80];
    snprintf(dz_buf, sizeof dz_buf, ui_text(UI_PAD_DEADZONE_FMT), dz_l_pct, dz_r_pct);

    uint16_t lo = 0, hi = 0;
    int rumble_cfg_on = pad_rumble_strength(rumble_pct, &lo, &hi);
    int can_rumble = dev && dev->has_rumble && rumble_cfg_on;
    const char *rb_lbl = !dev ? ui_text(UI_PAD_TEST_RUMBLE)
                       : !rumble_cfg_on ? ui_text(UI_PAD_RUMBLE_OFF)
                       : !dev->has_rumble ? ui_text(UI_PAD_NO_RUMBLE)
                       : ui_text(UI_PAD_TEST_RUMBLE);
    float rbw = text_width(12.0f, rb_lbl) + 26.0f;
    if (rbw < 104.0f) rbw = 104.0f;
    if (rbw > 176.0f) rbw = 176.0f;
    SDL_FRect rb = pad_rumble_button_rect(area.x, area.y, area.w, area.h, rbw);
    if (out_rumble_rect) *out_rumble_rect = rb;
    int hover = can_rumble && mx >= rb.x && mx < rb.x + rb.w && my >= rb.y && my < rb.y + rb.h;
    int pulsing = can_rumble && SDL_GetTicks() < g_rumble_until;
    if (hover && pointer_out) *pointer_out = 1;
    if (focused && kb && can_rumble) {
        draw_rrect_line((SDL_FRect){rb.x - 4.0f, rb.y - 4.0f, rb.w + 8.0f, rb.h + 8.0f},
                        18.0f, 2.5f, (SDL_Color){255, 194, 62, 255});
    }
    draw_rrect(rb, 14.0f,
               !can_rumble ? (SDL_Color){255, 255, 255, 14}
               : pulsing ? (SDL_Color){110, 231, 130, 80}
               : hover ? (SDL_Color){255, 255, 255, 42}
               : (SDL_Color){255, 255, 255, 24});
    draw_rrect_line(rb, 14.0f, 1.0f,
                    pulsing ? c_leaf : (SDL_Color){255, 255, 255, (Uint8)(can_rumble ? (hover ? 82 : 44) : 18)});
    char rbfit[64];
    text_center(rb.x + rb.w * 0.5f, rb.y + rb.h * 0.5f, 12.0f,
                !can_rumble ? pc_a(c_faint, 165) : pulsing ? c_leaf : c_text,
                text_fit(12.0f, rb_lbl, rb.w - 16.0f, 0, rbfit, sizeof rbfit));
    int pressed = (hover && click) || (focused && activate);
    if (pressed && can_rumble) {
        if (focused && activate && consumed_activate) *consumed_activate = 1;
        int ok = dev->is_gamepad ? SDL_RumbleGamepad(dev->gp, lo, hi, 320)
                                 : SDL_RumbleJoystick(dev->joy, lo, hi, 320);
        if (ok) g_rumble_until = SDL_GetTicks() + 340;
    }

    float dz_max_w = rb.x - hx - 10.0f;
    if (dz_max_w > 40.0f) {
        text_draw(hx, text_base(foot_cy, 12.0f), 12.0f, c_dim,
                  text_fit(12.0f, dz_buf, dz_max_w, 0, dz_fit, sizeof dz_fit));
    }
}
