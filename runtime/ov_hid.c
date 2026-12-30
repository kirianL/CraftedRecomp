// nn::hid with up to four players: player 1's Pro Controller (handheld with CRAFTED_OPERATION_MODE=handheld), whose
// buttons and sticks are the host's gamepad, keyboard and input script merged by input.c; players 2 to 4 are full-key
// (Pro Controller) controllers on Npad ids 1 to 3 while their input slots are connected. No keyboard, mouse or touch
// input of nn::hid's own. The game waits in the controller applet until a controller is connected, so it needs one to
// reach its title screen. The connected-controller logic (style set, supported ids and
// styles, the applet's answer) is TotK Recomp runtime/ov_input.c @ afae80c (MIT, Copyright (c) 2026 Valiantsin
// Dzerakh) without its input polling; the state layouts as it checks them. The data imports (NpadId::No1 ...,
// VibrationNode::DefaultVibrationSampleInterval) and the SDK's pure library classes (VibrationNode, VibrationMixer,
// VibrationPlayer, VibrationTarget, ControllerSupportArg) stay lifted.
//
// Rumble: each controller has two vibration devices, its left and right motors. The game plays its effects through
// VibrationPlayer / VibrationMixer nodes into a VibrationTarget per device; VibrationNode::Update (the SDK's vibration
// thread, every 5 ms) queues each target's value and sends them with nn::hid::detail::SendVibrationValues, which the
// SDK would pass to the hid service. That and the public SendVibrationValue end here (vibration_send): vibration
// handles carry the player's Npad slot, and the newest left and right values of each player go to input.c's
// input_player_rumble, which routes them to that player's HD rumble or SDL gamepad.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "host.h"
#include "input.h"
#include "ov.h"
#include "platform/platform.h"

#define NPAD_SLOTS 4
#define NPAD_STATE_BYTES 40          // NpadFullKeyState, NpadHandheldState, NpadJoyDualState / Left / Right
#define MOUSE_STATE_BYTES 40
#define KEYBOARD_STATE_BYTES 48
#define TOUCH_STATE_16_BYTES (16 + 16 * 0x28)   // TouchScreenState<16>: sampling, count, 16 touches

static volatile int32_t hold_type;   // NpadJoyHoldType: 0 vertical, 1 horizontal

static void zero_out(Cpu *c, int arg, size_t n, const char *what) {
    void *p = arg_p(c, arg);
    if (!p) rt_fatal("nn::hid::%s: null output", what);
    memset(p, 0, n);
}

static void ov_void(Cpu *c) { (void)c; }
static void ov_zero(Cpu *c) { ret_x(c, 0); }

static void ov_set_hold_type(Cpu *c) { __atomic_store_n(&hold_type, (int32_t)arg_x(c, 0), __ATOMIC_RELAXED); }
static void ov_get_hold_type(Cpu *c) { ret_x(c, (uint64_t)__atomic_load_n(&hold_type, __ATOMIC_RELAXED)); }

// ---- the connected controllers (player 1 on its own id, players 2 to 4 on Npad ids 1 to 3)
typedef struct { int64_t sampling; uint64_t buttons; int32_t lx, ly, rx, ry; uint32_t attributes, pad; } NpadState;
typedef struct { int8_t players; uint8_t pad[3]; uint32_t selected; } ControllerSupportResult;
_Static_assert(sizeof(NpadState) == NPAD_STATE_BYTES, "npad state ABI");
_Static_assert(sizeof(ControllerSupportResult) == 8, "controller support result ABI");
enum { STYLE_FULL_KEY = 1, STYLE_HANDHELD = 2, ATTR_CONNECTED = 1 };
enum { ID_HANDHELD = 0x20, HANDHELD_BIT = 8 };   // masks: bits 0..3 are No1..No4, bit 8 is Handheld (0x20)

static PlatMutex lock = PLAT_MUTEX_INIT;
static uint32_t styles = STYLE_FULL_KEY;   // SetSupportedNpadStyleSet
static uint32_t supported = (1u << 0) | (1u << HANDHELD_BIT);   // SetSupportedNpadIdType: ids the game asked for
static uint32_t disconnected;              // DisconnectNpad: ids taken out until a controller reconnects
static int enabled;                        // InitializeNpad
static int multi;                          // ShowControllerSupport assigned two or more players
static int64_t sample;
static int last_live[NPAD_SLOTS];          // lock: the game last saw this player connected
static int last_input[NPAD_SLOTS];         // lock: the host last reported this player's controller connected
static uint64_t seen[NPAD_SLOTS];          // buttons last logged per player
static uint32_t logged[NPAD_SLOTS];        // button-change lines logged per player (mode 1)
static volatile uint32_t suppressed[NPAD_SLOTS];     // button-change lines rate-limited since last log (mode 2)
static volatile uint64_t last_log_ns[NPAD_SLOTS];    // last button-change log time per player (mode 2)
static volatile uint64_t poll_count[NPAD_SLOTS];     // total GetNpadState polls per valid player slot
static volatile uint64_t live_poll_count[NPAD_SLOTS]; // GetNpadState polls that saw the slot live
static volatile uint64_t last_poll_ns[NPAD_SLOTS];   // timestamp of last poll per player slot
static volatile uint64_t last_change_ns[NPAD_SLOTS]; // timestamp of last button change per player slot
static volatile uint64_t last_buttons[NPAD_SLOTS];   // newest button mask seen on a live poll per player slot
static volatile uint64_t last_summary_ns;            // timestamp of last periodic summary log

