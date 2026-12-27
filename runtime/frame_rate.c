// Frame limit and clock control (CRAFTED_FPS_LIMIT) for Yoshi's Crafted World (UE4 4.18.3, NintendoSDK 4.4.1,
// 1.0.1 / v65536).
//
// Modes, selected from the limit every frame:
// - Native 60 (default): engine fields restored to the game's own values (Nintendo frame rate control ideal FPS 60 in
//   levels and 30 on title/map, where the game's 30/60 setter main+0x61c61c asks for it).
// - Fixed step (120, 144, 165, 240, Display and any other finite limit): the game's new frame rate control drives the
//   engine tick. bUseFixedFrameRate and bSmoothFrameRate stay clear, bUseNewFrameRateCtrl is set, and every frame
//   FrameCtrlIdealFPS (+0x76c) is written as 1 / step. The game's 30/60 setter only writes the smoothing range, the
//   frame-rate-control fields and its own time fields; it does not touch FixedFrameRate, and these fields are
//   re-asserted every tick and present, so the chosen step holds across title, map, loading and levels without
//   patching the setter. FrameCtrlAverageFrameTimeBlendRate (+0x770) is set to 1.0 so the engine applies the new step
//   on the next tick instead of blending it over ~10 frames (the 0.1 default made the engine deliver deltas above the
//   requested step for several frames after a slow frame, which showed up as a short cutscene at >60 fps).
//   Clock correction: the step is 1 / target while real time advances at most 1.5 steps per frame; beyond that the
//   step grows so it matches the elapsed time, capped at 1/30 s. A frame slower than 1/30 s loses the excess for good
//   (it is never paid back later as fast-forward), so the game runs at real speed up to the cap and never faster than
//   the real frame interval. Long pauses (>0.1 s, unfocused window, first tick) reset the step to 1 / target.
// - Unlimited (advanced): variable delta time as before (fixed/smooth/new-FRC off, upper bound open, FApp::DeltaTime
//   copied to FApp::FixedDeltaTime clamped to 0.05 s).
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "dispatch.h"
#include "game_profile.h"
#include "gfx.h"
#include "host.h"
#include "platform/platform.h"

#define ENGINE_PTR 0x6036b38u        // global holding a pointer to the GEngine slot
#define ENGINE_TICK 0x24b9d30u       // main offset of UEngine::UpdateTimeAndHandleMaxTickRate (UE4 4.18.3)
#define ENGINE_MODE_FN 0x61c61cull   // main offset of the game's 30/60 mode setter (documented in docs/yoshi-port.md)
#define ENGINE_FLAGS 0x750u          // bUseFixedFrameRate bit 0x40, bSmoothFrameRate bit 0x20
#define ENGINE_FIXED_BIT 0x40u
#define ENGINE_SMOOTH_BIT 0x20u
#define ENGINE_FIXED_RATE 0x754u     // float FixedFrameRate, 60
#define ENGINE_SMOOTH_LOWER 0x75cu   // float SmoothedFrameRateRange.LowerBound.Value
#define ENGINE_SMOOTH_UPPER 0x764u   // float SmoothedFrameRateRange.UpperBound.Value
#define ENGINE_SMOOTH_UPPER_TYPE 0x760u // uint8_t SmoothedFrameRateRange.UpperBound.Type (2 = Open/Unbounded)
#define ENGINE_NEW_FRC 0x768u        // Nintendo frame rate control, bit 0x1
#define ENGINE_NEW_FRC_IDEAL 0x76cu  // float FrameCtrlIdealFPS
#define ENGINE_NEW_FRC_BLEND 0x770u  // float FrameCtrlAverageFrameTimeBlendRate, 0.1 native
#define ENGINE_NEW_FRC_BIT 0x1u
#define ENGINE_NATIVE_HZ 60.0f
#define ENGINE_EXPECT_FIXED 0
#define APP_FIXED_DT_SLOT 0x6036bb8u // globals holding pointers to FApp fields
#define APP_DT_SLOT 0x6036c38u
#define APP_BENCHMARKING_SLOT 0x6036a38u
#define APP_FIXED_STEP_SLOT 0x6036a40u
#define CVAR_DOF_DATA_SLOT 0x6098d50u // CVarDepthOfFieldQuality.Data (TConsoleVariableData<int32>*, UE4 4.18.3)
#define CVAR_DOF_EXPECT_NATIVE 2
#define GAME_NATIVE_HZ CRAFTED_NATIVE_HZ
#define LIMIT_MIN_HZ 20
#define LIMIT_MAX_HZ 240
#define MAX_STEP_SEC (1.0 / 30.0)
#define PAUSE_RESET_SEC 0.1

