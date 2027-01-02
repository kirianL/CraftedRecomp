// Host input for up to four local players: SDL3 gamepads, the keyboard and an input script, merged into Switch npad
// states (input.h). ov_hid.c reads them in its GetNpadState overrides, on the game's threads. Player 1 keeps the
// original 1P behavior and API.
//
// The gamepads and the keyboard come from the window's SDL events (gfx_window_sdl.c, window thread), which store them
// in per-player atomics; input_player_read and input_poll read those from any thread, so the window thread never
// waits on the game and the reverse. Up to four SDL gamepads are open, in SDL's order with CRAFTED_CONTROLLER
// preferred for player 1; the first is P1, the second P2, the third P3 and the fourth P4. When one goes the
// remaining pads are assigned again (hot-plug and disconnect), and a disconnected pad cannot leave a held axis behind.
//
// CRAFTED_P2_INPUT chooses how the keyboard and a second gamepad are used. auto (default) gives P2 the second SDL
// gamepad when two or more are connected and leaves the keyboard with P1 otherwise. keyboard routes the keyboard
// exclusively to P2 and reports P2 connected (P1 then uses only its gamepad). gamepad gives P2 only a second SDL
// gamepad. off keeps strictly 1P (the keyboard still joins P1). CRAFTED_TEST_P2=1 reports P2 connected and lets
// P2: input-script entries drive it for automated tests without a second device; both are off in a normal run.
//
// By default the gamepad's face buttons go by position, as on a Switch controller: A is the east button, B south, X
// north, Y west, whatever the pad prints on them (an Xbox pad's B is the Switch's A). ZL and ZR are the triggers,
// pressed past TRIGGER_DOWN. Sticks get a radial dead zone and are rescaled beyond it to nn::hid's range;
// +y is up.
//
// Which keys and gamepad inputs press which Switch button or push which stick is the bindings' (acts, below): the
// defaults are in docs/building.md (Input), the PC Settings page's Controls tab changes them in settings.ini
// (CRAFTED_KEY_<NAME>, CRAFTED_PAD_<NAME>) and input_apply_bindings puts them in effect. The sticks themselves stay
// the gamepad's sticks.
//
// Keys count only while the window has the focus: losing it lets go of every key, and of every gamepad button and
// stick too unless CRAFTED_BACKGROUND_INPUT=1 (the Game tab's Gamepad in background row) keeps the gamepad working
// while another window has the focus (issue 15). Regaining the focus reads the gamepad's state again. The keyboard
// stays the focused window's: reading it in the background would take a system-wide hook.
//
// Rumble: the game's vibration (input_player_rumble, below) is routed per player. A DualSense with HD rumble attached
// (hd_rumble.c) gets the game's left and right values through hd_rumble_send while CRAFTED_HD_RUMBLE is auto; any
// other pad, or a failed HD send, gets SDL_RumbleGamepad on that player's gamepad; both are scaled by CRAFTED_RUMBLE
// (the Controls tab's Rumble row). A background rumble thread does the HID/USB writes.
//
// The input script (--input-script FILE) is for headless runs: it presses buttons on given presents, so a run with
// --frames N is the same every time. One entry per line, '#' starts a comment:
//   [P<n>:] FIRST[-LAST] [P<n>:]NAME...    hold NAMEs on player n (1..4) from present FIRST through LAST (FIRST
//                                          alone: that one present); without P<n>: the entry is P1's
// NAMEs: A B X Y L R ZL ZR PLUS MINUS LSTICK RSTICK (the stick clicks) UP DOWN LEFT RIGHT (the d-pad), and
// LS=x,y / RS=x,y for a stick position, x and y in -1..1 (+y up). Overlapping entries add up; a stick position from the
// script wins over the gamepad's and the keyboard's. KEY=<SDL key name> ("Return", "Escape", "Down", "Q") presses
// that key through SDL's event queue at FIRST and lets it go after LAST, as a player's keyboard does: it reaches the
// host's panels (menu.c) as well as the game. SHOT=<name> saves the window as it is shown, panels included, as
// <name>.png in CRAFTED_SHOTS_DIR (gfx_present_shot); it is how tests look at the PC Settings page.
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "cfg.h"
#include "host.h"
#include "gfx.h"
#include "input.h"
#include "platform/platform.h"

static int32_t dead_pct[2] = {10, 10}, invert_right;

void input_apply_sticks(void) {
    for (int i = 0; i < 2; i++) {
        int pct = cfg_int(i ? "CRAFTED_RIGHT_DEADZONE" : "CRAFTED_LEFT_DEADZONE");
        __atomic_store_n(&dead_pct[i], pct < 0 ? 0 : pct > 40 ? 40 : pct, __ATOMIC_RELAXED);
    }
    int axes = cfg_bool("CRAFTED_INVERT_RIGHT_X") | (cfg_bool("CRAFTED_INVERT_RIGHT_Y") << 1);
    __atomic_store_n(&invert_right, axes, __ATOMIC_RELAXED);
}

#define TRIGGER_DOWN 9830       // of SDL's 0..32767 trigger range, 30%
#define STICK_DIR_AT 16384      // a stick direction bit is set past half deflection on that axis
#define KEY_DIAG 23170          // NPAD_STICK_MAX / sqrt(2): two keys of a stick keep it on the circle

// ---- bindings (input.h): each action's keys and gamepad inputs
// Actions in the menu's order. bit is the action's NpadButton bit: a button's own, or a stick direction's
// (NPAD_STICK_L_DIRS / NPAD_STICK_R_DIRS + left, up, right, down), which the keyboard turns into a stick position.
#define K1(a) ((a) + 1)
#define K2(a, b) (((a) + 1) | (((b) + 1) << 10))
typedef struct { const char *name, *label; uint8_t bit; int32_t key, pad; } Act;
static const Act acts[] = {
    {"A", "A", 0, K2(SDL_SCANCODE_RETURN, SDL_SCANCODE_SPACE), K1(SDL_GAMEPAD_BUTTON_EAST)},
    {"B", "B", 1, K2(SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_ESCAPE), K1(SDL_GAMEPAD_BUTTON_SOUTH)},
    {"X", "X", 2, K1(SDL_SCANCODE_X), K1(SDL_GAMEPAD_BUTTON_NORTH)},
    {"Y", "Y", 3, K1(SDL_SCANCODE_Y), K1(SDL_GAMEPAD_BUTTON_WEST)},
    {"L", "L", 6, K1(SDL_SCANCODE_Q), K1(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)},
    {"R", "R", 7, K1(SDL_SCANCODE_E), K1(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)},
    {"ZL", "ZL", 8, K1(SDL_SCANCODE_1), K1(BIND_PAD_LTRIGGER)},
    {"ZR", "ZR", 9, K1(SDL_SCANCODE_3), K1(BIND_PAD_RTRIGGER)},
    {"PLUS", "+", 10, K2(SDL_SCANCODE_EQUALS, SDL_SCANCODE_KP_PLUS), K1(SDL_GAMEPAD_BUTTON_START)},
    {"MINUS", "-", 11, K2(SDL_SCANCODE_MINUS, SDL_SCANCODE_KP_MINUS), K1(SDL_GAMEPAD_BUTTON_BACK)},
    {"LSTICK", "L STICK CLICK", 4, K1(SDL_SCANCODE_C), K1(SDL_GAMEPAD_BUTTON_LEFT_STICK)},
    {"RSTICK", "R STICK CLICK", 5, K1(SDL_SCANCODE_V), K1(SDL_GAMEPAD_BUTTON_RIGHT_STICK)},
    {"UP", "D-PAD UP", 13, K1(SDL_SCANCODE_UP), K1(SDL_GAMEPAD_BUTTON_DPAD_UP)},
    {"DOWN", "D-PAD DOWN", 15, K1(SDL_SCANCODE_DOWN), K1(SDL_GAMEPAD_BUTTON_DPAD_DOWN)},
    {"LEFT", "D-PAD LEFT", 12, K1(SDL_SCANCODE_LEFT), K1(SDL_GAMEPAD_BUTTON_DPAD_LEFT)},
    {"RIGHT", "D-PAD RIGHT", 14, K1(SDL_SCANCODE_RIGHT), K1(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)},
    {"LS_UP", "L STICK UP", 17, K1(SDL_SCANCODE_W), 0},
    {"LS_DOWN", "L STICK DOWN", 19, K1(SDL_SCANCODE_S), 0},
    {"LS_LEFT", "L STICK LEFT", 16, K1(SDL_SCANCODE_A), 0},
    {"LS_RIGHT", "L STICK RIGHT", 18, K1(SDL_SCANCODE_D), 0},
    {"RS_UP", "R STICK UP", 21, K1(SDL_SCANCODE_I), 0},
    {"RS_DOWN", "R STICK DOWN", 23, K1(SDL_SCANCODE_K), 0},
    {"RS_LEFT", "R STICK LEFT", 20, K1(SDL_SCANCODE_J), 0},
    {"RS_RIGHT", "R STICK RIGHT", 22, K1(SDL_SCANCODE_L), 0},
};
#define ACT_N (int)(sizeof acts / sizeof *acts)
_Static_assert(ACT_N == INPUT_ACTIONS, "input.h INPUT_ACTIONS is not the number of actions");
#define BUTTON_BITS 0xFFFFull   // the NpadButton bits of buttons; above them the stick directions