#define HID_DEFAULT_LOG_CAP 64u
#define HID_RATE_LIMIT_NS 20000000ull           // 20 ms per slot in mode 2 (max 50 lines/s)
#define HID_SUMMARY_INTERVAL_NS 30000000000ull  // 30 s periodic summary in modes 0 and 1
#define HID_SUMMARY_VERBOSE_NS 10000000000ull   // 10 s periodic summary in mode 2

// CRAFTED_HID_LOG: 0 = silent (no per-button-change lines), 1 = default cap of 64 lines per slot,
// 2 = extended rate-limited logging. Invalid or unset values fall back to 1.
static int hid_log_mode(void) {
    static volatile int32_t cached = -1;
    int32_t m = __atomic_load_n(&cached, __ATOMIC_RELAXED);
    if (m >= 0) return m;
    const char *v = cfg_get("CRAFTED_HID_LOG");
    m = 1;
    if (v && *v) {
        while (*v == ' ' || *v == '\t') v++;
        char *end = NULL;
        long parsed = strtol(v, &end, 10);
        if (end != v) {
            while (*end == ' ' || *end == '\t') end++;
            if (!*end && parsed >= 0 && parsed <= 2) m = (int32_t)parsed;
        }
    }
    __atomic_store_n(&cached, m, __ATOMIC_RELAXED);
    return m;
}

// Thread-safe lock-free summary of per-player Npad polling and button state.
// Safe to call from close hooks or stall watchdogs.
void ov_hid_log_summary(const char *reason) {
    uint64_t now_ns = plat_now_ns();
    char buf[512];
    size_t len = 0;
    int any = 0;
    for (int s = 0; s < NPAD_SLOTS; s++) {
        uint64_t polls = __atomic_load_n(&poll_count[s], __ATOMIC_RELAXED);
        if (!polls) continue;
        uint64_t live_polls = __atomic_load_n(&live_poll_count[s], __ATOMIC_RELAXED);
        uint64_t lp = __atomic_load_n(&last_poll_ns[s], __ATOMIC_RELAXED);
        uint64_t lc = __atomic_load_n(&last_change_ns[s], __ATOMIC_RELAXED);
        uint64_t btns = __atomic_load_n(&last_buttons[s], __ATOMIC_RELAXED);
        uint32_t sup = __atomic_load_n(&suppressed[s], __ATOMIC_RELAXED);
        uint64_t poll_age_ms = (lp && now_ns >= lp) ? (now_ns - lp) / 1000000ull : 0;
        char chg_str[32];
        if (lc && now_ns >= lc)
            snprintf(chg_str, sizeof chg_str, "%llums", (unsigned long long)((now_ns - lc) / 1000000ull));
        else
            snprintf(chg_str, sizeof chg_str, "never");
        if (len < sizeof buf - 1) {
            int w;
            if (sup)
                w = snprintf(buf + len, sizeof buf - len,
                             "%sP%d polls=%llu(live=%llu) poll_age=%llums btns=%#llx chg_age=%s sup=%u",
                             any ? "; " : "", s + 1, (unsigned long long)polls,
                             (unsigned long long)live_polls, (unsigned long long)poll_age_ms,
                             (unsigned long long)btns, chg_str, sup);
            else
                w = snprintf(buf + len, sizeof buf - len,
                             "%sP%d polls=%llu(live=%llu) poll_age=%llums btns=%#llx chg_age=%s",
                             any ? "; " : "", s + 1, (unsigned long long)polls,
                             (unsigned long long)live_polls, (unsigned long long)poll_age_ms,
                             (unsigned long long)btns, chg_str);
            if (w > 0) len += (size_t)w < sizeof buf - len ? (size_t)w : sizeof buf - len - 1;
        }
        any = 1;
    }
    const char *r = (reason && *reason) ? reason : "manual";
    if (!any) {
        if (strcmp(r, "periodic") != 0) rt_log("hid: summary (%s): no npad polls", r);
        return;
    }
    rt_log("hid: summary (%s): %s", r, buf);
}