enum { FR_NONE, FR_NATIVE, FR_VARIABLE, FR_FIXED };

static uint64_t engine_slot;
static int engine_state;       // 0 not checked yet, 1 matched, -1 left alone
static uint64_t dof_cvar_slot, dof_data_ptr;
static int dof_state;          // 0 waiting for UE4 init, 1 matched, -1 left alone
static int32_t dof_orig = CVAR_DOF_EXPECT_NATIVE;
static uint64_t app_fixed_dt_addr, app_dt_addr, app_bench_addr, app_step_addr;
static int app_state;
static double app_fixed_dt;
static int app_unlocked;
static uint8_t orig_smooth_bit, orig_upper_type, orig_newfrc_bit;
static float orig_blend = 0.1f;
static int fr_mode = FR_NONE;
static double fr_target_hz, fr_step = 1.0 / 60.0, fr_debt;
static uint64_t fr_last_tick_ns;
static uint64_t fr_log_ticks, fr_cap_frames, fr_resets;
static double fr_real_sum, fr_game_sum, fr_eng_sum;
static uint64_t fr_log_ns;
static int fr_debug = -1;

static void app_fixed_dt_follow(int fixed) {
    volatile double *fdt = (volatile double *)(uintptr_t)app_fixed_dt_addr;
    if (fixed) {
        if (app_unlocked) {
            *fdt = app_fixed_dt;
            app_unlocked = 0;
        }
        return;
    }
    if (!app_unlocked) {
        if (app_state < 0) return;
        double v = *fdt;
        if (!(v > 0 && v < 0.1)) {
            if (!app_state) rt_log("frame rate: FApp::FixedDeltaTime reads %g; cutscenes left at it", v);
            app_state = -1;
            return;
        }
        app_fixed_dt = v;
        app_unlocked = 1;
        app_state = 1;
        rt_log("frame rate: FApp::FixedDeltaTime was %g; it follows frame time (clamped to %g s)", v,
               fr_mode == FR_FIXED ? MAX_STEP_SEC : 0.05);
    }
    if (*(const volatile uint8_t *)(uintptr_t)app_bench_addr ||
        *(const volatile uint8_t *)(uintptr_t)app_step_addr)
        return;
    double dt = *(const volatile double *)(uintptr_t)app_dt_addr;
    double cap = fr_mode == FR_FIXED ? MAX_STEP_SEC : 0.05;
    if (dt > 0.0) *fdt = dt > cap ? cap : dt;
}

