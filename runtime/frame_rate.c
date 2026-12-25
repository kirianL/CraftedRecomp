// Frame limit control (CRAFTED_FPS_LIMIT) for Yoshi's Crafted World (UE4 4.18.3, NintendoSDK 4.4.1).
//
// - Native cap: 60 fps in gameplay (NVN present interval 1; some screens such as the 3D title set interval 2 for
//   30 Hz). Nintendo's new frame rate control (bUseNewFrameRateCtrl, byte +0x768 bit 0x1, ideal FPS 60 at +0x76c)
//   forces FApp::DeltaTime = 1/60 every frame regardless of real frame time.
// - Above 60 fps (or "display" / "unlimited"), the runtime switches UEngine to bUseFixedFrameRate = 1 at the
//   requested limit (capped at 240), turns bUseNewFrameRateCtrl off, and copies FApp::DeltaTime into
//   FApp::FixedDeltaTime so sequence players advance in real time instead of accelerating.
// - At or below 60 fps the engine fields are left at their native values.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "dispatch.h"
#include "game_profile.h"
#include "gfx.h"
#include "host.h"

#define ENGINE_PTR 0x6036b38u        // global holding a pointer to the GEngine slot
#define ENGINE_TICK 0x24b9d30u       // main offset of UEngine::UpdateTimeAndHandleMaxTickRate (UE4 4.18.3)
#define ENGINE_FLAGS 0x750u          // bUseFixedFrameRate in bit 0x40, bSmoothFrameRate in bit 0x20
#define ENGINE_FIXED_BIT 0x40u
#define ENGINE_FIXED_RATE 0x754u     // float FixedFrameRate, 60
#define ENGINE_NEW_FRC 0x768u        // Nintendo frame rate control, bit 0x1
#define ENGINE_NEW_FRC_BIT 0x1u
#define ENGINE_NATIVE_HZ 60.0f
#define ENGINE_EXPECT_FIXED 0
#define APP_FIXED_DT_SLOT 0x6036bb8u // globals holding pointers to FApp fields
#define APP_DT_SLOT 0x6036c38u
#define APP_BENCHMARKING_SLOT 0x6036a38u
#define APP_FIXED_STEP_SLOT 0x6036a40u
#define GAME_NATIVE_HZ CRAFTED_NATIVE_HZ
#define LIMIT_MIN_HZ 20
#define LIMIT_MAX_HZ 240

static uint64_t engine_slot;
static int engine_state;       // 0 not checked yet, 1 matched, -1 left alone
static uint64_t app_fixed_dt_addr, app_dt_addr, app_bench_addr, app_step_addr;
static int app_state;
static double app_fixed_dt;
static int app_unlocked;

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
        rt_log("frame rate: FApp::FixedDeltaTime was %g; it follows the frame time above %d fps", v, GAME_NATIVE_HZ);
    }
    if (*(const volatile uint8_t *)(uintptr_t)app_bench_addr ||
        *(const volatile uint8_t *)(uintptr_t)app_step_addr)
        return;
    double dt = *(const volatile double *)(uintptr_t)app_dt_addr;
    if (dt > 0) *fdt = dt;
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
}

int game_native_hz(void) { return GAME_NATIVE_HZ; }

int frame_display_limit(void) {
    double d = gfx_window_refresh_hz();
    int hz = d >= LIMIT_MIN_HZ ? (int)(d + 0.5) : 60;
    return hz <= GAME_NATIVE_HZ ? GAME_NATIVE_HZ : hz > LIMIT_MAX_HZ ? LIMIT_MAX_HZ : hz;
}

double frame_limit_hz(void) {
    const char *v = cfg_value("CRAFTED_FPS_LIMIT");
    int hz;
    if (!strcmp(v, "unlimited")) return INFINITY;
    hz = !strcmp(v, "display") ? frame_display_limit() : atoi(v);
    if (hz <= GAME_NATIVE_HZ) return 0;
    return hz > LIMIT_MAX_HZ ? LIMIT_MAX_HZ : hz;
}

void frame_rate_present(void) {
    if (!engine_slot || engine_state < 0) return;
    uint64_t e = *(volatile uint64_t *)(uintptr_t)engine_slot;
    if (!e) return;
    volatile uint8_t *flags = (volatile uint8_t *)(uintptr_t)(e + ENGINE_FLAGS);
    if (!engine_state) {
        float rate;
        memcpy(&rate, (const void *)(uintptr_t)(e + ENGINE_FIXED_RATE), 4);
        if (rate == 0) return;
        if (!!(*flags & ENGINE_FIXED_BIT) != ENGINE_EXPECT_FIXED || rate != ENGINE_NATIVE_HZ) {
            rt_log("frame rate: the engine's fixed frame rate reads %d at %.3g, not %d at %.3g; left alone",
                   !!(*flags & ENGINE_FIXED_BIT), rate, ENGINE_EXPECT_FIXED, ENGINE_NATIVE_HZ);
            engine_state = -1;
            return;
        }
        engine_state = 1;
    }
    double hz = frame_limit_hz();
    volatile uint8_t *newfrc = (volatile uint8_t *)(uintptr_t)(e + ENGINE_NEW_FRC);
    float rate;
    memcpy(&rate, (const void *)(uintptr_t)(e + ENGINE_FIXED_RATE), 4);
    if (hz == 0) {
        if (*flags & ENGINE_FIXED_BIT) *flags = (uint8_t)(*flags & ~ENGINE_FIXED_BIT);
        if (!(*newfrc & ENGINE_NEW_FRC_BIT)) *newfrc = (uint8_t)(*newfrc | ENGINE_NEW_FRC_BIT);
        if (rate != ENGINE_NATIVE_HZ) memcpy((void *)(uintptr_t)(e + ENGINE_FIXED_RATE), &(float){ENGINE_NATIVE_HZ}, 4);
        app_fixed_dt_follow(1);
        return;
    }
    float want = isinf(hz) ? (float)LIMIT_MAX_HZ : (float)hz;
    if (!(*flags & ENGINE_FIXED_BIT) || (*newfrc & ENGINE_NEW_FRC_BIT) || rate != want) {
        memcpy((void *)(uintptr_t)(e + ENGINE_FIXED_RATE), &want, 4);
        *flags = (uint8_t)(*flags | ENGINE_FIXED_BIT);
        *newfrc = (uint8_t)(*newfrc & ~ENGINE_NEW_FRC_BIT);
        rt_log("frame rate: fixed rate at %g fps at present %llu", want, (unsigned long long)rt_presents());
    }
    app_fixed_dt_follow(0);
}