// In handheld mode player 1 is the handheld controller until the applet assigns two or more players: then every
// player is a full-key controller with Npad ids from 0, as when controllers are detached.
static int on_handheld(void) { return ov_handheld() && !__atomic_load_n(&multi, __ATOMIC_RELAXED); }
static uint32_t pad_id(void) { return on_handheld() ? ID_HANDHELD : 0u; }   // NpadId::Handheld or NpadId::No1
static uint32_t pad_style(void) { return on_handheld() ? STYLE_HANDHELD : STYLE_FULL_KEY; }

static uint32_t id_bit(uint32_t id) {
    if (id < NPAD_SLOTS) return 1u << id;
    return id == ID_HANDHELD ? 1u << HANDHELD_BIT : 0u;
}
_Static_assert(INPUT_MAX_PLAYERS <= NPAD_SLOTS, "host player slots fit the Npad slots");
// The player slot (0 to 3) behind controller id, or -1 for one no controller uses.
static int id_slot(uint32_t id) {
    if (id == pad_id()) return 0;
    return id >= 1 && id < NPAD_SLOTS ? (int)id : -1;
}
static uint32_t slot_id(int slot) { return slot == 0 ? pad_id() : (uint32_t)slot; }
static uint32_t slot_style(int slot) { return slot == 0 ? pad_style() : STYLE_FULL_KEY; }
// Player 1 is always there (input_poll's merged gamepad, keyboard and script); players 2 to 4 follow input.c.
static int slot_connected(int slot) {
    if (slot == 0) return 1;
    return slot > 0 && slot < NPAD_SLOTS && input_player_connected(slot);
}

static const uint32_t *need_id(Cpu *c, int i, const char *fn) {
    const uint32_t *id = arg_p(c, i);
    if (!id) rt_fatal("nn::hid::%s: null controller id", fn);
    return id;
}

// A player 2 to 4 controller that goes away and comes back clears its earlier DisconnectNpad. Under lock.
static void note_input_locked(int slot, uint32_t id, int connected) {
    if (slot <= 0) return;
    if (connected && !last_input[slot]) disconnected &= ~id_bit(id);
    last_input[slot] = connected;
}

// Logs players 2 to 4 joining or leaving as the game sees them (on GetNpadStyleSet and GetNpadState). Under lock.
static void note_live_locked(int slot, uint32_t id, int live) {
    if (slot <= 0 || live == last_live[slot]) return;
    last_live[slot] = live;
    if (live) {
        rt_log("hid: player %d connected (NpadId %u, style full-key)", slot + 1, id);
    } else {
        __atomic_store_n(&seen[slot], 0, __ATOMIC_RELAXED);
        __atomic_store_n(&last_buttons[slot], 0, __ATOMIC_RELAXED);
        __atomic_store_n(&logged[slot], 0, __ATOMIC_RELAXED);
        __atomic_store_n(&suppressed[slot], 0, __ATOMIC_RELAXED);
        __atomic_store_n(&last_log_ns[slot], 0, __ATOMIC_RELAXED);
        rt_log("hid: player %d disconnected (NpadId %u)", slot + 1, id);
    }
}

// The style set the game sees for id, 0 when disconnected or not supported. Under lock.
static uint32_t live_styles_locked(uint32_t id, int slot, int connected) {
    if (slot < 0 || !enabled || !connected) return 0;
    uint32_t bit = id_bit(id);
    if (!(supported & bit) || (disconnected & bit)) return 0;
    return styles & slot_style(slot);
}

// void InitializeNpad()
static void ov_initialize_npad(Cpu *c) {
    (void)c;
    plat_mutex_lock(&lock);
    enabled = 1;
    plat_mutex_unlock(&lock);
    rt_log("hid: controllers initialized (player 1 %s controller, Npad ids 0 to %d and 0x20)",
           ov_handheld() ? "handheld" : "full-key", NPAD_SLOTS - 1);
}

// void SetSupportedNpadIdType(const NpadIdType *ids, size_t count)
static void ov_supported_ids(Cpu *c) {
    const uint32_t *ids = arg_p(c, 0);
    uint64_t n = arg_x(c, 1);
    if (n > 10 || (!ids && n)) rt_fatal("nn::hid::SetSupportedNpadIdType: invalid id list (%llu ids)", (unsigned long long)n);
    uint32_t m = 0;
    for (uint64_t i = 0; i < n; i++) m |= id_bit(ids[i]);
    plat_mutex_lock(&lock);
    int changed = supported != m;
    supported = m;
    plat_mutex_unlock(&lock);
    if (changed) {
        char list[48] = "";
        size_t len = 0;
        for (int i = 0; i < NPAD_SLOTS; i++)
            if (m & (1u << i)) len += (size_t)snprintf(list + len, sizeof list - len, "%s%d", len ? " " : "", i);
        if (m & (1u << HANDHELD_BIT))
            snprintf(list + len, sizeof list - len, "%s0x20", len ? " " : "");
        rt_log("hid: supported NpadIds %s", list[0] ? list : "none");
    }
}