void frame_rate_install(void) {
    const RtLoaded *m = ldr_module(0);
    if (strcmp(m->name, "main") || ENGINE_PTR + 8 > m->size || !rt_dispatch_lookup(m->base + ENGINE_TICK)) {
        rt_log("frame rate: not the expected main; the frame limit only paces presents");
        return;
    }
    uint64_t slot = *(const uint64_t *)(uintptr_t)(m->base + ENGINE_PTR);
    if (slot < m->base || slot + 8 > m->base + m->size) {
        rt_log("frame rate: GEngine slot %#llx is outside main; the frame limit only paces presents",
               (unsigned long long)slot);
        return;
    }
    engine_slot = slot;
    uint64_t p[4];
    const uint32_t slots[4] = {APP_FIXED_DT_SLOT, APP_DT_SLOT, APP_BENCHMARKING_SLOT, APP_FIXED_STEP_SLOT};
    for (int i = 0; i < 4; i++) {
        p[i] = *(const uint64_t *)(uintptr_t)(m->base + slots[i]);
        if (p[i] < m->base || p[i] >= m->base + m->size) {
            rt_log("frame rate: FApp field %u (%#x) reads %#llx, outside main; the frame limit only paces presents",
                   i, slots[i], (unsigned long long)p[i]);
            return;
        }
    }
    app_fixed_dt_addr = p[0], app_dt_addr = p[1], app_bench_addr = p[2], app_step_addr = p[3];
    if (CVAR_DOF_DATA_SLOT + 8 <= m->size) dof_cvar_slot = m->base + CVAR_DOF_DATA_SLOT;
    if (!rt_dispatch_lookup(m->base + ENGINE_MODE_FN))
        rt_log("frame rate: the game's 30/60 mode setter main+%#llx was not found; fixed fields still apply",
               (unsigned long long)ENGINE_MODE_FN);
}

int game_native_hz(void) { return GAME_NATIVE_HZ; }

int frame_display_limit(void) {
    double d = gfx_window_refresh_hz();
    int hz = d >= LIMIT_MIN_HZ ? (int)(d + 0.5) : GAME_NATIVE_HZ;
    return hz < LIMIT_MIN_HZ ? GAME_NATIVE_HZ : hz > LIMIT_MAX_HZ ? LIMIT_MAX_HZ : hz;
}

double frame_limit_hz(void) {
    const char *v = cfg_value("CRAFTED_FPS_LIMIT");
    double hz;
    if (!strcmp(v, "unlimited")) return INFINITY;
    hz = !strcmp(v, "display") ? frame_display_limit() : atoi(v);
    if (hz <= 0 || hz == GAME_NATIVE_HZ) return 0.0;
    if (hz < LIMIT_MIN_HZ) hz = LIMIT_MIN_HZ;
    if (hz > LIMIT_MAX_HZ) hz = LIMIT_MAX_HZ;
    return hz;
}

// Toggle UE4's r.DepthOfFieldQuality (GameThread + RenderThread values) live from CRAFTED_DOF.
static void dof_present(void) {
    if (!dof_cvar_slot || dof_state < 0) return;
    uint64_t dp = __atomic_load_n((const volatile uint64_t *)(uintptr_t)dof_cvar_slot, __ATOMIC_ACQUIRE);
    if (!dp || (dp & 3) || dp >= RT_ADDRESS_LIMIT) return;
    if (dp != dof_data_ptr) {
        if (!mem_guest_readable(dp, 8)) return;
        dof_data_ptr = dp;
    }
    volatile int32_t *v = (volatile int32_t *)(uintptr_t)dp;
    if (!dof_state) {
        int32_t gt = __atomic_load_n(&v[0], __ATOMIC_ACQUIRE);
        int32_t rt = __atomic_load_n(&v[1], __ATOMIC_ACQUIRE);
        if (gt == 0 && rt == 0) return;   // wait for UE4's console variable init before latching
        if (gt != CVAR_DOF_EXPECT_NATIVE || rt != CVAR_DOF_EXPECT_NATIVE) {
            rt_log("dof: r.DepthOfFieldQuality reads gt=%d rt=%d (expected %d); left alone",
                   gt, rt, CVAR_DOF_EXPECT_NATIVE);
            dof_state = -1;
            return;
        }
        dof_orig = gt;
        dof_state = 1;
    }
    int want_off = cfg_dof() == CFG_DOF_OFF;
    int32_t want = want_off ? 0 : dof_orig;
    int32_t gt = __atomic_load_n(&v[0], __ATOMIC_RELAXED);
    int32_t rt = __atomic_load_n(&v[1], __ATOMIC_RELAXED);
    if (gt != want || rt != want) {
        __atomic_store_n(&v[0], want, __ATOMIC_RELEASE);
        __atomic_store_n(&v[1], want, __ATOMIC_RELEASE);
        rt_log("dof: r.DepthOfFieldQuality set to %d (%s) at present %llu",
               want, want_off ? "off" : "on", (unsigned long long)rt_presents());
    }
}

