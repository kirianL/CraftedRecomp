// Host input for up to four local players (runtime/input.c): SDL3 gamepads, the keyboard and an input script, merged
// into Switch npad states that ov_hid.c hands the game. Player 1 keeps the 1P API and behavior.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "hd_rumble.h"

union SDL_Event;

// nn::hid::NpadButton bits
enum {
    NPAD_A = 1u << 0, NPAD_B = 1u << 1, NPAD_X = 1u << 2, NPAD_Y = 1u << 3,
    NPAD_STICK_L = 1u << 4, NPAD_STICK_R = 1u << 5, NPAD_L = 1u << 6, NPAD_R = 1u << 7,
    NPAD_ZL = 1u << 8, NPAD_ZR = 1u << 9, NPAD_PLUS = 1u << 10, NPAD_MINUS = 1u << 11,
    NPAD_LEFT = 1u << 12, NPAD_UP = 1u << 13, NPAD_RIGHT = 1u << 14, NPAD_DOWN = 1u << 15,
    // StickLLeft, StickLUp, StickLRight, StickLDown, then the same for the right stick: set from the stick positions
    NPAD_STICK_L_DIRS = 1u << 16,
    NPAD_STICK_R_DIRS = 1u << 20,
};
#define NPAD_STICK_MAX 32767   // nn::hid::AnalogStickMax; +y is up

typedef struct { uint64_t buttons; int32_t lx, ly, rx, ry; } InputState;

// ---- players (slots 0..3 = P1..P4; any thread, atomics)
#define INPUT_MAX_PLAYERS 4
// The source of a player slot. TEST is the CRAFTED_TEST_P2=1 / input-script P2: hook used by automated runs; it
// reads as no source in the default setup.
enum { INPUT_PLAYER_NONE = 0, INPUT_PLAYER_GAMEPAD, INPUT_PLAYER_KEYBOARD, INPUT_PLAYER_TEST };
// 1 when slot has a connected input source now; 0 for a slot out of range or disabled.
// P1 is connected while it has a gamepad or the keyboard; P2..P4 are connected from a second..fourth SDL gamepad,
// from the keyboard on P2 when CRAFTED_P2_INPUT=keyboard, or from the test hook below.
int input_player_connected(int slot);
// How many of the four player slots are connected now (1 in a 1P setup).
int input_connected_count(void);
// The slot's merged state now, with the same meaning as input_poll's for P1. Any pointer may be NULL. A
// disconnected slot reads as zero until its input comes back. The input script's P1..P4: entries apply to their slot.
void input_player_read(int slot, uint64_t *buttons, int32_t *lx, int32_t *ly, int32_t *rx, int32_t *ry);
// The same into an InputState (out may be NULL).
void input_player_poll(int slot, InputState *out);
// The slot's source (INPUT_PLAYER_*), SDL gamepad instance ID (0 without a gamepad) and controller family
// (INPUT_PAD_KIND_* from below, NONE without a gamepad).
int input_player_source(int slot);
int input_player_pad_id(int slot);
int input_player_pad_kind(int slot);
// CRAFTED_P2_INPUT (cfg.h): auto gives P2 the second SDL gamepad when two or more are connected, and leaves the
// keyboard with P1 otherwise; keyboard routes the keyboard only to P2 and reports it connected; gamepad gives P2
// only a second SDL gamepad; off keeps strictly 1P. CRAFTED_TEST_P2=1, or P2: entries in --input-script, make P2
// connected with the script's P2 input for automated tests without a second device (both off in a normal run).

// The merged state of P1 now, from any thread (the game's polling threads through ov_hid.c). Same as
// input_player_read(0, ...).
void input_poll(InputState *out);
// Any thread: the buttons of mask (NpadButton bits) pressed on the gamepad or the keyboard since the last call, which
// are then cleared; input_poll's reading is not changed. The PC Settings page (settings_page.c) takes L and R with it.
// The input script's button names do not reach it, its KEY= presses do.
uint64_t input_take_pressed(uint64_t mask);
// main.c: --input-script FILE, before the boot. Lines are "[P<n>:] FIRST[-LAST] [P<n>:]NAME..." (see input.c),
// fatal on a bad line. An entry without a P<n>: prefix is P1's.
void input_script_load(const char *path);
// boot.c rt_frame_presented: the game's nth present (from 1), the clock of the input script.
void input_frame(uint64_t n);