// void SetSupportedNpadStyleSet(NpadStyleSet styles)
static void ov_supported_styles(Cpu *c) {
    uint32_t v = (uint32_t)arg_x(c, 0);
    plat_mutex_lock(&lock);
    int changed = styles != v;
    styles = v;
    plat_mutex_unlock(&lock);
    if (changed) rt_log("hid: supported Npad styles %#x", v);
}

// NpadStyleSet GetNpadStyleSet(const NpadIdType &id)
static void ov_style_set(Cpu *c) {
    uint32_t id = *need_id(c, 0, "GetNpadStyleSet");
    int slot = id_slot(id);
    int connected = slot_connected(slot);
    plat_mutex_lock(&lock);
    note_input_locked(slot, id, connected);
    uint32_t v = live_styles_locked(id, slot, connected);
    note_live_locked(slot, id, v != 0);
    plat_mutex_unlock(&lock);
    ret_x(c, v);
}

// void GetNpadState(<State> *out, const NpadIdType &id): the newest state, for the controller's own style: input.c's
// buttons and sticks, and a sampling number one past the last poll's, as hid's ring of samples advances between
// reads. want: the style of the overload, 0 for the Joy-Con overloads (never connected). The first button changes the
// game sees are logged, per player.
static void npad_state(Cpu *c, uint32_t want) {
    NpadState *out = arg_p(c, 0);
    uint32_t id = *need_id(c, 1, "GetNpadState");
    if (!out) rt_fatal("nn::hid::GetNpadState: null output");
    int slot = id_slot(id);
    int connected = slot_connected(slot);
    plat_mutex_lock(&lock);
    NpadState s = {.sampling = ++sample};
    note_input_locked(slot, id, connected);
    int live = slot >= 0 && want && enabled && connected && (supported & id_bit(id)) && !(disconnected & id_bit(id)) &&
               want == slot_style(slot) && (styles & want);
    note_live_locked(slot, id, live);
    plat_mutex_unlock(&lock);
    uint64_t now_ns = 0;
    int log_mode = 1;
    if (slot >= 0 && slot < NPAD_SLOTS) {
        now_ns = plat_now_ns();
        log_mode = hid_log_mode();
        __atomic_fetch_add(&poll_count[slot], 1, __ATOMIC_RELAXED);
        __atomic_store_n(&last_poll_ns[slot], now_ns, __ATOMIC_RELAXED);
    }
    if (live) {
        InputState in;
        if (slot == 0) input_poll(&in);
        else input_player_poll(slot, &in);
        __atomic_fetch_add(&live_poll_count[slot], 1, __ATOMIC_RELAXED);
        s.attributes = ATTR_CONNECTED;
        s.buttons = in.buttons;
        s.lx = in.lx, s.ly = in.ly, s.rx = in.rx, s.ry = in.ry;
        uint64_t prev = __atomic_exchange_n(&seen[slot], in.buttons, __ATOMIC_RELAXED);
        __atomic_store_n(&last_buttons[slot], in.buttons, __ATOMIC_RELAXED);
        if (in.buttons != prev) {
            __atomic_store_n(&last_change_ns[slot], now_ns, __ATOMIC_RELAXED);
            if (log_mode == 1) {
                if (__atomic_fetch_add(&logged[slot], 1, __ATOMIC_RELAXED) < HID_DEFAULT_LOG_CAP) {
                    if (slot == 0) rt_log("hid: buttons %#llx", (unsigned long long)in.buttons);
                    else rt_log("hid: player %d buttons %#llx", slot + 1, (unsigned long long)in.buttons);
                }
            } else if (log_mode == 2) {
                uint64_t last_log = __atomic_load_n(&last_log_ns[slot], __ATOMIC_RELAXED);
                if (last_log == 0 || (now_ns >= last_log && now_ns - last_log >= HID_RATE_LIMIT_NS)) {
                    if (__atomic_compare_exchange_n(&last_log_ns[slot], &last_log, now_ns, 0,
                                                    __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
                        uint32_t sup = __atomic_exchange_n(&suppressed[slot], 0, __ATOMIC_RELAXED);
                        if (sup) {
                            if (slot == 0)
                                rt_log("hid: buttons %#llx (%u suppressed)", (unsigned long long)in.buttons, sup);
                            else
                                rt_log("hid: player %d buttons %#llx (%u suppressed)", slot + 1,
                                       (unsigned long long)in.buttons, sup);
                        } else {
                            if (slot == 0) rt_log("hid: buttons %#llx", (unsigned long long)in.buttons);
                            else rt_log("hid: player %d buttons %#llx", slot + 1, (unsigned long long)in.buttons);
                        }
                    } else {
                        __atomic_fetch_add(&suppressed[slot], 1, __ATOMIC_RELAXED);
                    }
                } else {
                    __atomic_fetch_add(&suppressed[slot], 1, __ATOMIC_RELAXED);
                }
            }
        }
    }
    if (slot >= 0 && slot < NPAD_SLOTS) {
        uint64_t interval = log_mode == 2 ? HID_SUMMARY_VERBOSE_NS : HID_SUMMARY_INTERVAL_NS;
        uint64_t prev_sum = __atomic_load_n(&last_summary_ns, __ATOMIC_RELAXED);
        if (prev_sum == 0) {
            __atomic_compare_exchange_n(&last_summary_ns, &prev_sum, now_ns, 0,
                                            __ATOMIC_RELAXED, __ATOMIC_RELAXED);
        } else if (now_ns >= prev_sum && now_ns - prev_sum >= interval) {
            if (__atomic_compare_exchange_n(&last_summary_ns, &prev_sum, now_ns, 0,
                                            __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
                ov_hid_log_summary("periodic");
            }
        }
    }
    *out = s;
}
static void ov_state_full_key(Cpu *c) { npad_state(c, STYLE_FULL_KEY); }
static void ov_state_handheld(Cpu *c) { npad_state(c, STYLE_HANDHELD); }
static void ov_state_joycon(Cpu *c) { npad_state(c, 0); }

// void DisconnectNpad(const NpadIdType &id): player 1 is unsupported until the game lists its id again; players 2 to 4
// leave until input.c reports their slot connected again.
static void ov_disconnect(Cpu *c) {
    uint32_t id = *need_id(c, 0, "DisconnectNpad");
    int slot = id_slot(id);
    if (slot < 0) return;
    plat_mutex_lock(&lock);
    if (slot == 0) supported &= ~id_bit(id);
    else disconnected |= id_bit(id);
    note_live_locked(slot, id, 0);
    plat_mutex_unlock(&lock);
    rt_log("hid: DisconnectNpad NpadId %u", id);
}
static void ov_keyboard_state(Cpu *c) { zero_out(c, 0, KEYBOARD_STATE_BYTES, "GetKeyboardState"); }
static void ov_mouse_state(Cpu *c) { zero_out(c, 0, MOUSE_STATE_BYTES, "GetMouseState"); }
static void ov_touch_state(Cpu *c) { zero_out(c, 0, TOUCH_STATE_16_BYTES, "GetTouchScreenState"); }

// ---- vibration devices
// A VibrationDeviceHandle is 32 bits the game only hands back: ours holds the controller's style index in bits 0-7
// (NpadStyleIndex: 3 full key, 4 handheld), its player number in 8-15 (0..3 for Npad ids No1..No4, 8 for Handheld)
// and the device in 16-23 (0 left, 1 right). VibrationDeviceInfo: the device type (1, a linear resonant actuator) and
// position (1 left, 2 right). HdRumbleValue and VibrationValue share the same four floats.
typedef HdRumbleValue VibrationValue;
typedef struct { uint32_t type, position; } VibrationDeviceInfo;
_Static_assert(sizeof(VibrationValue) == 16 && sizeof(VibrationDeviceInfo) == 8, "vibration ABI");
enum { VIB_TYPE_LRA = 1, VIB_DEVICES = 2 };

static uint32_t vib_handle(int slot, int device) {
    int handheld = slot == 0 && on_handheld();
    uint32_t style = handheld ? 4u : 3u;                  // NpadStyleIndex: Handheld or FullKey
    uint32_t pnum = handheld ? 8u : (uint32_t)slot;       // player number: Handheld is 8, else Npad id No1..No4
    return style | pnum << 8 | (uint32_t)device << 16;
}
// The player slot and motor a handle names: 1 for one of ours, 0 for any other value.
static int vib_decode(uint32_t h, int *slot, int *device) {
    if (h >> 24) return 0;
    uint32_t style = h & 0xff, pnum = h >> 8 & 0xff, d = h >> 16 & 0xff;
    if (d >= VIB_DEVICES) return 0;
    int s;
    if (style == 3) {
        if (pnum >= NPAD_SLOTS) return 0;
        s = (int)pnum;
    } else if (style == 4) {
        if (pnum != 8) return 0;
        s = 0;
    } else {
        return 0;
    }
    *slot = s;
    *device = (int)d;
    return 1;
}

// int GetVibrationDeviceHandles(VibrationDeviceHandle *out, int count, const NpadIdType &id, NpadStyleSet style):
// the two motors of a connected player's controller in its own style; none for an unknown id or another style.
static void ov_vibration_handles(Cpu *c) {
    uint32_t *out = arg_p(c, 0);
    int64_t cap = (int64_t)arg_x(c, 1);
    uint32_t id = *need_id(c, 2, "GetVibrationDeviceHandles");
    uint32_t style = (uint32_t)arg_x(c, 3);
    if (!out && cap > 0) rt_fatal("nn::hid::GetVibrationDeviceHandles: null output");
    int slot = id_slot(id), live = 0;
    if (slot == 0) {
        live = id == pad_id() && (style & pad_style()) != 0;
    } else if (slot > 0) {
        int connected = slot_connected(slot);
        plat_mutex_lock(&lock);
        note_input_locked(slot, id, connected);
        uint32_t live_styles = live_styles_locked(id, slot, connected);
        plat_mutex_unlock(&lock);
        live = (style & live_styles) != 0;
    }
    int n = 0;
    if (live)
        for (; n < VIB_DEVICES && n < cap; n++) out[n] = vib_handle(slot, n);
    ret_x(c, (uint64_t)n);
}

// void GetVibrationDeviceInfo(VibrationDeviceInfo *out, const VibrationDeviceHandle &handle)
static void ov_vibration_info(Cpu *c) {
    VibrationDeviceInfo *out = arg_p(c, 0);
    const uint32_t *h = arg_p(c, 1);
    if (!out || !h) rt_fatal("nn::hid::GetVibrationDeviceInfo: null argument");
    int slot, d;
    int ok = vib_decode(*h, &slot, &d);
    *out = ok ? (VibrationDeviceInfo){VIB_TYPE_LRA, (uint32_t)d + 1} : (VibrationDeviceInfo){0, 0};
}

// The newest value of each motor of each player (lock). vibration_send hands the two motors of every player a send
// touched to input.c's input_player_rumble.
static VibrationValue vib_now[NPAD_SLOTS][VIB_DEVICES];
static int vib_logged[NPAD_SLOTS];   // the first rumble of each player is logged once
static int vib_nonzero(const VibrationValue *v) { return v->amp_low > 0.0f || v->amp_high > 0.0f; }
// void InitializeVibrationDevice(const VibrationDeviceHandle &handle): that player's motor starts silent, and the
// player's other motor keeps its value.
static void ov_vibration_initialize(Cpu *c) {
    const uint32_t *h = arg_p(c, 0);
    int slot = 0, d = 0, ok = 0;
    VibrationValue left, right;
    plat_mutex_lock(&lock);
    if (h && vib_decode(*h, &slot, &d)) {
        ok = 1;
        vib_now[slot][d] = (VibrationValue){0, 0, 0, 0};
        left = vib_now[slot][0];
        right = vib_now[slot][1];
    }
    plat_mutex_unlock(&lock);
    if (ok) input_player_rumble(slot, &left, &right);
}
static void vibration_send(const uint32_t *handles, const VibrationValue *values, int64_t n) {
    if (n < 0 || n > 64 || (n && (!handles || !values)))
        rt_fatal("nn::hid::SendVibrationValues: invalid value list (%lld values)", (long long)n);
    VibrationValue left[NPAD_SLOTS], right[NPAD_SLOTS];
    int on[NPAD_SLOTS] = {0};
    uint32_t touched = 0;
    plat_mutex_lock(&lock);
    for (int64_t i = 0; i < n; i++) {
        int slot, d;
        if (!vib_decode(handles[i], &slot, &d)) continue;
        vib_now[slot][d] = values[i];
        touched |= 1u << slot;
    }
    for (int s = 0; s < NPAD_SLOTS; s++) {
        if (!(touched & (1u << s))) continue;
        left[s] = vib_now[s][0];
        right[s] = vib_now[s][1];
        on[s] = vib_nonzero(&left[s]) || vib_nonzero(&right[s]);
    }
    plat_mutex_unlock(&lock);
    for (int s = 0; s < NPAD_SLOTS; s++) {
        if (!(touched & (1u << s))) continue;
        input_player_rumble(s, &left[s], &right[s]);
        if (on[s] && !__atomic_load_n(&vib_logged[s], __ATOMIC_RELAXED)) {
            const char *backend = input_rumble_backend_name(s);
            if (strcmp(backend, "none") != 0 &&
                !__atomic_exchange_n(&vib_logged[s], 1, __ATOMIC_RELAXED))
                rt_log("hid: player %d rumble active (backend %s)", s + 1, backend);
        }
    }
}
// Result detail::GetActualVibrationValue(VibrationValue *out, const VibrationDeviceHandle &handle): the newest value
// sent for that handle's motor and player (all zero for an unknown handle).
static void ov_vibration_actual(Cpu *c) {
    VibrationValue *out = arg_p(c, 0);
    const uint32_t *h = arg_p(c, 1);
    if (!out || !h) rt_fatal("nn::hid::GetActualVibrationValue: null argument");
    int slot = 0, d = 0;
    plat_mutex_lock(&lock);
    int ok = vib_decode(*h, &slot, &d);
    *out = ok ? vib_now[slot][d] : (VibrationValue){0, 0, 0, 0};
    plat_mutex_unlock(&lock);
    ret_x(c, 0);
}
// void SendVibrationValue(const VibrationDeviceHandle &handle, const VibrationValue &value)
static void ov_vibration_value(Cpu *c) { vibration_send(arg_p(c, 0), arg_p(c, 1), 1); }
// Result detail::SendVibrationValues(const VibrationDeviceHandle *handles, const VibrationValue *values, int count)
static void ov_vibration_values(Cpu *c) {
    vibration_send(arg_p(c, 0), arg_p(c, 1), (int32_t)arg_x(c, 2));
    ret_x(c, 0);
}

// Result ShowControllerSupport(ControllerSupportResultInfo *out, const ControllerSupportArg &arg): the controller
// applet is answered from the host's connected players, without a system applet. ControllerSupportArg (SDK 4.4.1):
// s8 player_count_min at 0, s8 player_count_max at 1, enable_take_over_connection at 2, enable_left_justify at 3,
// enable_permit_joy_dual at 4, enable_single_mode at 5. Single mode returns one player; otherwise the connected count
// is clamped to [min, max], and fewer controllers than min is a closed applet (player_count 0) so the game backs out
// instead of hanging on a system UI.
static void ov_controller_support(Cpu *c) {
    static uint32_t calls;
    uint32_t n = __atomic_add_fetch(&calls, 1, __ATOMIC_RELAXED);
    ControllerSupportResult *out = arg_p(c, 0);
    const uint8_t *arg = arg_p(c, 1);
    int raw_lo = 0, raw_hi = NPAD_SLOTS, single = 0;
    if (arg) {
        raw_lo = (int)(int8_t)arg[0];
        raw_hi = (int)(int8_t)arg[1];
        single = arg[5] != 0;
    }
    int lo = raw_lo, hi = raw_hi;
    if (lo < 0) lo = 0;
    if (lo > NPAD_SLOTS) lo = NPAD_SLOTS;
    if (hi < 1) hi = 1;
    if (hi > NPAD_SLOTS) hi = NPAD_SLOTS;
    if (hi < lo) hi = lo;
    int have = input_connected_count();
    if (have < 1) have = 1;   // player 1 is always available: gamepad, keyboard or input script
    if (have > NPAD_SLOTS) have = NPAD_SLOTS;
    int players;
    if (single) players = 1;
    else if (have < lo) players = 0;
    else players = have > hi ? hi : have;
    plat_mutex_lock(&lock);
    __atomic_store_n(&multi, players > 1, __ATOMIC_RELAXED);
    if (players > 0) disconnected = 0;
    if (players >= 2) {
        // The applet assigns controllers to players 1..players: make sure their ids and full-key style are live.
        for (int s = 0; s < players; s++) supported |= id_bit(slot_id(s));
        styles |= STYLE_FULL_KEY;
    }
    plat_mutex_unlock(&lock);
    uint32_t selected = players > 1 ? 0u : players == 1 ? pad_id() : 0u;
    if (out) *out = (ControllerSupportResult){.players = (int8_t)players, .selected = selected};
    uint64_t key = (uint64_t)lo | (uint64_t)hi << 8 | (uint64_t)single << 16 | (uint64_t)have << 20 |
                   (uint64_t)players << 24 | (uint64_t)selected << 32;
    static int logged_once;
    static uint64_t last_key;
    if (n <= 8 || n % 100 == 0 || !logged_once || key != last_key) {
        logged_once = 1;
        last_key = key;
        char at[128];
        rt_log("hid: ShowControllerSupport call %u from %s: asked %d-%d players%s, %d connected, returned %d player(s), selected NpadId %u%s",
               n, ldr_describe(c->x[30] - 4, at, sizeof at), raw_lo, raw_hi, single ? " (single mode)" : "", have,
               players, selected, players ? "" : " (cancel: fewer controllers than min)");
    }
    ret_x(c, 0);
}

HOST_OVERRIDE("_ZN2nn3hid14InitializeNpadEv", ov_initialize_npad);
HOST_OVERRIDE("_ZN2nn3hid18InitializeKeyboardEv", ov_void);
HOST_OVERRIDE("_ZN2nn3hid15InitializeMouseEv", ov_void);
HOST_OVERRIDE("_ZN2nn3hid21InitializeTouchScreenEv", ov_void);
HOST_OVERRIDE("_ZN2nn3hid22SetSupportedNpadIdTypeEPKjm", ov_supported_ids);
HOST_OVERRIDE("_ZN2nn3hid24SetSupportedNpadStyleSetENS_4util10BitFlagSetILi32ENS0_12NpadStyleTagEEE", ov_supported_styles);
HOST_OVERRIDE("_ZN2nn3hid18SetNpadJoyHoldTypeENS0_15NpadJoyHoldTypeE", ov_set_hold_type);
HOST_OVERRIDE("_ZN2nn3hid18GetNpadJoyHoldTypeEv", ov_get_hold_type);
HOST_OVERRIDE("_ZN2nn3hid15GetNpadStyleSetERKj", ov_style_set);
HOST_OVERRIDE("_ZN2nn3hid20GetNpadJoyAssignmentERKj", ov_zero);     // dual
HOST_OVERRIDE("_ZN2nn3hid14DisconnectNpadERKj", ov_disconnect);
HOST_OVERRIDE("_ZN2nn3hid12GetNpadStateEPNS0_16NpadFullKeyStateERKj", ov_state_full_key);
HOST_OVERRIDE("_ZN2nn3hid12GetNpadStateEPNS0_17NpadHandheldStateERKj", ov_state_handheld);
HOST_OVERRIDE("_ZN2nn3hid12GetNpadStateEPNS0_16NpadJoyDualStateERKj", ov_state_joycon);
HOST_OVERRIDE("_ZN2nn3hid12GetNpadStateEPNS0_16NpadJoyLeftStateERKj", ov_state_joycon);
HOST_OVERRIDE("_ZN2nn3hid12GetNpadStateEPNS0_17NpadJoyRightStateERKj", ov_state_joycon);
HOST_OVERRIDE("_ZN2nn3hid16GetKeyboardStateEPNS0_13KeyboardStateE", ov_keyboard_state);
HOST_OVERRIDE("_ZN2nn3hid13GetMouseStateEPNS0_10MouseStateE", ov_mouse_state);
HOST_OVERRIDE("_ZN2nn3hid14GetMouseStatesEPNS0_10MouseStateEi", ov_zero);   // no states
HOST_OVERRIDE("_ZN2nn3hid19GetTouchScreenStateILm16EEEvPNS0_16TouchScreenStateIXT_EEE", ov_touch_state);
HOST_OVERRIDE("_ZN2nn3hid21ShowControllerSupportEPNS0_27ControllerSupportResultInfoERKNS0_20ControllerSupportArgE",
              ov_controller_support);
// Six-axis sensors: no handle is handed out, so the state calls see none
HOST_OVERRIDE("_ZN2nn3hid23GetSixAxisSensorHandlesEPNS0_19SixAxisSensorHandleEiRKjNS_4util10BitFlagSetILi32ENS0_12NpadStyleTagEEE",
              ov_zero);
HOST_OVERRIDE("_ZN2nn3hid22GetSixAxisSensorStatesEPNS0_18SixAxisSensorStateEiRKNS0_19SixAxisSensorHandleE", ov_zero);
HOST_OVERRIDE("_ZN2nn3hid18StartSixAxisSensorERKNS0_19SixAxisSensorHandleE", ov_void);
HOST_OVERRIDE("_ZN2nn3hid17StopSixAxisSensorERKNS0_19SixAxisSensorHandleE", ov_void);
HOST_OVERRIDE("_ZN2nn3hid25SetGyroscopeZeroDriftModeERKNS0_19SixAxisSensorHandleERKNS0_22GyroscopeZeroDriftModeE", ov_void);
HOST_OVERRIDE("_ZN2nn3hid25GetVibrationDeviceHandlesEPNS0_21VibrationDeviceHandleEiRKjNS_4util10BitFlagSetILi32ENS0_12NpadStyleTagEEE",
              ov_vibration_handles);
HOST_OVERRIDE("_ZN2nn3hid25InitializeVibrationDeviceERKNS0_21VibrationDeviceHandleE", ov_vibration_initialize);
HOST_OVERRIDE("_ZN2nn3hid18SendVibrationValueERKNS0_21VibrationDeviceHandleERKNS0_14VibrationValueE", ov_vibration_value);
// Not imported by the game: the SDK's own sender, which VibrationNode::Update calls through a relocation of the SDK
HOST_OVERRIDE("_ZN2nn3hid6detail19SendVibrationValuesEPKNS0_21VibrationDeviceHandleEPKNS0_14VibrationValueEi",
              ov_vibration_values);
HOST_OVERRIDE("_ZN2nn3hid22GetVibrationDeviceInfoEPNS0_19VibrationDeviceInfoERKNS0_21VibrationDeviceHandleE",
              ov_vibration_info);
// Not imported by the game: the SDK's own reader of the value in effect for a handle
HOST_OVERRIDE("_ZN2nn3hid6detail23GetActualVibrationValueEPNS0_14VibrationValueERKNS0_21VibrationDeviceHandleE",
              ov_vibration_actual);