// Applies the engine fields for the mode selected by CRAFTED_FPS_LIMIT. Returns the GEngine pointer (0 if not ready).
static uint64_t frame_rate_engine(uint64_t *e_out) {
    if (!engine_slot || engine_state < 0) return 0;
    uint64_t e = *(volatile uint64_t *)(uintptr_t)engine_slot;
    if (!e) return 0;
    volatile uint8_t *flags = (volatile uint8_t *)(uintptr_t)(e + ENGINE_FLAGS);
    if (!engine_state) {
        float rate;
        memcpy(&rate, (const void *)(uintptr_t)(e + ENGINE_FIXED_RATE), 4);
        if (rate == 0) return 0;
        if (!!(*flags & ENGINE_FIXED_BIT) != ENGINE_EXPECT_FIXED || rate != ENGINE_NATIVE_HZ) {
            rt_log("frame rate: the engine's fixed frame rate reads %d at %.3g, not %d at %.3g; left alone",
                   !!(*flags & ENGINE_FIXED_BIT), rate, ENGINE_EXPECT_FIXED, ENGINE_NATIVE_HZ);
            engine_state = -1;
            return 0;
        }
        orig_smooth_bit = (uint8_t)(*flags & ENGINE_SMOOTH_BIT);
        orig_upper_type = *(volatile uint8_t *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER_TYPE);
        orig_newfrc_bit = (uint8_t)(*(volatile uint8_t *)(uintptr_t)(e + ENGINE_NEW_FRC) & ENGINE_NEW_FRC_BIT);
        orig_blend = *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND);
        engine_state = 1;
    }
    double hz = frame_limit_hz();
    int want = isinf(hz) ? FR_VARIABLE : hz == 0.0 ? FR_NATIVE : FR_FIXED;
    volatile uint8_t *newfrc = (volatile uint8_t *)(uintptr_t)(e + ENGINE_NEW_FRC);
    volatile uint8_t *upper_type = (volatile uint8_t *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER_TYPE);
    volatile float *fixed_rate = (volatile float *)(uintptr_t)(e + ENGINE_FIXED_RATE);
    if (want != fr_mode) {
        int prev = fr_mode;
        fr_mode = want;
        fr_last_tick_ns = 0;
        fr_debt = 0;
        fr_real_sum = fr_game_sum = fr_eng_sum = 0;
        fr_log_ns = 0;
        fr_log_ticks = fr_cap_frames = fr_resets = 0;
        if (want == FR_NATIVE) {
            *flags = (uint8_t)((*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT)) | orig_smooth_bit);
            *newfrc = (uint8_t)((*newfrc & ~ENGINE_NEW_FRC_BIT) | orig_newfrc_bit);
            *upper_type = orig_upper_type;
            *fixed_rate = ENGINE_NATIVE_HZ;
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = orig_blend;
            app_fixed_dt_follow(1);
            if (prev != FR_NONE)
                rt_log("frame rate: native pacing restored (60 fps gameplay, 30 fps on title/map) at present %llu",
                       (unsigned long long)rt_presents());
        } else if (want == FR_VARIABLE) {
            *flags = (uint8_t)(*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT));
            *newfrc = (uint8_t)(*newfrc & ~ENGINE_NEW_FRC_BIT);
            *upper_type = 2;
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = orig_blend;
            app_fixed_dt_follow(0);
            rt_log("frame rate: variable delta time 1.0x enabled (CRAFTED_FPS_LIMIT=unlimited) at present %llu",
                   (unsigned long long)rt_presents());
        } else {
            fr_target_hz = hz;
            fr_step = 1.0 / hz;
            // Nintendo's new frame rate control drives the engine's fixed step: ideal FPS at +0x76c and the
            // smoothing upper bound at +0x764. Fixed-frame-rate flag stays off.
            *flags = (uint8_t)(*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT));
            *newfrc = (uint8_t)((*newfrc & ~ENGINE_NEW_FRC_BIT) | ENGINE_NEW_FRC_BIT);
            *(volatile float *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER) = (float)(hz > 200.0 ? hz : 200.0);
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_IDEAL) = (float)hz;
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = 1.0f;   // FrameCtrlAverageFrameTimeBlendRate: follow the step at once
            app_fixed_dt_follow(0);
            rt_log("frame rate: fixed step at %.3g fps (1/%.3g s; clock correction max 1/30 s) at present %llu%s",
                   hz, fr_step, (unsigned long long)rt_presents(), hz > 60.0 ? "" : " [custom limit]");
        }
    }
    if (e_out) *e_out = e;
    return e;
}

