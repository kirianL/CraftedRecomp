// Live SDL3 physical gamepad visualizer & universal raw joystick tester for the launcher's Controls settings tab.
// Pure math/selection helpers live inline here so tests/launcher/prefs_test.c can verify them without extra link units.
#pragma once
#include "pad_shell_layout.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef enum {
    PAD_STYLE_NINTENDO,
    PAD_STYLE_XBOX,
    PAD_STYLE_PLAYSTATION,
    PAD_STYLE_GENERIC,
} PadGlyphStyle;

typedef struct {
    float x, y;
    float mag;
    int active;
} PadStickOut;

static inline PadStickOut pad_apply_deadzone(float rx, float ry, float dz_frac) {
    if (dz_frac < 0.0f) dz_frac = 0.0f;
    if (dz_frac > 0.9f) dz_frac = 0.9f;
    float raw = sqrtf(rx * rx + ry * ry);
    if (raw <= dz_frac || raw < 1e-6f) return (PadStickOut){0.0f, 0.0f, 0.0f, 0};
    float mag = (raw - dz_frac) / (1.0f - dz_frac);
    if (mag > 1.0f) mag = 1.0f;
    float ux = rx / raw, uy = ry / raw;
    return (PadStickOut){ux * mag, uy * mag, mag, 1};
}

static inline PadStickOut pad_apply_right_invert(PadStickOut s, int inv_x, int inv_y) {
    if (inv_x) s.x = -s.x;
    if (inv_y) s.y = -s.y;
    return s;
}

static inline PadGlyphStyle pad_resolve_glyph_style(const char *cfg_glyphs, SDL_GamepadType sdl_type) {
    if (cfg_glyphs && *cfg_glyphs && strcmp(cfg_glyphs, "auto") != 0) {
        if (!strcmp(cfg_glyphs, "switch") || !strcmp(cfg_glyphs, "nintendo")) return PAD_STYLE_NINTENDO;
        if (!strcmp(cfg_glyphs, "dualsense") || !strcmp(cfg_glyphs, "playstation")) return PAD_STYLE_PLAYSTATION;
        if (!strcmp(cfg_glyphs, "xbox") || !strcmp(cfg_glyphs, "steamdeck") || !strcmp(cfg_glyphs, "legiongo"))
            return PAD_STYLE_XBOX;
        return PAD_STYLE_GENERIC;
    }
    switch (sdl_type) {
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_GAMECUBE:
        return PAD_STYLE_NINTENDO;
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
        return PAD_STYLE_PLAYSTATION;
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE:
    case SDL_GAMEPAD_TYPE_STEAM:
        return PAD_STYLE_XBOX;
    default:
        return PAD_STYLE_GENERIC;
    }
}

static inline PadShellKind pad_resolve_shell_kind(const char *cfg_glyphs, SDL_GamepadType sdl_type) {
    PadGlyphStyle st = pad_resolve_glyph_style(cfg_glyphs, sdl_type);
    if (st == PAD_STYLE_NINTENDO) return PAD_SHELL_NINTENDO;
    if (st == PAD_STYLE_PLAYSTATION) return PAD_SHELL_PLAYSTATION;
    return PAD_SHELL_XBOX;
}

static inline int pad_select_index(int count, int slot_pref, int last_touched) {
    if (count <= 0) return -1;
    if (slot_pref >= 1 && slot_pref <= count) return slot_pref - 1;
    if (last_touched >= 0 && last_touched < count) return last_touched;
    return 0;
}

static inline int pad_rumble_strength(int rumble_pct, uint16_t *low, uint16_t *high) {
    if (rumble_pct <= 0) {
        if (low) *low = 0;
        if (high) *high = 0;
        return 0;
    }
    int p = rumble_pct > 150 ? 150 : rumble_pct;
    uint16_t lo = (uint16_t)((65535u * (unsigned)p + 75u) / 150u);
    uint16_t hi = (uint16_t)((52428u * (unsigned)p + 75u) / 150u);
    if (low) *low = lo;
    if (high) *high = hi;
    return 1;
}

static inline int pad_flag_on(const char *v) {
    if (!v || !*v) return 0;
    if (!SDL_strcasecmp(v, "0") || !SDL_strcasecmp(v, "off") || !SDL_strcasecmp(v, "false") || !SDL_strcasecmp(v, "no"))
        return 0;
    return 1;
}

typedef struct {
    int active;
    uint64_t start_ms;
    int fired;
} PadEscapeHold;

static inline void pad_escape_hold_reset(PadEscapeHold *st) {
    if (!st) return;
    st->active = 0;
    st->start_ms = 0;
    st->fired = 0;
}

// Returns 1 exactly once when both LB and RB stay held together for >= hold_ms.
static inline int pad_escape_hold_update(PadEscapeHold *st, int lb, int rb, uint64_t now_ms, uint64_t hold_ms) {
    if (!st) return 0;
    if (lb && rb) {
        if (!st->active) {
            st->active = 1;
            st->start_ms = now_ms;
            st->fired = 0;
            return 0;
        }
        if (!st->fired && now_ms >= st->start_ms && now_ms - st->start_ms >= hold_ms) {
            st->fired = 1;
            return 1;
        }
        return 0;
    }
    pad_escape_hold_reset(st);
    return 0;
}

static inline SDL_FRect pad_rumble_button_rect(float area_x, float area_y, float area_w, float area_h, float btn_w) {
    float foot_cy = area_y + area_h - 24.0f;
    return (SDL_FRect){area_x + area_w - 14.0f - btn_w, foot_cy - 14.0f, btn_w, 28.0f};
}

void pad_tester_init(void);
void pad_tester_event(const SDL_Event *e);
void pad_tester_shutdown(void);
int pad_tester_shoulders_held(int *lb_out, int *rb_out);
int pad_tester_can_rumble(void);
void pad_tester_draw(SDL_FRect area, float mx, float my, int click, int *pointer_out,
                     int focused, int activate, int kb, int *consumed_activate, SDL_FRect *out_rumble_rect);