// The gamepad inputs' names in settings.ini, by SDL_GamepadButton (SDL's own strings name the face buttons by an Xbox
// pad's labels, which the Switch's swap), then the triggers.
static const char *const pad_names[BIND_PAD_CODES] = {
    [SDL_GAMEPAD_BUTTON_SOUTH] = "south", [SDL_GAMEPAD_BUTTON_EAST] = "east", [SDL_GAMEPAD_BUTTON_WEST] = "west",
    [SDL_GAMEPAD_BUTTON_NORTH] = "north", [SDL_GAMEPAD_BUTTON_BACK] = "back", [SDL_GAMEPAD_BUTTON_GUIDE] = "guide",
    [SDL_GAMEPAD_BUTTON_START] = "start", [SDL_GAMEPAD_BUTTON_LEFT_STICK] = "leftstick",
    [SDL_GAMEPAD_BUTTON_RIGHT_STICK] = "rightstick", [SDL_GAMEPAD_BUTTON_LEFT_SHOULDER] = "leftshoulder",
    [SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER] = "rightshoulder", [SDL_GAMEPAD_BUTTON_DPAD_UP] = "dpup",
    [SDL_GAMEPAD_BUTTON_DPAD_DOWN] = "dpdown", [SDL_GAMEPAD_BUTTON_DPAD_LEFT] = "dpleft",
    [SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = "dpright", [SDL_GAMEPAD_BUTTON_MISC1] = "misc1",
    [SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1] = "rightpaddle1", [SDL_GAMEPAD_BUTTON_LEFT_PADDLE1] = "leftpaddle1",
    [SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2] = "rightpaddle2", [SDL_GAMEPAD_BUTTON_LEFT_PADDLE2] = "leftpaddle2",
    [SDL_GAMEPAD_BUTTON_TOUCHPAD] = "touchpad", [SDL_GAMEPAD_BUTTON_MISC2] = "misc2",
    [SDL_GAMEPAD_BUTTON_MISC3] = "misc3", [SDL_GAMEPAD_BUTTON_MISC4] = "misc4", [SDL_GAMEPAD_BUTTON_MISC5] = "misc5",
    [SDL_GAMEPAD_BUTTON_MISC6] = "misc6", [BIND_PAD_LTRIGGER] = "lefttrigger", [BIND_PAD_RTRIGGER] = "righttrigger",
};
_Static_assert(SDL_GAMEPAD_BUTTON_COUNT <= BIND_PAD_LTRIGGER, "SDL has more gamepad buttons than bindings reserve");
// As the menu shows them. The face buttons show the open gamepad's own labels when SDL knows them (face_label).
static const char *const pad_text[BIND_PAD_CODES] = {
    [SDL_GAMEPAD_BUTTON_SOUTH] = "FACE DOWN", [SDL_GAMEPAD_BUTTON_EAST] = "FACE RIGHT",
    [SDL_GAMEPAD_BUTTON_WEST] = "FACE LEFT", [SDL_GAMEPAD_BUTTON_NORTH] = "FACE UP", [SDL_GAMEPAD_BUTTON_BACK] = "BACK",
    [SDL_GAMEPAD_BUTTON_GUIDE] = "GUIDE", [SDL_GAMEPAD_BUTTON_START] = "START",
    [SDL_GAMEPAD_BUTTON_LEFT_STICK] = "L STICK", [SDL_GAMEPAD_BUTTON_RIGHT_STICK] = "R STICK",
    [SDL_GAMEPAD_BUTTON_LEFT_SHOULDER] = "L SHOULDER", [SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER] = "R SHOULDER",
    [SDL_GAMEPAD_BUTTON_DPAD_UP] = "D-PAD UP", [SDL_GAMEPAD_BUTTON_DPAD_DOWN] = "D-PAD DOWN",
    [SDL_GAMEPAD_BUTTON_DPAD_LEFT] = "D-PAD LEFT", [SDL_GAMEPAD_BUTTON_DPAD_RIGHT] = "D-PAD RIGHT",
    [SDL_GAMEPAD_BUTTON_MISC1] = "MISC", [SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1] = "R PADDLE 1",
    [SDL_GAMEPAD_BUTTON_LEFT_PADDLE1] = "L PADDLE 1", [SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2] = "R PADDLE 2",
    [SDL_GAMEPAD_BUTTON_LEFT_PADDLE2] = "L PADDLE 2", [SDL_GAMEPAD_BUTTON_TOUCHPAD] = "TOUCHPAD",
    [SDL_GAMEPAD_BUTTON_MISC2] = "MISC 2", [SDL_GAMEPAD_BUTTON_MISC3] = "MISC 3", [SDL_GAMEPAD_BUTTON_MISC4] = "MISC 4",
    [SDL_GAMEPAD_BUTTON_MISC5] = "MISC 5", [SDL_GAMEPAD_BUTTON_MISC6] = "MISC 6", [BIND_PAD_LTRIGGER] = "L TRIGGER",
    [BIND_PAD_RTRIGGER] = "R TRIGGER",
};
// The open gamepad's SDL_GamepadButtonLabel of each face button (south, east, west, north), 0 (unknown) without one:
// written by the window thread, read by the menu's paint on the present thread.
static volatile int32_t face_label[4];
// The open gamepad's SDL_GamepadType, SDL_GAMEPAD_TYPE_UNKNOWN (0) without one: written and read as face_label is.
static volatile int32_t pad_type;
// The open gamepad's SDL_GetGamepadVendor and SDL_GetGamepadProduct, and its INPUT_PAD_KIND_* (NONE without one):
// written with pad_type on the window thread, read from any thread as face_label is.
static volatile int32_t pad_vendor, pad_product, pad_kind;

// ---- gamepad kind and glyph style (input.h)
// 1 when name holds sub in any case (name may be NULL).
static int name_has_ci(const char *name, const char *sub) {
    if (!name || !sub) return 0;
    size_t n = strlen(sub);
    for (; *name; name++)
        if (!strncasecmp(name, sub, n)) return 1;
    return 0;
}

// 1 for a Lenovo Legion Go / Legion Go 2 controller: Lenovo's USB vendor ID 0x17ef with a Legion Go controller
// product ID, or the controller's name ("Legion Go", "Legion Controller") when the IDs do not say so (Bluetooth).
// A Legion Go in generic XInput mode that reports neither stays an Xbox pad through its SDL gamepad type.
static int pad_is_legiongo(int vendor, int product, const char *name) {
    if ((vendor & 0xffff) == 0x17ef) {
        switch (product & 0xffff) {
        case 0x6182:   // Legion Go
        case 0x6183:
        case 0x6184:
        case 0x6185:
        case 0x61eb:   // Legion Go 2
            return 1;
        default: break;
        }
    }
    return name_has_ci(name, "Legion Go") || name_has_ci(name, "Legion Controller");
}

// The SDL gamepad type, USB IDs and name of an open pad to its physical kind. Valve's vendor ID is 0x28de; its
// controller product IDs (Steam Controller 0x1102 and 0x1142, Steam Deck 0x1205) also count when the vendor is not
// reported.
static int pad_kind_map(int sdl_type, int vendor, int product, const char *name) {
    if (pad_is_legiongo(vendor, product, name)) return INPUT_PAD_KIND_LEGIONGO;
    if (sdl_type == SDL_GAMEPAD_TYPE_STEAM || vendor == 0x28de ||
        (vendor == 0 && (product == 0x1102 || product == 0x1142 || product == 0x1205)))
        return INPUT_PAD_KIND_STEAMDECK;
    switch (sdl_type) {
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE: return INPUT_PAD_KIND_XBOX;
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return INPUT_PAD_KIND_DUALSENSE;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return INPUT_PAD_KIND_SWITCH;
    default: return INPUT_PAD_KIND_GENERIC;   // UNKNOWN, STANDARD, GAMECUBE and anything unclassified
    }
}

int input_pad_kind(void) { return __atomic_load_n(&pad_kind, __ATOMIC_RELAXED); }

// Each value of CRAFTED_GLYPHS (any case, spaces around it ignored) and the style it selects.
static const struct { const char *name; int style; } glyph_aliases[] = {
    {"auto", INPUT_GLYPH_AUTO},
    {"xbox", INPUT_GLYPH_XBOX}, {"xboxone", INPUT_GLYPH_XBOX}, {"xinput", INPUT_GLYPH_XBOX},
    {"dualsense", INPUT_GLYPH_DUALSENSE}, {"ps", INPUT_GLYPH_DUALSENSE}, {"ps4", INPUT_GLYPH_DUALSENSE},
    {"ps5", INPUT_GLYPH_DUALSENSE}, {"playstation", INPUT_GLYPH_DUALSENSE}, {"dualshock", INPUT_GLYPH_DUALSENSE},
    {"switch", INPUT_GLYPH_SWITCH}, {"nintendo", INPUT_GLYPH_SWITCH}, {"pro", INPUT_GLYPH_SWITCH},
    {"steamdeck", INPUT_GLYPH_STEAMDECK}, {"deck", INPUT_GLYPH_STEAMDECK}, {"valve", INPUT_GLYPH_STEAMDECK},
    {"legiongo", INPUT_GLYPH_XBOX}, {"legion", INPUT_GLYPH_XBOX},   // Legion Go has the Xbox face-button layout
    {"generic", INPUT_GLYPH_GENERIC}, {"none", INPUT_GLYPH_GENERIC},
};

// CRAFTED_GLYPHS to INPUT_GLYPH_*: empty, NULL or unknown is AUTO.
static int glyph_style_parse(const char *v) {
    if (!v) return INPUT_GLYPH_AUTO;
    while (*v && isspace((unsigned char)*v)) v++;
    size_t n = strlen(v);
    while (n && isspace((unsigned char)v[n - 1])) n--;
    for (size_t i = 0; i < sizeof glyph_aliases / sizeof *glyph_aliases; i++) {
        const char *name = glyph_aliases[i].name;
        if (n == strlen(name) && !strncasecmp(v, name, n)) return glyph_aliases[i].style;
    }
    return INPUT_GLYPH_AUTO;
}

int input_glyph_style(void) {
    int style = glyph_style_parse(cfg_value("CRAFTED_GLYPHS"));
    if (style != INPUT_GLYPH_AUTO) return style;   // a manual value wins with or without a gamepad
    int kind = input_pad_kind();
    if (kind == INPUT_PAD_KIND_NONE) {
        const char *rl_pad = getenv("RECOMPLAUNCHER_PAD");
        if (rl_pad && !strcasecmp(rl_pad, "xbox")) return INPUT_GLYPH_XBOX;
        if (rl_pad && !strcasecmp(rl_pad, "playstation")) return INPUT_GLYPH_DUALSENSE;
        return INPUT_GLYPH_SWITCH;   // no gamepad: the game's own Switch glyphs
    }
    switch (kind) {
    case INPUT_PAD_KIND_XBOX:
    case INPUT_PAD_KIND_LEGIONGO: return INPUT_GLYPH_XBOX;   // Legion Go's face buttons match the Xbox glyphs
    case INPUT_PAD_KIND_DUALSENSE: return INPUT_GLYPH_DUALSENSE;
    case INPUT_PAD_KIND_SWITCH: return INPUT_GLYPH_SWITCH;
    case INPUT_PAD_KIND_STEAMDECK: return INPUT_GLYPH_STEAMDECK;
    case INPUT_PAD_KIND_GENERIC:
    default: return INPUT_GLYPH_GENERIC;
    }
}

static const char *const pad_kind_names[] = {"none", "xbox", "dualsense", "switch", "steamdeck", "generic",
                                              "legiongo"};
static const char *const glyph_style_names[] = {"auto", "xbox", "dualsense", "switch", "steamdeck", "generic"};

const char *input_pad_kind_name(int kind) {
    return kind >= INPUT_PAD_KIND_NONE && kind <= INPUT_PAD_KIND_LEGIONGO ? pad_kind_names[kind] : "none";
}

const char *input_glyph_style_name(int style) {
    return style >= INPUT_GLYPH_AUTO && style <= INPUT_GLYPH_GENERIC ? glyph_style_names[style] : "auto";
}

// Keys whose SDL names hold a ',' (the list separator) or a '#' (settings.ini's comment) have names of our own there.
static const struct { SDL_Scancode sc; const char *name; } key_names[] = {
    {SDL_SCANCODE_COMMA, "Comma"}, {SDL_SCANCODE_NONUSHASH, "Hash"}, {SDL_SCANCODE_KP_COMMA, "Keypad Comma"},
    {SDL_SCANCODE_KP_HASH, "Keypad Hash"},
};

static const char *key_name(int sc) {
    for (size_t i = 0; i < sizeof key_names / sizeof *key_names; i++)
        if ((int)key_names[i].sc == sc) return key_names[i].name;
    return sc > 0 && sc < SDL_SCANCODE_COUNT ? SDL_GetScancodeName((SDL_Scancode)sc) : "";
}

static const char *code_name(int dev, int code) {
    if (dev == BIND_KEY) return key_name(code);
    return code >= 0 && code < BIND_PAD_CODES && pad_names[code] ? pad_names[code] : "";
}

// -1 when name is no key or gamepad input of dev
static int code_of(int dev, const char *name) {
    if (dev == BIND_PAD) {
        for (int i = 0; i < BIND_PAD_CODES; i++)
            if (pad_names[i] && !strcasecmp(pad_names[i], name)) return i;
        return -1;
    }
    for (size_t i = 0; i < sizeof key_names / sizeof *key_names; i++)
        if (!strcasecmp(key_names[i].name, name)) return key_names[i].sc;
    SDL_Scancode sc = SDL_GetScancodeFromName(name);
    return sc == SDL_SCANCODE_UNKNOWN ? -1 : (int)sc;
}

int input_action_count(void) { return ACT_N; }
const char *input_action_label(int a) { return a >= 0 && a < ACT_N ? acts[a].label : ""; }
int input_action_has_pad(int a) { return a >= 0 && a < ACT_N && acts[a].bit < 16; }
int32_t input_bind_default(int a, int dev) {
    return a < 0 || a >= ACT_N ? 0 : dev == BIND_KEY ? acts[a].key : acts[a].pad;
}

const char *input_bind_cfg(int a, int dev) {
    static char names[ACT_N][2][32];   // written once, the same text every time
    if (a < 0 || a >= ACT_N) return "";
    if (!names[a][dev][0])
        snprintf(names[a][dev], sizeof names[a][dev], "CRAFTED_%s_%s", dev == BIND_KEY ? "KEY" : "PAD", acts[a].name);
    return names[a][dev];
}

int input_bind_code_ok(int dev, int code) {
    if (dev == BIND_PAD)
        return code >= 0 && code < BIND_PAD_CODES && pad_names[code] && code != SDL_GAMEPAD_BUTTON_GUIDE;
    return code > 0 && code < SDL_SCANCODE_COUNT && code != SDL_SCANCODE_F1 && code != SDL_SCANCODE_F11 &&
           code != SDL_SCANCODE_ESCAPE && *key_name(code);
}

// A settings.ini value: "none", or names separated by commas. 0 and *ok = 0 when it does not parse.
static int32_t bind_parse(int dev, const char *v, int *ok) {
    *ok = 1;
    if (!strcasecmp(v, "none")) return 0;
    int32_t packed = 0;
    int n = 0;
    for (const char *p = v; *p;) {
        const char *e = p + strcspn(p, ",");
        while (p < e && isspace((unsigned char)*p)) p++;
        const char *t = e;
        while (t > p && isspace((unsigned char)t[-1])) t--;
        char name[48];
        int code = -1;
        if (t > p && t - p < (ptrdiff_t)sizeof name) {
            snprintf(name, sizeof name, "%.*s", (int)(t - p), p);
            code = code_of(dev, name);
        }
        if (code < 0 || n == BIND_MAX) {
            *ok = 0;
            return 0;
        }
        packed |= (int32_t)(code + 1) << (10 * n++);
        p = *e ? e + 1 : e;
    }
    if (!n) *ok = 0;
    return packed;
}

int32_t input_bind_get(int a, int dev) {
    if (a < 0 || a >= ACT_N || (dev == BIND_PAD && !input_action_has_pad(a))) return 0;
    const char *v = cfg_get(input_bind_cfg(a, dev));
    int ok = 0;
    int32_t packed = v ? bind_parse(dev, v, &ok) : 0;
    return ok ? packed : input_bind_default(a, dev);
}

static void bind_ini(int dev, int32_t packed, char *buf, size_t cap) {
    size_t len = 0;
    buf[0] = 0;
    for (int k = 0; k < BIND_MAX; k++) {
        int c = bind_code(packed, k);
        if (c >= 0 && len < cap)
            len += (size_t)snprintf(buf + len, cap - len, "%s%s", len ? ", " : "", code_name(dev, c));
    }
    if (!len) snprintf(buf, cap, "none");
}

static void upper(char *s) {
    for (; *s; s++)
        if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 'a' + 'A');
}