// Per-frame clock correction for fixed-step modes. Called once per game frame from nn::oe::TryPopNotificationMessage
// (the engine's per-frame notification poll, runtime/ov_system.c ov_try_pop).
void frame_rate_tick(void) {
    uint64_t e = frame_rate_engine(NULL);
    if (!e || fr_mode != FR_FIXED) {
        if (fr_debug < 0 && cfg_get("CRAFTED_FR_DEBUG")) fr_debug = 1;
        if (e && fr_debug && fr_mode == FR_NATIVE) {
            static uint64_t last;
            uint64_t now = plat_now_ns();
            if (last) {
                double dt = (double)(now - last) * 1e-9;
                double edt = *(const volatile double *)(uintptr_t)app_dt_addr;
                rt_log("fr debug native: dt %.3f ms appdt %.3f ms", dt * 1e3, edt * 1e3);
            }
            last = now;
        }
        return;
    }
    if (fr_debug < 0) fr_debug = cfg_get("CRAFTED_FR_DEBUG") != NULL;
    uint64_t now = plat_now_ns();
    double base = 1.0 / fr_target_hz;
    double dt = fr_last_tick_ns ? (double)(now - fr_last_tick_ns) * 1e-9 : 0.0;
    if (fr_last_tick_ns && dt > 0.0 && dt < base * 0.5) return;   // more than one poll in the same frame
    if (!fr_last_tick_ns || !gfx_window_focused() || dt <= 0.0 || dt > PAUSE_RESET_SEC) {
        fr_step = base;
        fr_debt = 0.0;
        fr_resets++;
    } else {
        // Clock debt correction: normal frames advance one fixed base step. Jitter within 1.5 base steps is
        // absorbed by the debt; if real time runs ahead beyond that (the PC cannot keep up), the step grows by the
        // excess and settles at the real frame interval, capped at 1/30 s. Capped time is dropped, never paid back
        // later as fast-forward, so the game never runs slow before the cap and never faster than real time.
        double threshold = 1.5 * base;
        double avail = fr_debt + dt;
        double step = base;
        if (avail > threshold) {
            step = base + (avail - threshold);
            if (step > MAX_STEP_SEC) {
                step = MAX_STEP_SEC;
                fr_cap_frames++;
            }
        }
        fr_debt = avail - step;
        if (fr_debt < -base) fr_debt = -base;
        if (fr_debt > threshold - base) fr_debt = threshold - base;   // capped time is lost, never paid back as fast-forward
        fr_step = step;
        fr_real_sum += dt;
        fr_game_sum += step;
        double edt = *(const volatile double *)(uintptr_t)app_dt_addr;   // the engine's actual FApp::DeltaTime
        if (edt > 0.0 && edt < 0.5) fr_eng_sum += edt;
        if (fr_debug)
            rt_log("fr debug: poll %llu dt %.3f ms step %.3f ms appdt %.3f ms blend %.3f",
                   (unsigned long long)fr_log_ticks, dt * 1e3, step * 1e3, edt * 1e3,
                   *(const volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND));
    }
    fr_last_tick_ns = now;
    volatile uint8_t *flags = (volatile uint8_t *)(uintptr_t)(e + ENGINE_FLAGS);
    volatile uint8_t *newfrc = (volatile uint8_t *)(uintptr_t)(e + ENGINE_NEW_FRC);
    float ours = (float)(1.0 / fr_step);
    if (fr_debug) {
        float cur_ideal = *(const volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_IDEAL);
        if (cur_ideal != ours && (cur_ideal > ours * 1.01f || cur_ideal < ours * 0.99f))
            rt_log("fr debug: ideal FPS was changed to %.3f (ours %.3f) before poll %llu", cur_ideal, ours,
                   (unsigned long long)fr_log_ticks);
    }
    uint8_t want_flags = (uint8_t)(*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT));
    if (*flags != want_flags) *flags = want_flags;
    if (!(*newfrc & ENGINE_NEW_FRC_BIT)) *newfrc = (uint8_t)((*newfrc & ~ENGINE_NEW_FRC_BIT) | ENGINE_NEW_FRC_BIT);
    *(volatile float *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER) = (float)(fr_target_hz > 200.0 ? fr_target_hz : 200.0);
    *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_IDEAL) = ours;
    *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = 1.0f;
    if (!fr_log_ns) fr_log_ns = now;
    if (++fr_log_ticks >= 600) {
        if (fr_real_sum > 0.0)
            rt_log("frame rate: fixed %.3g fps, game clock %.2f%% (engine %.2f%%) of real time over %llu frames (real %.3f s, game %.3f s, engine %.3f s), resets %llu, cap hits %llu, step now %.3f ms",
                   fr_target_hz, 100.0 * fr_game_sum / fr_real_sum, 100.0 * fr_eng_sum / fr_real_sum,
                   (unsigned long long)fr_log_ticks, fr_real_sum, fr_game_sum, fr_eng_sum,
                   (unsigned long long)fr_resets, (unsigned long long)fr_cap_frames, fr_step * 1e3);
        fr_log_ticks = 0, fr_real_sum = fr_game_sum = fr_eng_sum = 0.0;
        fr_cap_frames = 0;
    }
}