// gfx_window_sdl.c, on the window thread: after SDL video is up (opens the gamepad subsystem), and every event.
void input_sdl_init(void);
void input_sdl_event(const union SDL_Event *e);
// Window thread: reads CRAFTED_BACKGROUND_INPUT and has SDL deliver gamepad events in the background or not (at
// input_sdl_init, and the PC Settings page's Apply).
void input_apply_background(void);
void input_apply_sticks(void);
void input_apply_camera(void);
void input_select_controller(void);
int input_selected_event(const union SDL_Event *e);
// ---- rumble: the game's vibration (ov_hid.c) per player slot (0..3 = P1..P4)
// Any thread: one player's vibration now, the controller's left and right motors (amplitudes 0..1, frequencies in Hz;
// NULL is zero). A DualSense with HD rumble active and CRAFTED_HD_RUMBLE=auto gets hd_rumble_send; every other gamepad
// (or CRAFTED_HD_RUMBLE=off, or a failed HD send) gets SDL_RumbleGamepad on that player's gamepad, both scaled by
// CRAFTED_RUMBLE. None of these block on HID or USB: the rumble thread dispatches.
void input_player_rumble(int slot, const HdRumbleValue *left, const HdRumbleValue *right);
// Any thread: the controller's vibration now for player 1 as the amplitudes (0..1) of its low (160 Hz) and high
// (320 Hz) bands (the old 1P entry point; both controller halves get them).
void input_rumble(float low, float high);
// Any thread: stops every player's rumble now, HD and SDL: focus loss, pause, shutdown.
void input_rumble_stop_all(void);
// Any thread: the backend that handles slot's rumble now: "hd" (DualSense HD rumble), "sdl" (standard SDL rumble) or
// "none" (no gamepad on that slot). Does not touch SDL or HID.
const char *input_rumble_backend_name(int slot);
// Window thread: reads CRAFTED_RUMBLE, the strength in percent, 0 for none (input_sdl_init, the menu's Apply).
void input_apply_rumble(void);
// menu.c, window thread: lets go of every key and gamepad button and stick (as losing the focus); resync 1 then reads
// the gamepad's state again (as regaining it).
void input_release(int resync);

// ---- bindings: the keys and gamepad buttons of each Switch input (the PC Settings page's Controls tab)
// An action is one Switch button or one direction of a stick, numbered in the menu's order. Each has up to BIND_MAX
// keys (settings.ini CRAFTED_KEY_<NAME>) and, for a button, up to BIND_MAX gamepad inputs (CRAFTED_PAD_<NAME>).
// A binding is packed in an int32: code k + 1 in bits 10k..10k+9, 0 for no code. A key's code is its SDL scancode,
// a gamepad input's an SDL_GamepadButton or BIND_PAD_LTRIGGER / BIND_PAD_RTRIGGER.
enum { BIND_KEY, BIND_PAD };
#define BIND_MAX 2
#define BIND_PAD_LTRIGGER 32
#define BIND_PAD_RTRIGGER 33
#define BIND_PAD_CODES 34
#define INPUT_ACTIONS 24   // input_action_count()
int input_action_count(void);
const char *input_action_label(int a);   // "A", "L STICK UP", ...
int input_action_has_pad(int a);         // a button: gamepad inputs bind to it; the sticks' directions are the sticks'
const char *input_bind_cfg(int a, int dev);   // the setting's name: CRAFTED_KEY_<NAME> or CRAFTED_PAD_<NAME>
// The binding in use (settings, else the default), and the default.
int32_t input_bind_get(int a, int dev);
int32_t input_bind_default(int a, int dev);
// 1 when the menu may capture code for a binding on dev: not F1, F11 or Escape (the menu's own, Escape cancels a
// capture), not the gamepad's Guide (the menu's too). A default may still hold Escape.
int input_bind_code_ok(int dev, int code);
// The binding as Map controls shows it ("RETURN / SPACE", "NONE"), cut to max_chars.
void input_bind_text(int dev, int32_t packed, char *buf, size_t cap, int max_chars);
// The host page's hint for switching tabs (menu.c): the open gamepad's shoulder buttons by its type ("L1/R1", "LB/RB",
// "L / R"), the keys Q / E without one. At most as wide as "Q / E", which fits beside the Debug tab.
const char *input_shoulder_text(void);
// ---- gamepad kind and glyph style: which pad is open, and which controller glyphs the host shows
// The physical kind of the open gamepad (input_pad_kind): NONE with no pad, GENERIC for an unclassified one, and
// LEGIONGO for a Lenovo Legion Go / Legion Go 2 controller (detected by Lenovo's USB IDs or its name; in generic
// XInput mode without those identifiers it reports as XBOX). Legion Go uses the Xbox glyph style in auto mode.
enum { INPUT_PAD_KIND_NONE = 0, INPUT_PAD_KIND_XBOX, INPUT_PAD_KIND_DUALSENSE, INPUT_PAD_KIND_SWITCH,
       INPUT_PAD_KIND_STEAMDECK, INPUT_PAD_KIND_GENERIC, INPUT_PAD_KIND_LEGIONGO };