static const char *code_text(int dev, int code, char *buf, size_t cap) {
    if (dev == BIND_PAD && code >= SDL_GAMEPAD_BUTTON_SOUTH && code <= SDL_GAMEPAD_BUTTON_NORTH) {
        static const char *const labels[] = {
            [SDL_GAMEPAD_BUTTON_LABEL_A] = "A", [SDL_GAMEPAD_BUTTON_LABEL_B] = "B", [SDL_GAMEPAD_BUTTON_LABEL_X] = "X",
            [SDL_GAMEPAD_BUTTON_LABEL_Y] = "Y", [SDL_GAMEPAD_BUTTON_LABEL_CROSS] = "CROSS",
            [SDL_GAMEPAD_BUTTON_LABEL_CIRCLE] = "CIRCLE", [SDL_GAMEPAD_BUTTON_LABEL_SQUARE] = "SQUARE",
            [SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE] = "TRIANGLE",
        };
        int l = __atomic_load_n(&face_label[code], __ATOMIC_RELAXED);
        if (l > 0 && l < (int)(sizeof labels / sizeof *labels) && labels[l]) return labels[l];
    }
    if (dev == BIND_PAD) return code < BIND_PAD_CODES && pad_text[code] ? pad_text[code] : "?";
    snprintf(buf, cap, "%s", key_name(code));
    upper(buf);
    return buf;
}

const char *input_shoulder_text(void) {
    switch (__atomic_load_n(&pad_type, __ATOMIC_RELAXED)) {
    case SDL_GAMEPAD_TYPE_UNKNOWN: return "Q / E";
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return "L1/R1";
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return "L / R";
    default: return "LB/RB";   // Xbox pads, and SDL's standard layout, which is the Xbox one
    }
}

// The open gamepad's Switch button names, as the game's own hints show them, else the first key bound to action a.
const char *input_button_hint(int a, char *buf, size_t cap) {
    if (__atomic_load_n(&pad_type, __ATOMIC_RELAXED) != SDL_GAMEPAD_TYPE_UNKNOWN) return acts[a].name;
    int c = bind_code(input_bind_get(a, BIND_KEY), 0);
    snprintf(buf, cap, "%s", c > 0 ? SDL_GetScancodeName((SDL_Scancode)c) : acts[a].name);
    return buf;
}

void input_bind_text(int dev, int32_t packed, char *buf, size_t cap, int max_chars) {
    char t[BIND_MAX][48], tmp[48];
    int n = 0;
    for (int k = 0; k < BIND_MAX; k++) {
        int c = bind_code(packed, k);
        if (c >= 0) snprintf(t[n++], sizeof t[0], "%s", code_text(dev, c, tmp, sizeof tmp));
    }
    if (!n) snprintf(buf, cap, "NONE");
    else if (n == 1) snprintf(buf, cap, "%s", t[0]);
    else {
        snprintf(buf, cap, "%s / %s", t[0], t[1]);
        if ((int)strlen(buf) > max_chars) snprintf(buf, cap, "%s +1", t[0]);
    }
    if (max_chars >= 0 && (size_t)max_chars < cap && (int)strlen(buf) > max_chars) buf[max_chars] = 0;
}

void input_bind_value(int a, int dev, int32_t packed, char *v, size_t cap) {
    if (packed == input_bind_default(a, dev)) v[0] = 0;   // the line goes: the default applies again
    else bind_ini(dev, packed, v, cap);
}

// ---- players (slots 0..3) and their gamepads (written on the window thread)
typedef struct {
    SDL_Gamepad *pad;       // window thread; set and cleared under rumble_io_lock and rumble_lock
    volatile SDL_JoystickID id;   // SDL instance ID, 0 when none
    volatile uint64_t held; // bit per SDL_GamepadButton held; the triggers are read from axis
    volatile int32_t axis[SDL_GAMEPAD_AXIS_COUNT];
    volatile int32_t kind, sdl_type, vendor, product;
} PadDev;
static PadDev pad_devs[INPUT_MAX_PLAYERS];
// P1's storage keeps the 1P names used by the tests and the 1P path.
#define pad_id (pad_devs[0].id)
#define pad_axis (pad_devs[0].axis)
static PlatMutex rumble_lock = PLAT_MUTEX_INIT;
static PlatMutex rumble_io_lock = PLAT_MUTEX_INIT;   // guards SDL_RumbleGamepad/HD rumble vs SDL_CloseGamepad
static PlatCond rumble_cv = PLAT_COND_INIT;
static PlatThread *rumble_thr;
static int rumble_dirty, rumble_force, rumble_stop;
static void rumble_reset(void);
static void rumble_push(int force);
static void hd_reconcile_locked(void);
// Each gamepad input's NpadButton bits (input_apply_bindings): written on the window thread, read by input_poll.
static volatile uint64_t pad_act[BIND_PAD_CODES];
// Buttons that went down since the last poll of a slot (gamepad and the keyboard when routed to it): a tap that
// begins and ends between two of the game's polls (a key event pair can be milliseconds apart) still shows, for the
// next LATCH_POLLS polls; the game reads the controller twice a frame.
#define LATCH_POLLS 2
static volatile uint64_t slot_pressed[INPUT_MAX_PLAYERS];
static PlatMutex latch_lock = PLAT_MUTEX_INIT;
static uint64_t latch[INPUT_MAX_PLAYERS];       // latch_lock
static int latch_left[INPUT_MAX_PLAYERS];       // latch_lock: polls the latch still shows in
// The same presses for input_take_pressed (the PC Settings page's L and R), taken apart from the game's latches.
static volatile uint64_t page_pressed;
// Slots with a loaded input-script entry for them (P2:..P4:); set by input_script_load, read from any thread.
static volatile int32_t script_slot_used[INPUT_MAX_PLAYERS];

static int pad_mode(void) { return cfg_p2_input(); }
static int test_p2_on(void) { return cfg_bool("CRAFTED_TEST_P2"); }
static int keyboard_slot_now(void) { return pad_mode() == CFG_P2_INPUT_KEYBOARD ? 1 : 0; }

typedef struct { int source, pad_dev, keyboard, has_pad; } PlayerRoute;

static int pad_dev_active(int d) {
    return d >= 0 && d < INPUT_MAX_PLAYERS && __atomic_load_n(&pad_devs[d].id, __ATOMIC_ACQUIRE) != 0;
}

// The routing of a player slot from the open SDL gamepads, CRAFTED_P2_INPUT, CRAFTED_TEST_P2 and the script's
// P2:..P4: entries. P1 keeps reading pad device 0's state atoms even before any gamepad is open, as the 1P path did.
static PlayerRoute player_route_for(int slot, int mode, int test, const int script_used[INPUT_MAX_PLAYERS]) {
    PlayerRoute r = {INPUT_PLAYER_NONE, -1, 0, 0};
    if (slot < 0 || slot >= INPUT_MAX_PLAYERS) return r;
    if (slot == 0) {
        if (pad_dev_active(0)) {
            r.has_pad = 1;
            r.pad_dev = 0;
            r.source = INPUT_PLAYER_GAMEPAD;
        }
        if (mode != CFG_P2_INPUT_KEYBOARD) r.keyboard = 1;
        if (r.source == INPUT_PLAYER_NONE && r.keyboard) r.source = INPUT_PLAYER_KEYBOARD;
        r.pad_dev = 0;
        return r;
    }
    if (mode == CFG_P2_INPUT_OFF) return r;
    if (slot == 1 && mode == CFG_P2_INPUT_KEYBOARD) {
        r.keyboard = 1;
        r.source = INPUT_PLAYER_KEYBOARD;
        return r;
    }
    int dev = mode == CFG_P2_INPUT_KEYBOARD ? slot - 1 : slot;
    if (pad_dev_active(dev)) {
        r.has_pad = 1;
        r.pad_dev = dev;
        r.source = INPUT_PLAYER_GAMEPAD;
        return r;
    }
    if ((slot == 1 && test) || script_used[slot]) r.source = INPUT_PLAYER_TEST;
    return r;
}