// Each present: re-assert the fixed fields the game's 30/60 setter does not own, and run the DOF toggle.
void frame_rate_present(void) {
    dof_present();
    uint64_t e = frame_rate_engine(NULL);
    if (!e || fr_mode != FR_FIXED) return;
    volatile uint8_t *flags = (volatile uint8_t *)(uintptr_t)(e + ENGINE_FLAGS);
    volatile uint8_t *newfrc = (volatile uint8_t *)(uintptr_t)(e + ENGINE_NEW_FRC);
    uint8_t want_flags = (uint8_t)(*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT));
    if (*flags != want_flags) *flags = want_flags;
    if (!(*newfrc & ENGINE_NEW_FRC_BIT)) *newfrc = (uint8_t)((*newfrc & ~ENGINE_NEW_FRC_BIT) | ENGINE_NEW_FRC_BIT);
    float upper = (float)(fr_target_hz > 200.0 ? fr_target_hz : 200.0);
    if (*(volatile float *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER) != upper)
        *(volatile float *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER) = upper;
    float want_rate = (float)(1.0 / fr_step);
    if (*(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_IDEAL) != want_rate)
        *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_IDEAL) = want_rate;
    if (*(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) != 1.0f)
        *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = 1.0f;
    app_fixed_dt_follow(0);
}