// The glyph style in effect (input_glyph_style): CRAFTED_GLYPHS, or AUTO to follow the open gamepad (Switch
// glyphs with no gamepad). The resolved style is never AUTO.
enum { INPUT_GLYPH_AUTO = 0, INPUT_GLYPH_XBOX, INPUT_GLYPH_DUALSENSE, INPUT_GLYPH_SWITCH, INPUT_GLYPH_STEAMDECK,
       INPUT_GLYPH_GENERIC };
// Any thread: the physical kind of the currently open gamepad (atomics; updated when a pad opens, closes or is
// switched). Does not touch SDL.
int input_pad_kind(void);
// Any thread: the glyph style in effect, never AUTO. Reads CRAFTED_GLYPHS on every call: auto, xbox, dualsense,
// switch, steamdeck, generic (any case; aliases xboxone/xinput, ps/ps4/ps5/playstation/dualshock,
// nintendo/pro, deck/valve, none); empty or unknown is auto. With auto, an open gamepad gives its kind's style
// (GENERIC when unclassified, XBOX for a Legion Go), and no gamepad gives SWITCH. A manual value wins with or without
// a gamepad.
int input_glyph_style(void);
// The names used in logs and settings: "none", "xbox", "dualsense", "switch", "steamdeck", "generic", "legiongo";
// and "auto" for INPUT_GLYPH_AUTO, else the same names. Never NULL.
const char *input_pad_kind_name(int kind);
const char *input_glyph_style_name(int style);
// Window thread: the Switch buttons and stick directions (NpadButton bits, the stick directions from bit 16) a key or
// gamepad button press is bound to, 0 for other events. The F1 panel and the host page read the game's A, B, X, L, R
// and directions with it, so they follow the player's bindings.
uint64_t input_event_buttons(const union SDL_Event *e);
// The host page's name for action a in its button hints: the Switch button's ("A") with a gamepad open, as the game's hints, else the first key
// bound to it ("Return").
const char *input_button_hint(int a, char *buf, size_t cap);
enum { INPUT_ACT_A, INPUT_ACT_B, INPUT_ACT_X, INPUT_ACT_Y, INPUT_ACT_L, INPUT_ACT_R };   // input_action_label order
// Format a binding for cfg_save. An empty value restores its default.
void input_bind_value(int a, int dev, int32_t packed, char *v, size_t cap);
// Window thread: reads every binding from the settings and puts it in effect (input_sdl_init, the menu's Apply).
void input_apply_bindings(void);
static inline int bind_code(int32_t packed, int k) { return (int)((packed >> (10 * k)) & 1023) - 1; }
static inline int32_t bind_pack1(int code) { return code + 1; }