static void current_routes(PlayerRoute r[INPUT_MAX_PLAYERS]) {
    int mode = pad_mode();
    int test = test_p2_on();
    int used[INPUT_MAX_PLAYERS];
    for (int i = 0; i < INPUT_MAX_PLAYERS; i++)
        used[i] = __atomic_load_n(&script_slot_used[i], __ATOMIC_RELAXED);
    for (int i = 0; i < INPUT_MAX_PLAYERS; i++) r[i] = player_route_for(i, mode, test, used);
}

int input_player_connected(int slot) {
    if (slot < 0 || slot >= INPUT_MAX_PLAYERS) return 0;
    PlayerRoute r[INPUT_MAX_PLAYERS];
    current_routes(r);
    return r[slot].source != INPUT_PLAYER_NONE;
}

int input_connected_count(void) {
    PlayerRoute r[INPUT_MAX_PLAYERS];
    current_routes(r);
    int n = 0;
    for (int i = 0; i < INPUT_MAX_PLAYERS; i++) n += r[i].source != INPUT_PLAYER_NONE;
    return n;
}

int input_player_source(int slot) {
    if (slot < 0 || slot >= INPUT_MAX_PLAYERS) return INPUT_PLAYER_NONE;
    PlayerRoute r[INPUT_MAX_PLAYERS];
    current_routes(r);
    return r[slot].source;
}

int input_player_pad_id(int slot) {
    if (slot < 0 || slot >= INPUT_MAX_PLAYERS) return 0;
    PlayerRoute r[INPUT_MAX_PLAYERS];
    current_routes(r);
    if (!r[slot].has_pad) return 0;
    return (int)__atomic_load_n(&pad_devs[r[slot].pad_dev].id, __ATOMIC_RELAXED);
}

int input_player_pad_kind(int slot) {
    if (slot < 0 || slot >= INPUT_MAX_PLAYERS) return INPUT_PAD_KIND_NONE;
    PlayerRoute r[INPUT_MAX_PLAYERS];
    current_routes(r);
    if (!r[slot].has_pad) return INPUT_PAD_KIND_NONE;
    return __atomic_load_n(&pad_devs[r[slot].pad_dev].kind, __ATOMIC_RELAXED);
}

// Index into pad_devs of the open gamepad id, or -1.
static int pad_dev_of(SDL_JoystickID id) {
    if (!id) return -1;
    for (int d = 0; d < INPUT_MAX_PLAYERS; d++)
        if (__atomic_load_n(&pad_devs[d].id, __ATOMIC_RELAXED) == id) return d;
    return -1;
}

// Player slot using gamepad device dev now, or -1 when it is not assigned to a connected player.
static int player_of_pad_dev(int dev) {
    if (dev < 0) return -1;
    PlayerRoute r[INPUT_MAX_PLAYERS];
    current_routes(r);
    for (int s = 0; s < INPUT_MAX_PLAYERS; s++)
        if (r[s].has_pad && r[s].pad_dev == dev) return s;
    return -1;
}

static void pad_dev_clear_state(int d) {
    __atomic_store_n(&pad_devs[d].held, 0, __ATOMIC_RELAXED);
    for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; i++) __atomic_store_n(&pad_devs[d].axis[i], 0, __ATOMIC_RELAXED);
}

// One gamepad's whole state, read again: after opening it and when the window gets the focus back.
static void pad_resync_dev(int d) {
    SDL_Gamepad *g = pad_devs[d].pad;
    if (!g) return pad_dev_clear_state(d);
    uint64_t b = 0;
    for (int i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++)
        if (SDL_GetGamepadButton(g, (SDL_GamepadButton)i)) b |= 1ull << i;
    __atomic_store_n(&pad_devs[d].held, b, __ATOMIC_RELAXED);
    for (int i = 0; i < SDL_GAMEPAD_AXIS_COUNT; i++)
        __atomic_store_n(&pad_devs[d].axis[i], SDL_GetGamepadAxis(g, (SDL_GamepadAxis)i), __ATOMIC_RELAXED);
}

static void pad_clear(void) {
    for (int d = 0; d < INPUT_MAX_PLAYERS; d++) pad_dev_clear_state(d);
}

static void pad_resync(void) {
    for (int d = 0; d < INPUT_MAX_PLAYERS; d++) pad_resync_dev(d);
}

// The mouse camera is opt-in. Gather mouse deltas until the next present so both polls of a frame see
// the same deflection.
static SDL_Window *mouse_window;
static PlatMutex motion_lock = PLAT_MUTEX_INIT;
static struct {
    float dx, dy, mx, my;
    uint64_t frame_ns;
} motion;
static int mouse_enabled;
static int32_t motion_enabled;
static int32_t stick_pct = 100, mouse_pct = 100;

static int sensitivity(const char *name) {
    int v = cfg_int(name);
    return v < 10 ? 10 : v > 400 ? 400 : v;
}

static void camera_release(void) {
    if (mouse_window) SDL_SetWindowRelativeMouseMode(mouse_window, false);
    mouse_window = NULL;
    plat_mutex_lock(&motion_lock);
    memset(&motion, 0, sizeof motion);
    plat_mutex_unlock(&motion_lock);
}

static void camera_frame(uint64_t now) {
    plat_mutex_lock(&motion_lock);
    float dt = motion.frame_ns ? (float)(now - motion.frame_ns) / 1e9f : 1.f / 30;
    float speed = 1.f / (900.f * fmaxf(1.f / 240, fminf(dt, 0.1f)));
    motion.mx = motion.dx * speed;
    motion.my = motion.dy * speed;
    motion.dx = motion.dy = 0;
    motion.frame_ns = now;
    plat_mutex_unlock(&motion_lock);
}

static void camera_stick(int32_t *x, int32_t *y, uint64_t now) {
    float sx = *x / 32767.f, sy = *y / 32767.f;
    plat_mutex_lock(&motion_lock);
    if (motion.frame_ns && now - motion.frame_ns < 100000000ull) {
        sx += motion.mx * mouse_pct / 100;
        sy += motion.my * mouse_pct / 100;
    }
    plat_mutex_unlock(&motion_lock);
    float k = 32767.f / fmaxf(1, sqrtf(sx * sx + sy * sy));
    *x = (int32_t)lrintf(sx * k);
    *y = (int32_t)lrintf(sy * k);
}

void input_apply_camera(void) {
    camera_release();
    mouse_enabled = cfg_bool("CRAFTED_MOUSE_CAMERA");
    __atomic_store_n(&motion_enabled, mouse_enabled, __ATOMIC_RELAXED);
    __atomic_store_n(&stick_pct, sensitivity("CRAFTED_STICK_SENSITIVITY"), __ATOMIC_RELAXED);
    plat_mutex_lock(&motion_lock);
    mouse_pct = sensitivity("CRAFTED_MOUSE_SENSITIVITY");
    plat_mutex_unlock(&motion_lock);
}

// The window thread: one line when a gamepad opens or closes, with its SDL type, USB IDs and glyph styles.
static void pad_log(const char *what, const char *name, int type, int vendor, int product, int kind, int style) {
    const char *type_name = SDL_GetGamepadStringForType((SDL_GamepadType)type);
    rt_log("input: gamepad \"%s\" %s, type %s (%d) vid %04x pid %04x, pad %s, glyphs %s", name ? name : "?",
           what, type_name ? type_name : "unknown", type, vendor & 0xffff, product & 0xffff,
           input_pad_kind_name(kind), input_glyph_style_name(style));
}

static void pad_open_dev(int d, SDL_JoystickID id) {
    if (d < 0 || d >= INPUT_MAX_PLAYERS || pad_devs[d].pad) return;
    SDL_Gamepad *g = SDL_OpenGamepad(id);
    if (!g) {
        rt_log("input: cannot open gamepad %u (%s)", (unsigned)id, SDL_GetError());
        return;
    }
    pad_dev_clear_state(d);
    plat_mutex_lock(&rumble_io_lock);
    plat_mutex_lock(&rumble_lock);
    pad_devs[d].pad = g;
    rumble_reset();           // a new gamepad starts silent; the rumble thread sends the current values
    rumble_push(1);
    plat_mutex_unlock(&rumble_lock);
    plat_mutex_unlock(&rumble_io_lock);
    for (int i = 0; i < 4; i++) {
        int32_t label = (int32_t)SDL_GetGamepadButtonLabel(g, (SDL_GamepadButton)i);
        if (d == 0) __atomic_store_n(&face_label[i], label, __ATOMIC_RELAXED);
    }
    int type = (int)SDL_GetGamepadType(g);
    int vendor = (int)SDL_GetGamepadVendor(g), product = (int)SDL_GetGamepadProduct(g);
    const char *name = SDL_GetGamepadName(g);
    int kind = pad_kind_map(type, vendor, product, name);
    __atomic_store_n(&pad_devs[d].sdl_type, type, __ATOMIC_RELAXED);
    __atomic_store_n(&pad_devs[d].vendor, vendor, __ATOMIC_RELAXED);
    __atomic_store_n(&pad_devs[d].product, product, __ATOMIC_RELAXED);
    __atomic_store_n(&pad_devs[d].kind, kind, __ATOMIC_RELAXED);
    if (d == 0) {
        __atomic_store_n(&pad_type, type, __ATOMIC_RELAXED);
        __atomic_store_n(&pad_vendor, vendor, __ATOMIC_RELAXED);
        __atomic_store_n(&pad_product, product, __ATOMIC_RELAXED);
        __atomic_store_n(&pad_kind, kind, __ATOMIC_RELAXED);
    }
    __atomic_store_n(&pad_devs[d].id, id, __ATOMIC_RELEASE);
    pad_log("opened", name, type, vendor, product, kind, input_glyph_style());
    if (gfx_window_focused() || (cfg_bool("CRAFTED_BACKGROUND_INPUT") && cfg_bool("CRAFTED_ASSUME_FOCUS")))
        pad_resync_dev(d);
}

static void pad_close(SDL_JoystickID id) {
    int d = -1;
    for (int i = 0; i < INPUT_MAX_PLAYERS; i++)
        if (__atomic_load_n(&pad_devs[i].id, __ATOMIC_RELAXED) == id && pad_devs[i].pad) { d = i; break; }
    if (d < 0) return;
    SDL_Gamepad *g = pad_devs[d].pad;
    int type = __atomic_load_n(&pad_devs[d].sdl_type, __ATOMIC_RELAXED);
    int vendor = __atomic_load_n(&pad_devs[d].vendor, __ATOMIC_RELAXED);
    int product = __atomic_load_n(&pad_devs[d].product, __ATOMIC_RELAXED);
    int kind = __atomic_load_n(&pad_devs[d].kind, __ATOMIC_RELAXED);
    pad_log("disconnected", g ? SDL_GetGamepadName(g) : "?", type, vendor, product, kind, input_glyph_style());
    plat_mutex_lock(&rumble_io_lock);
    plat_mutex_lock(&rumble_lock);
    if (pad_devs[d].pad) {
        SDL_RumbleGamepad(pad_devs[d].pad, 0, 0, 0);   // clean stop before the handle goes away
        SDL_CloseGamepad(pad_devs[d].pad);
    }
    pad_devs[d].pad = NULL;
    __atomic_store_n(&pad_devs[d].id, 0, __ATOMIC_RELEASE);
    rumble_reset();
    if (rumble_thr) {
        rumble_force = 1;
        plat_cond_signal(&rumble_cv);
    }
    plat_mutex_unlock(&rumble_lock);
    hd_reconcile_locked();   // stops and detaches the HD rumble of any player that lost this gamepad
    plat_mutex_unlock(&rumble_io_lock);
    __atomic_store_n(&pad_devs[d].sdl_type, SDL_GAMEPAD_TYPE_UNKNOWN, __ATOMIC_RELAXED);
    __atomic_store_n(&pad_devs[d].vendor, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&pad_devs[d].product, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&pad_devs[d].kind, INPUT_PAD_KIND_NONE, __ATOMIC_RELAXED);
    if (d == 0) {
        for (int i = 0; i < 4; i++) __atomic_store_n(&face_label[i], 0, __ATOMIC_RELAXED);
        __atomic_store_n(&pad_type, SDL_GAMEPAD_TYPE_UNKNOWN, __ATOMIC_RELAXED);
        __atomic_store_n(&pad_vendor, 0, __ATOMIC_RELAXED);
        __atomic_store_n(&pad_product, 0, __ATOMIC_RELAXED);
        __atomic_store_n(&pad_kind, INPUT_PAD_KIND_NONE, __ATOMIC_RELAXED);
        camera_release();
    }
    pad_dev_clear_state(d);
}

// Device 0 is the preferred controller (CRAFTED_CONTROLLER's index among SDL's list) or the first usable one; the
// rest follow in SDL's order, up to four. Re-evaluates on hotplug; a controller that disappears cannot leave a held
// axis behind.
void input_select_controller(void) {
    int n = 0, index = cfg_int("CRAFTED_CONTROLLER");
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    SDL_JoystickID want[INPUT_MAX_PLAYERS] = {0};
    int wn = 0;
    if (ids && n > 0) {
        int pref = index > 0 && index <= n ? index - 1 : 0;
        want[wn++] = ids[pref];
        for (int i = 0; i < n && wn < INPUT_MAX_PLAYERS; i++)
            if (i != pref) want[wn++] = ids[i];
    }
    SDL_free(ids);
    for (int d = 0; d < INPUT_MAX_PLAYERS; d++) {
        SDL_JoystickID cur = __atomic_load_n(&pad_devs[d].id, __ATOMIC_RELAXED);
        if (cur && cur != want[d]) pad_close(cur);
    }
    for (int d = 0; d < INPUT_MAX_PLAYERS; d++) {
        SDL_JoystickID cur = __atomic_load_n(&pad_devs[d].id, __ATOMIC_RELAXED);
        if (!cur && want[d]) pad_open_dev(d, want[d]);
    }
    // Player slots may have moved to another device (or lost one): attach, detach and stop HD rumble to match.
    plat_mutex_lock(&rumble_io_lock);
    hd_reconcile_locked();
    plat_mutex_unlock(&rumble_io_lock);
}

int input_selected_event(const SDL_Event *e) {
    switch (e->type) {
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: return player_of_pad_dev(pad_dev_of(e->gaxis.which)) >= 0;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP: return player_of_pad_dev(pad_dev_of(e->gbutton.which)) >= 0;
    default: return 1;
    }
}

// The NpadButton bits of the gamepad inputs in held (a bit per code)
static uint64_t pad_bits(uint64_t held) {
    uint64_t b = 0;
    for (int i = 0; held; i++, held >>= 1)
        if (held & 1) b |= __atomic_load_n(&pad_act[i], __ATOMIC_RELAXED);
    return b;
}

// ---- rumble: per player (slots 0..3 = P1..P4)
// input_player_rumble comes from ov_hid.c on the SDK's vibration thread, about every 5 ms; SDL_RumbleGamepad and the
// HD rumble HID writes may block and must not run on the game's or the render thread, so the background rumble thread
// dispatches them. Each rumble report is a USB or Bluetooth write: an SDL value goes out only when a motor's strength
// moved by more than RUMBLE_STEP since the last one sent, to renew a running rumble every RUMBLE_RENEW_MS, or to stop
// it at once. Each pulse lasts RUMBLE_MS, so the motors stop by themselves when the game stops sending (a load, a
// hang). A DualSense whose HD rumble is attached (hd_rumble.c) and active receives the game's left and right values
// through hd_rumble_send while CRAFTED_HD_RUMBLE is auto; every other gamepad (or a failed HD send, or
// CRAFTED_HD_RUMBLE=off) gets SDL_RumbleGamepad, scaled by CRAFTED_RUMBLE. While another window has the focus and
// Gamepad in background is off, the motors stay still, as the game hears no buttons then either.
#define RUMBLE_MS 250
#define RUMBLE_RENEW_MS 100
#define RUMBLE_STEP 512
#define RUMBLE_PCT_MAX 200

// One player's rumble state, guarded by rumble_lock. sent/sent_at/failed/hd_on/hd_at are written by the rumble thread;
// pad_open_dev/pad_close reset sent/sent_at/failed under rumble_lock as well.
typedef struct {
    HdRumbleValue left, right;   // the game's newest left and right values (amplitudes 0..1, frequencies in Hz)
    float low, high;             // merged band amplitudes 0..1 for SDL rumble: the louder half in each band
    uint16_t sent[2];            // low and high SDL motor strengths last sent, 0 when silent
    uint64_t sent_at;            // plat_now_ms of the last SDL send
    uint64_t hd_at;              // plat_now_ms of the last HD rumble send
    int failed;                  // the slot's SDL gamepad cannot rumble (logged once per opened pad)
    int hd_on;                   // HD rumble was last sent nonzero, so it must be stopped when it ends
} RumbleSlot;
static RumbleSlot rumble[INPUT_MAX_PLAYERS];
static uint32_t rumble_gen;           // rumble_lock: bumped on every change, to drop a stale in-flight snapshot
static int rumble_muted;              // rumble_lock: the window lost the focus without Gamepad in background
static volatile int32_t hd_ready;     // hd_rumble_init ran, so HD rumble may be attached and sent

// An HD rumble attachment per player slot (window thread and rumble thread, under rumble_io_lock).
typedef struct { int dev; SDL_JoystickID id; } HdAttach;
static HdAttach hd_attached[INPUT_MAX_PLAYERS];

static float rumble_amp(float a) { return a > 0.0f ? (a > 1.0f ? 1.0f : a) : 0.0f; }

static uint16_t rumble_strength(float amp, int pct) {
    float a = rumble_amp(amp) * (float)pct / 100.0f;
    return a >= 1.0f ? 0xffff : a > 0.0f ? (uint16_t)(a * 65535.0f) : 0;
}

// CRAFTED_RUMBLE clamped to 0..RUMBLE_PCT_MAX, read live.
static int rumble_pct_now(void) {
    int pct = cfg_int("CRAFTED_RUMBLE");
    return pct < 0 ? 0 : pct > RUMBLE_PCT_MAX ? RUMBLE_PCT_MAX : pct;
}
// CRAFTED_RUMBLE as the HD rumble intensity 0..1: 0 at 0, 1 at 100 percent and above.
static float rumble_intensity(int pct) {
    return pct <= 0 ? 0.0f : pct >= 100 ? 1.0f : (float)pct / 100.0f;
}

// DualSense (and DualSense Edge) by Sony's USB IDs, or SDL's PS5 gamepad type.
static int pad_is_dualsense(int sdl_type, int vendor, int product) {
    if (sdl_type == SDL_GAMEPAD_TYPE_PS5) return 1;
    return (vendor & 0xffff) == 0x054c && ((product & 0xffff) == 0x0ce6 || (product & 0xffff) == 0x0df2);
}

// Reconciles the HD rumble attachments with the current player routes: every connected player's gamepad is attached
// under that player's slot, and a slot whose gamepad went away or changed device is stopped and detached. The caller
// holds rumble_io_lock, which serializes this with pad_open_dev/pad_close and the rumble thread's dispatch.
static void hd_reconcile_locked(void) {
    if (!__atomic_load_n(&hd_ready, __ATOMIC_RELAXED)) return;
    PlayerRoute r[INPUT_MAX_PLAYERS];
    current_routes(r);
    int want_dev[INPUT_MAX_PLAYERS];
    SDL_JoystickID want_id[INPUT_MAX_PLAYERS];
    for (int s = 0; s < INPUT_MAX_PLAYERS; s++) {
        want_dev[s] = r[s].has_pad ? r[s].pad_dev : -1;
        want_id[s] = want_dev[s] >= 0 ? __atomic_load_n(&pad_devs[want_dev[s]].id, __ATOMIC_ACQUIRE) : 0;
        if (hd_attached[s].id && (hd_attached[s].dev != want_dev[s] || hd_attached[s].id != want_id[s])) {
            hd_rumble_stop(s);
            hd_rumble_detach(s);
            hd_attached[s] = (HdAttach){-1, 0};
        }
    }
    for (int s = 0; s < INPUT_MAX_PLAYERS; s++) {
        if (hd_attached[s].id || !want_id[s]) continue;
        int d = want_dev[s];
        int type = __atomic_load_n(&pad_devs[d].sdl_type, __ATOMIC_RELAXED);
        int vendor = __atomic_load_n(&pad_devs[d].vendor, __ATOMIC_RELAXED);
        int product = __atomic_load_n(&pad_devs[d].product, __ATOMIC_RELAXED);
        hd_rumble_attach(s, (uint32_t)want_id[s], (uint16_t)vendor, (uint16_t)product,
                         pad_is_dualsense(type, vendor, product));
        hd_attached[s] = (HdAttach){d, want_id[s]};
    }
}

static void rumble_shutdown(void) {
    static int shut;   // atexit may call it once; a second registration must not stop the thread twice
    if (__atomic_exchange_n(&shut, 1, __ATOMIC_RELAXED)) return;
    plat_mutex_lock(&rumble_lock);
    PlatThread *t = rumble_thr;
    rumble_thr = NULL;
    rumble_stop = 1;
    plat_cond_signal(&rumble_cv);
    plat_mutex_unlock(&rumble_lock);
    if (t) plat_thread_join(t);
    plat_mutex_lock(&rumble_io_lock);
    for (int d = 0; d < INPUT_MAX_PLAYERS; d++)
        if (pad_devs[d].pad) SDL_RumbleGamepad(pad_devs[d].pad, 0, 0, 0);
    if (__atomic_load_n(&hd_ready, __ATOMIC_RELAXED)) {
        hd_rumble_stop_all();
        for (int s = 0; s < INPUT_MAX_PLAYERS; s++)
            if (hd_attached[s].id) {
                hd_rumble_detach(s);
                hd_attached[s] = (HdAttach){-1, 0};
            }
        hd_rumble_shutdown();
        __atomic_store_n(&hd_ready, 0, __ATOMIC_RELAXED);
    }
    plat_mutex_unlock(&rumble_io_lock);
}

static void rumble_worker(void *arg) {
    (void)arg;
    for (;;) {
        plat_mutex_lock(&rumble_lock);
        for (;;) {
            if (rumble_stop) break;
            if (rumble_dirty || rumble_force) break;
            uint64_t now = plat_now_ms();
            uint64_t wait = UINT64_MAX;
            if (!rumble_muted) {
                for (int s = 0; s < INPUT_MAX_PLAYERS; s++) {
                    const RumbleSlot *r = &rumble[s];
                    if (r->sent[0] || r->sent[1]) {
                        uint64_t due = r->sent_at + RUMBLE_RENEW_MS;
                        uint64_t d = due > now ? due - now : 0;
                        if (d < wait) wait = d;
                    }
                    if (r->hd_on) {
                        uint64_t due = r->hd_at + RUMBLE_RENEW_MS;
                        uint64_t d = due > now ? due - now : 0;
                        if (d < wait) wait = d;
                    }
                }
            }
            if (wait == UINT64_MAX) plat_cond_wait(&rumble_cv, &rumble_lock);
            else if (wait == 0) break;
            else plat_cond_wait_ms(&rumble_cv, &rumble_lock, (uint32_t)(wait > 1000 ? 1000 : wait));
        }
        if (rumble_stop) {
            plat_mutex_unlock(&rumble_lock);
            break;
        }
        int force = rumble_force;
        rumble_dirty = rumble_force = 0;
        int muted = rumble_muted;
        uint32_t gen = rumble_gen;
        RumbleSlot snap[INPUT_MAX_PLAYERS];
        for (int s = 0; s < INPUT_MAX_PLAYERS; s++) snap[s] = rumble[s];
        plat_mutex_unlock(&rumble_lock);

        int pct = rumble_pct_now();
        float intensity = rumble_intensity(pct);
        int hd_cfg = cfg_hd_rumble();
        int hd_ok = __atomic_load_n(&hd_ready, __ATOMIC_RELAXED);

        RumbleSlot upd[INPUT_MAX_PLAYERS];
        uint16_t send_lo[INPUT_MAX_PLAYERS] = {0}, send_hi[INPUT_MAX_PLAYERS] = {0};
        uint32_t send_ms[INPUT_MAX_PLAYERS] = {0};
        int do_send[INPUT_MAX_PLAYERS] = {0}, do_stop_hd[INPUT_MAX_PLAYERS] = {0};

        plat_mutex_lock(&rumble_io_lock);
        hd_reconcile_locked();
        // A stop-all, mute, reset or newer value landed while we waited for rumble_io_lock: drop this snapshot.
        plat_mutex_lock(&rumble_lock);
        int stale = rumble_gen != gen;
        plat_mutex_unlock(&rumble_lock);
        if (stale) {
            plat_mutex_unlock(&rumble_io_lock);
            continue;
        }
        PlayerRoute routes[INPUT_MAX_PLAYERS];
        current_routes(routes);
        uint64_t now = plat_now_ms();
        for (int s = 0; s < INPUT_MAX_PLAYERS; s++) {
            RumbleSlot st = snap[s];
            int pd = routes[s].has_pad ? routes[s].pad_dev : -1;
            SDL_Gamepad *g = pd >= 0 ? pad_devs[pd].pad : NULL;
            int active = rumble_amp(st.left.amp_low) > 0.0f || rumble_amp(st.left.amp_high) > 0.0f ||
                         rumble_amp(st.right.amp_low) > 0.0f || rumble_amp(st.right.amp_high) > 0.0f;
            int want_on = g && !muted && intensity > 0.0f && active;
            int hd_used = 0;
            if (want_on && hd_cfg && hd_ok && hd_rumble_active(s)) {
                if (hd_rumble_send(s, &st.left, &st.right, intensity)) {
                    hd_used = 1;
                    st.hd_on = 1;
                    st.hd_at = now;
                } else {
                    // The HD path could not take it: fall through to SDL rumble for this player now.
                    if (st.hd_on) do_stop_hd[s] = 1;
                    st.hd_on = 0;
                }
            }
            uint16_t v0 = 0, v1 = 0;
            if (!hd_used) {
                if (st.hd_on) {
                    do_stop_hd[s] = 1;
                    st.hd_on = 0;
                }
                if (want_on && !st.failed) {
                    v0 = rumble_strength(st.low, pct);
                    v1 = rumble_strength(st.high, pct);
                }
            }
            if (!g) {
                st.sent[0] = st.sent[1] = 0;
                st.failed = 0;
            } else {
                int was = st.sent[0] || st.sent[1];
                int on = v0 || v1;
                int moved = abs((int)v0 - (int)st.sent[0]) > RUMBLE_STEP || abs((int)v1 - (int)st.sent[1]) > RUMBLE_STEP;
                int due = on && now >= st.sent_at + RUMBLE_RENEW_MS;
                if (force || moved || (on && !was) || (!on && was) || due) {
                    send_lo[s] = v0;
                    send_hi[s] = v1;
                    send_ms[s] = on ? RUMBLE_MS : 0;
                    do_send[s] = 1;
                }
            }
            upd[s] = st;
        }
        // SDL and HD calls run under rumble_io_lock so the gamepad handles stay open; the commit follows while the
        // lock is still held, so pad_open_dev/pad_close (which take the same lock) cannot interleave.
        for (int s = 0; s < INPUT_MAX_PLAYERS; s++) {
            if (do_stop_hd[s] && hd_ok && hd_rumble_active(s)) hd_rumble_stop(s);
            if (!do_send[s]) continue;
            int pd = routes[s].has_pad ? routes[s].pad_dev : -1;
            SDL_Gamepad *g = pd >= 0 ? pad_devs[pd].pad : NULL;
            if (!g) continue;
            if (SDL_RumbleGamepad(g, (Uint16)send_lo[s], (Uint16)send_hi[s], send_ms[s])) {
                upd[s].sent_at = now;
                upd[s].sent[0] = send_lo[s];
                upd[s].sent[1] = send_hi[s];
                if (send_ms[s] && (send_lo[s] || send_hi[s])) {
                    static int logged;
                    if (!logged) {
                        logged = 1;
                        rt_log("input: first rumble, low %u high %u of 65535", send_lo[s], send_hi[s]);
                    }
                }
            } else {
                int was_failed = upd[s].failed;
                upd[s].failed = 1;
                upd[s].sent[0] = upd[s].sent[1] = 0;
                if (!was_failed)
                    rt_log("input: gamepad \"%s\" cannot rumble (%s)", SDL_GetGamepadName(g), SDL_GetError());
            }
        }
        plat_mutex_lock(&rumble_lock);
        for (int s = 0; s < INPUT_MAX_PLAYERS; s++) {
            rumble[s].sent[0] = upd[s].sent[0];
            rumble[s].sent[1] = upd[s].sent[1];
            rumble[s].sent_at = upd[s].sent_at;
            rumble[s].failed = upd[s].failed;
            rumble[s].hd_on = upd[s].hd_on;
            rumble[s].hd_at = upd[s].hd_at;
        }
        plat_mutex_unlock(&rumble_lock);
        plat_mutex_unlock(&rumble_io_lock);
    }
}

// rumble_lock held: wakes the background rumble thread (started on first call) without blocking on HID/XInput.
static void rumble_push(int force) {
    if (!rumble_thr && !rumble_stop) {
        rumble_thr = plat_thread_new_ex(rumble_worker, NULL, "rumble", 128u << 10);
        if (rumble_thr) atexit(rumble_shutdown);
    }
    if (force) rumble_force = 1;
    rumble_dirty = 1;
    plat_cond_signal(&rumble_cv);
}

// rumble_lock held: a gamepad was opened or closed, so no SDL strength is known to be in effect on any slot.
static void rumble_reset(void) {
    for (int s = 0; s < INPUT_MAX_PLAYERS; s++) {
        rumble[s].sent[0] = rumble[s].sent[1] = 0;
        rumble[s].sent_at = 0;
        rumble[s].failed = 0;
    }
    rumble_gen++;
}

// rumble_lock held: 1 when any player slot has a gamepad open.
static int rumble_any_pad(void) {
    for (int d = 0; d < INPUT_MAX_PLAYERS; d++)
        if (pad_devs[d].pad) return 1;
    return 0;
}

void input_player_rumble(int slot, const HdRumbleValue *left, const HdRumbleValue *right) {
    if (slot < 0 || slot >= INPUT_MAX_PLAYERS) return;
    HdRumbleValue l = left ? *left : (HdRumbleValue){0, 0, 0, 0};
    HdRumbleValue r = right ? *right : (HdRumbleValue){0, 0, 0, 0};
    l.amp_low = rumble_amp(l.amp_low);
    l.amp_high = rumble_amp(l.amp_high);
    r.amp_low = rumble_amp(r.amp_low);
    r.amp_high = rumble_amp(r.amp_high);
    float low = fmaxf(l.amp_low, r.amp_low), high = fmaxf(l.amp_high, r.amp_high);
    int active = low > 0.0f || high > 0.0f;
    plat_mutex_lock(&rumble_lock);
    RumbleSlot *rs = &rumble[slot];
    int was_active = rs->low > 0.0f || rs->high > 0.0f;
    rs->left = l;
    rs->right = r;
    rs->low = low;
    rs->high = high;
    rumble_gen++;
    if (rumble_any_pad() && (active || was_active || rs->sent[0] || rs->sent[1] || rs->hd_on)) rumble_push(0);
    plat_mutex_unlock(&rumble_lock);
}

void input_rumble(float low, float high) {
    HdRumbleValue v = {low, 0.0f, high, 0.0f};
    input_player_rumble(0, &v, &v);
}

void input_rumble_stop_all(void) {
    plat_mutex_lock(&rumble_lock);
    for (int s = 0; s < INPUT_MAX_PLAYERS; s++) {
        rumble[s].left = (HdRumbleValue){0, 0, 0, 0};
        rumble[s].right = (HdRumbleValue){0, 0, 0, 0};
        rumble[s].low = rumble[s].high = 0.0f;
    }
    rumble_gen++;
    if (rumble_any_pad()) rumble_push(1);
    plat_mutex_unlock(&rumble_lock);
    // Stop the hardware too, after any in-flight dispatch, so it is silent the moment this returns.
    plat_mutex_lock(&rumble_io_lock);
    for (int d = 0; d < INPUT_MAX_PLAYERS; d++)
        if (pad_devs[d].pad) SDL_RumbleGamepad(pad_devs[d].pad, 0, 0, 0);
    if (__atomic_load_n(&hd_ready, __ATOMIC_RELAXED)) hd_rumble_stop_all();
    plat_mutex_unlock(&rumble_io_lock);
}

const char *input_rumble_backend_name(int slot) {
    if (slot < 0 || slot >= INPUT_MAX_PLAYERS) return "none";
    if (input_player_pad_id(slot) == 0) return "none";
    if (cfg_hd_rumble() && __atomic_load_n(&hd_ready, __ATOMIC_RELAXED) && hd_rumble_active(slot)) return "hd";
    return "sdl";
}

void input_apply_rumble(void) {
    int pct = rumble_pct_now();
    plat_mutex_lock(&rumble_lock);
    int busy = 0;
    for (int s = 0; s < INPUT_MAX_PLAYERS; s++)
        if (rumble[s].sent[0] || rumble[s].sent[1] || rumble[s].hd_on || rumble[s].low > 0.0f ||
            rumble[s].high > 0.0f)
            busy = 1;
    rumble_gen++;
    if (rumble_any_pad() && (busy || rumble_thr)) rumble_push(1);
    plat_mutex_unlock(&rumble_lock);
    rt_log("input: rumble %d%%", pct);
}

static void rumble_mute(int on) {
    plat_mutex_lock(&rumble_lock);
    rumble_muted = on;
    rumble_gen++;
    if (rumble_any_pad()) rumble_push(1);
    plat_mutex_unlock(&rumble_lock);
}

// ---- the keyboard (written on the window thread; the default map is in docs/building.md)
static uint8_t key_down[SDL_SCANCODE_COUNT];   // window thread only
static uint32_t key_act[SDL_SCANCODE_COUNT];   // window thread only: each key's NpadButton bits (input_apply_bindings)
static volatile uint64_t key_buttons;
static volatile int32_t key_stick[4];          // lx, ly, rx, ry

// A stick from its four direction bits (left, up, right, down from bit 0 of d)
static void key_axes(uint32_t d, int32_t *x, int32_t *y) {
    int dx = (int)(d >> 2 & 1) - (int)(d & 1), dy = (int)(d >> 1 & 1) - (int)(d >> 3 & 1);
    int32_t m = dx && dy ? KEY_DIAG : NPAD_STICK_MAX;
    *x = dx * m;
    *y = dy * m;
}

static void keys_publish(void) {
    uint32_t m = 0;
    for (int s = 0; s < SDL_SCANCODE_COUNT; s++)
        if (key_down[s]) m |= key_act[s];
    int32_t v[4];
    key_axes(m >> 16 & 15, &v[0], &v[1]);
    key_axes(m >> 20 & 15, &v[2], &v[3]);
    __atomic_store_n(&key_buttons, m & BUTTON_BITS, __ATOMIC_RELAXED);
    for (int i = 0; i < 4; i++) __atomic_store_n(&key_stick[i], v[i], __ATOMIC_RELAXED);
}

uint64_t input_event_buttons(const SDL_Event *e) {
    if (e->type == SDL_EVENT_KEY_DOWN && e->key.scancode > 0 && e->key.scancode < SDL_SCANCODE_COUNT)
        return key_act[e->key.scancode];
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e->gbutton.button < SDL_GAMEPAD_BUTTON_COUNT)
        return __atomic_load_n(&pad_act[e->gbutton.button], __ATOMIC_RELAXED);
    return 0;
}

void input_apply_bindings(void) {
    uint64_t pa[BIND_PAD_CODES] = {0};
    memset(key_act, 0, sizeof key_act);
    int changed = 0;
    for (int a = 0; a < ACT_N; a++)
        for (int dev = BIND_KEY; dev <= BIND_PAD; dev++) {
            if (dev == BIND_PAD && !input_action_has_pad(a)) continue;
            const char *v = cfg_get(input_bind_cfg(a, dev));
            int ok = 0;
            if (v) bind_parse(dev, v, &ok);
            if (v && !ok) rt_log("input: %s=%s is not a binding (key or gamepad names separated by commas, or none); "
                                 "the default stays", input_bind_cfg(a, dev), v);
            int32_t packed = input_bind_get(a, dev);
            changed += packed != input_bind_default(a, dev);
            for (int k = 0; k < BIND_MAX; k++) {
                int c = bind_code(packed, k);
                if (c < 0) continue;
                if (dev == BIND_KEY && c < SDL_SCANCODE_COUNT) key_act[c] |= 1u << acts[a].bit;
                if (dev == BIND_PAD && c < BIND_PAD_CODES) pa[c] |= 1ull << acts[a].bit;
            }
        }
    for (int i = 0; i < BIND_PAD_CODES; i++) __atomic_store_n(&pad_act[i], pa[i], __ATOMIC_RELAXED);
    keys_publish();
    rt_log("input: bindings in effect, %d changed from the defaults", changed);
}

// ---- SDL (window thread)
// CRAFTED_BACKGROUND_INPUT: 1 lets SDL deliver gamepad events while the window is in the background. SDL drops them
// there by default; its SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS may be set at any time, so the menu's Apply calls
// this too. The game hears the presses only while it runs out of focus, which CRAFTED_ASSUME_FOCUS=1 (the default)
// gives.
static volatile int32_t background;
void input_apply_background(void) {
    int on = cfg_bool("CRAFTED_BACKGROUND_INPUT") && cfg_bool("CRAFTED_ASSUME_FOCUS");
    plat_xchg32(&background, on);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, on ? "1" : "0");
    rt_log("input: gamepad %s while the window is in the background", on ? "read" : "ignored");
}

void input_sdl_init(void) {
    input_apply_bindings();
    input_apply_rumble();
    input_apply_sticks();
    input_apply_camera();
    input_apply_background();   // before the gamepad subsystem, for joystick back ends that read it once at init
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        rt_log("input: SDL gamepad init failed (%s); keyboard only", SDL_GetError());
        return;
    }
    hd_rumble_init();
    __atomic_store_n(&hd_ready, 1, __ATOMIC_RELAXED);
    atexit(rumble_shutdown);   // stops the rumble thread, every motor and HD rumble at exit (idempotent)
    // SDL_EVENT_GAMEPAD_ADDED follows for the gamepads already connected
    int n = 0;
    SDL_free(SDL_GetGamepads(&n));
    rt_log("input: SDL gamepads, %d connected; keyboard while the window has the focus", n);
    input_select_controller();
}

void input_sdl_event(const SDL_Event *e) {
    switch (e->type) {
    case SDL_EVENT_GAMEPAD_ADDED: input_select_controller(); break;
    case SDL_EVENT_GAMEPAD_REMOVED: pad_close(e->gdevice.which); input_select_controller(); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (mouse_enabled && e->button.button == SDL_BUTTON_RIGHT) {
            SDL_Window *win = SDL_GetWindowFromID(e->button.windowID);
            if (win && SDL_GetKeyboardFocus() == win && SDL_SetWindowRelativeMouseMode(win, true)) mouse_window = win;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e->button.button == SDL_BUTTON_RIGHT) camera_release();
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (mouse_window) {
            plat_mutex_lock(&motion_lock);
            motion.dx += e->motion.xrel;
            motion.dy -= e->motion.yrel;
            plat_mutex_unlock(&motion_lock);
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP: {
        int d = pad_dev_of(e->gbutton.which);
        if (d >= 0 && e->gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) {
            uint64_t bit = 1ull << e->gbutton.button;
            if (e->gbutton.down) {
                __atomic_or_fetch(&pad_devs[d].held, bit, __ATOMIC_RELAXED);
                uint64_t bits = pad_bits(bit);
                int ps = player_of_pad_dev(d);
                if (ps >= 0) {
                    __atomic_or_fetch(&slot_pressed[ps], bits, __ATOMIC_RELAXED);
                    __atomic_or_fetch(&page_pressed, bits, __ATOMIC_RELAXED);
                }
            } else {
                __atomic_and_fetch(&pad_devs[d].held, ~bit, __ATOMIC_RELAXED);
            }
        }
        break;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        int d = pad_dev_of(e->gaxis.which);
        if (d >= 0 && e->gaxis.axis < SDL_GAMEPAD_AXIS_COUNT)
            __atomic_store_n(&pad_devs[d].axis[e->gaxis.axis], e->gaxis.value, __ATOMIC_RELAXED);
        break;
    }
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (e->key.repeat || e->key.scancode <= 0 || e->key.scancode >= SDL_SCANCODE_COUNT) break;
        key_down[e->key.scancode] = e->type == SDL_EVENT_KEY_DOWN;
        if (e->type == SDL_EVENT_KEY_DOWN) {
            uint64_t bits = key_act[e->key.scancode] & BUTTON_BITS;
            int ks = keyboard_slot_now();
            __atomic_or_fetch(&slot_pressed[ks], bits, __ATOMIC_RELAXED);
            __atomic_or_fetch(&page_pressed, bits, __ATOMIC_RELAXED);
        }
        keys_publish();
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:   // the key-ups (and without background input the button releases) go elsewhere
        input_release(background);
        rumble_mute(!background);
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        pad_resync();
        rumble_mute(0);
        break;
    }
}

void input_release(int resync) {
    camera_release();
    plat_mutex_lock(&latch_lock);
    for (int i = 0; i < INPUT_MAX_PLAYERS; i++) {
        latch[i] = 0;
        latch_left[i] = 0;
        __atomic_store_n(&slot_pressed[i], 0, __ATOMIC_RELAXED);
    }
    __atomic_store_n(&page_pressed, 0, __ATOMIC_RELAXED);
    plat_mutex_unlock(&latch_lock);
    memset(key_down, 0, sizeof key_down);
    keys_publish();
    if (resync) pad_resync();
    else pad_clear();
}

// ---- the input script
typedef struct {
    uint64_t first, last, buttons;
    int has_stick[2], key;   // key: KEY='s scancode, 0 for none
    int32_t stick[2][2];
    char *text, *shot;       // shot: SHOT='s name
    int slot;                // player slot 0..3 (P1..P4); default 0
} ScriptLine;
static ScriptLine *script;
static int script_n;
static volatile uint64_t frame;   // the game's latest present

static const struct { const char *name; uint64_t bit; } script_names[] = {
    {"A", NPAD_A}, {"B", NPAD_B}, {"X", NPAD_X}, {"Y", NPAD_Y}, {"L", NPAD_L}, {"R", NPAD_R}, {"ZL", NPAD_ZL},
    {"ZR", NPAD_ZR}, {"PLUS", NPAD_PLUS}, {"MINUS", NPAD_MINUS}, {"LSTICK", NPAD_STICK_L}, {"RSTICK", NPAD_STICK_R},
    {"UP", NPAD_UP}, {"DOWN", NPAD_DOWN}, {"LEFT", NPAD_LEFT}, {"RIGHT", NPAD_RIGHT},
};

static int32_t script_axis(double v) {
    if (v < -1) v = -1;
    if (v > 1) v = 1;
    return (int32_t)lrint(v * NPAD_STICK_MAX);
}

static void script_token(ScriptLine *l, const char *tok, const char *path, int ln) {
    for (size_t i = 0; i < sizeof script_names / sizeof *script_names; i++)
        if (!strcmp(tok, script_names[i].name)) {
            l->buttons |= script_names[i].bit;
            return;
        }
    double x, y;
    char end;
    if ((tok[0] == 'L' || tok[0] == 'R') && tok[1] == 'S' && tok[2] == '=' &&
        sscanf(tok + 3, "%lf,%lf%c", &x, &y, &end) == 2) {
        int s = tok[0] == 'R';
        l->has_stick[s] = 1;
        l->stick[s][0] = script_axis(x);
        l->stick[s][1] = script_axis(y);
        return;
    }
    if (!strncmp(tok, "KEY=", 4)) {
        l->key = SDL_GetScancodeFromName(tok + 4);
        if (l->key <= 0) rt_fatal("input: %s line %d: \"%s\" is not an SDL key name", path, ln, tok + 4);
        return;
    }
    if (!strncmp(tok, "SHOT=", 5) && tok[5]) {
        l->shot = strdup(tok + 5);
        return;
    }
    rt_fatal("input: %s line %d: unknown input \"%s\"", path, ln, tok);
}

// A "P1:" .. "P4:" prefix at the start of a token or line: the slot index, or -1.
static int script_slot_prefix(const char *s, char **rest) {
    if ((s[0] == 'P' || s[0] == 'p') && s[1] >= '1' && s[1] <= (char)('0' + INPUT_MAX_PLAYERS) && s[2] == ':') {
        if (rest) *rest = (char *)s + 3;
        return s[1] - '1';
    }
    return -1;
}

void input_script_load(const char *path) {
    FILE *f = plat_fopen(path, "r");
    if (!f) rt_fatal("input: cannot open the input script %s", path);
    char buf[512];
    int ln = 0, cap = 0;
    while (fgets(buf, sizeof buf, f)) {
        ln++;
        char *hash = strchr(buf, '#');
        if (hash) *hash = 0;
        buf[strcspn(buf, "\r\n")] = 0;
        char *p = buf + strspn(buf, " \t");
        if (!*p) continue;
        ScriptLine l = {0};
        int line_slot = -1;
        char *rest = NULL;
        int ps = script_slot_prefix(p, &rest);
        if (ps >= 0) {
            line_slot = ps;
            p = rest + strspn(rest, " \t");
        }
        char *end;
        l.first = strtoull(p, &end, 10);
        if (end == p || !l.first) rt_fatal("input: %s line %d: expected a present number from 1", path, ln);
        l.last = l.first;
        if (*end == '-') {
            p = end + 1;
            l.last = strtoull(p, &end, 10);
            if (end == p || l.last < l.first) rt_fatal("input: %s line %d: bad present range", path, ln);
        }
        if (*end != ' ' && *end != '\t') rt_fatal("input: %s line %d: expected inputs after the presents", path, ln);
        char *tokens = end + strspn(end, " \t");
        l.text = strdup(tokens);
        int slot = line_slot, plain_seen = 0, prefix_seen = 0;
        int line_prefixed = line_slot >= 0;
        for (char *t = tokens; *t; t += strspn(t, " \t")) {
            char *e = t + strcspn(t, " \t");
            char c = *e;
            *e = 0;
            char *after = NULL;
            int ts = script_slot_prefix(t, &after);
            char *tok = t;
            if (ts >= 0) {
                if (line_prefixed) {
                    if (slot != ts) rt_fatal("input: %s line %d: mixed players in one entry", path, ln);
                } else {
                    if (plain_seen) rt_fatal("input: %s line %d: mixed players in one entry", path, ln);
                    if (slot >= 0 && slot != ts) rt_fatal("input: %s line %d: mixed players in one entry", path, ln);
                    slot = ts;
                }
                if (*after) {
                    prefix_seen = 1;
                    tok = after;
                } else {
                    // A bare "P2:" token selects the player for the rest of the entry.
                    line_prefixed = 1;
                    prefix_seen = 0;
                    tok = after;
                }
            } else {
                if (!line_prefixed && prefix_seen) rt_fatal("input: %s line %d: mixed players in one entry", path, ln);
                plain_seen = 1;
            }
            if (*tok) script_token(&l, tok, path, ln);
            if (!c) break;
            t = e + 1;
        }
        l.slot = slot < 0 ? 0 : slot;
        if (l.slot > 0) __atomic_store_n(&script_slot_used[l.slot], 1, __ATOMIC_RELAXED);
        if (script_n == cap) {
            cap = cap ? cap * 2 : 16;
            script = realloc(script, (size_t)cap * sizeof *script);
            if (!script) rt_fatal("input: out of memory");
        }
        script[script_n++] = l;
    }
    fclose(f);
    rt_log("input: script %s, %d entries", path, script_n);
}

// A script key's press or release, queued for the window thread as SDL's own keyboard events are
static void script_key(int scancode, int down) {
    SDL_Event e = {.key = {.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP, .timestamp = SDL_GetTicksNS(),
                           .scancode = (SDL_Scancode)scancode, .down = down != 0}};
    e.key.key = SDL_GetKeyFromScancode(e.key.scancode, SDL_KMOD_NONE, false);
    if (!SDL_PushEvent(&e)) rt_log("input: script key %s not queued: %s", SDL_GetScancodeName(e.key.scancode), SDL_GetError());
}

void input_frame(uint64_t n) {
    if (__atomic_load_n(&motion_enabled, __ATOMIC_RELAXED)) camera_frame(plat_now_ns());
    __atomic_store_n(&frame, n, __ATOMIC_RELAXED);
    for (int i = 0; i < script_n; i++) {
        const ScriptLine *l = &script[i];
        if (l->first == n) {
            if (l->slot > 0) rt_log("input: script present %llu: P%d: %s", (unsigned long long)n, l->slot + 1, l->text);
            else rt_log("input: script present %llu: %s", (unsigned long long)n, l->text);
        }
        if (l->key && l->first == n) script_key(l->key, 1);
        if (l->key && l->last + 1 == n) script_key(l->key, 0);
        if (l->shot && l->first == n) {
            const char *dir = cfg_get("CRAFTED_SHOTS_DIR");
            char path[1024];
            snprintf(path, sizeof path, "%s%s%s.png", dir ? dir : "", dir ? "/" : "", l->shot);
            if (gfx_present_shot_pending()) rt_log("input: script shot %s skipped: the last one is not saved yet", path);
            else {
                rt_log("input: script shot %s at present %llu t_ns %llu", path, (unsigned long long)n,
                       (unsigned long long)plat_now_ns());
                gfx_present_shot(path);
            }
        }
    }
}

// ---- the merged state
static void stick_dirs(int32_t x, int32_t y, uint64_t base, uint64_t *b) {
    if (x < -STICK_DIR_AT) *b |= base << 0;
    if (y > STICK_DIR_AT) *b |= base << 1;
    if (x > STICK_DIR_AT) *b |= base << 2;
    if (y < -STICK_DIR_AT) *b |= base << 3;
}

// SDL's axis pair (+y down, -32768..32767) to nn::hid's (+y up, within the circle of NPAD_STICK_MAX)
static void pad_stick(int dev, int ax, int ay, int32_t *x, int32_t *y) {
    const volatile int32_t *axis = pad_devs[dev].axis;
    float fx = __atomic_load_n(&axis[ax], __ATOMIC_RELAXED) / 32767.0f;
    float fy = -__atomic_load_n(&axis[ay], __ATOMIC_RELAXED) / 32767.0f;
    float m = sqrtf(fx * fx + fy * fy);
    float dead = __atomic_load_n(&dead_pct[ax == SDL_GAMEPAD_AXIS_RIGHTX], __ATOMIC_RELAXED) / 100.0f;
    if (m <= dead) {
        *x = *y = 0;
        return;
    }
    float k = (fminf(m, 1.0f) - dead) / (1.0f - dead) / m;
    *x = (int32_t)lrintf(fx * k * NPAD_STICK_MAX);
    *y = (int32_t)lrintf(fy * k * NPAD_STICK_MAX);
}

uint64_t input_take_pressed(uint64_t mask) {
    return __atomic_fetch_and(&page_pressed, ~mask, __ATOMIC_RELAXED) & mask;
}

static void player_read_state(int slot, InputState *out) {
    *out = (InputState){0};
    if (slot < 0 || slot >= INPUT_MAX_PLAYERS) return;
    PlayerRoute r[INPUT_MAX_PLAYERS];
    current_routes(r);
    if (r[slot].source == INPUT_PLAYER_NONE) {
        plat_mutex_lock(&latch_lock);
        latch[slot] = 0;
        latch_left[slot] = 0;
        __atomic_store_n(&slot_pressed[slot], 0, __ATOMIC_RELAXED);
        plat_mutex_unlock(&latch_lock);
        return;
    }
    uint64_t b = 0;
    int32_t s[2][2] = {{0, 0}, {0, 0}};
    // P1 always reads device 0's state atoms, as the 1P path did before any gamepad was open.
    int pd = slot == 0 ? 0 : (r[slot].has_pad ? r[slot].pad_dev : -1);
    if (pd >= 0 && pd < INPUT_MAX_PLAYERS) {
        uint64_t held = __atomic_load_n(&pad_devs[pd].held, __ATOMIC_RELAXED);
        if (__atomic_load_n(&pad_devs[pd].axis[SDL_GAMEPAD_AXIS_LEFT_TRIGGER], __ATOMIC_RELAXED) > TRIGGER_DOWN)
            held |= 1ull << BIND_PAD_LTRIGGER;
        if (__atomic_load_n(&pad_devs[pd].axis[SDL_GAMEPAD_AXIS_RIGHT_TRIGGER], __ATOMIC_RELAXED) > TRIGGER_DOWN)
            held |= 1ull << BIND_PAD_RTRIGGER;
        b |= pad_bits(held);
        pad_stick(pd, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, &s[0][0], &s[0][1]);
        pad_stick(pd, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, &s[1][0], &s[1][1]);
    }
    int pct = __atomic_load_n(&stick_pct, __ATOMIC_RELAXED);
    if (pct != 100) {
        s[1][0] = s[1][0] * pct / 100;
        s[1][1] = s[1][1] * pct / 100;
    }
    if (r[slot].keyboard) {
        b |= __atomic_load_n(&key_buttons, __ATOMIC_RELAXED);
        for (int i = 0; i < 2; i++)
            if (!s[i][0] && !s[i][1]) {   // the keyboard's when the gamepad's stick rests
                s[i][0] = __atomic_load_n(&key_stick[i * 2], __ATOMIC_RELAXED);
                s[i][1] = __atomic_load_n(&key_stick[i * 2 + 1], __ATOMIC_RELAXED);
            }
    }
    if (slot == 0 && (pct != 100 || __atomic_load_n(&motion_enabled, __ATOMIC_RELAXED)))
        camera_stick(&s[1][0], &s[1][1], plat_now_ns());
    int axes = __atomic_load_n(&invert_right, __ATOMIC_RELAXED);
    if (axes & 1) s[1][0] = -s[1][0];
    if (axes & 2) s[1][1] = -s[1][1];
    plat_mutex_lock(&latch_lock);
    uint64_t p = __atomic_exchange_n(&slot_pressed[slot], 0, __ATOMIC_RELAXED);
    if (p) latch[slot] |= p, latch_left[slot] = LATCH_POLLS;
    b |= latch[slot];
    if (latch_left[slot] && !--latch_left[slot]) latch[slot] = 0;
    plat_mutex_unlock(&latch_lock);
    uint64_t n = __atomic_load_n(&frame, __ATOMIC_RELAXED);
    for (int i = 0; i < script_n; i++) {
        const ScriptLine *l = &script[i];
        if (l->slot != slot || n < l->first || n > l->last) continue;
        b |= l->buttons;
        for (int k = 0; k < 2; k++)
            if (l->has_stick[k]) s[k][0] = l->stick[k][0], s[k][1] = l->stick[k][1];
    }
    stick_dirs(s[0][0], s[0][1], NPAD_STICK_L_DIRS, &b);
    stick_dirs(s[1][0], s[1][1], NPAD_STICK_R_DIRS, &b);
    *out = (InputState){b, s[0][0], s[0][1], s[1][0], s[1][1]};
}

void input_player_poll(int slot, InputState *out) {
    if (out) player_read_state(slot, out);
}

void input_player_read(int slot, uint64_t *buttons, int32_t *lx, int32_t *ly, int32_t *rx, int32_t *ry) {
    InputState st;
    player_read_state(slot, &st);
    if (buttons) *buttons = st.buttons;
    if (lx) *lx = st.lx;
    if (ly) *ly = st.ly;
    if (rx) *rx = st.rx;
    if (ry) *ry = st.ry;
}

void input_poll(InputState *out) {
    if (out) player_read_state(0, out);
}
