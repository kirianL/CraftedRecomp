// Frame limit and clock control (CRAFTED_FPS_LIMIT) for Yoshi's Crafted World (UE4 4.18.3, NintendoSDK 4.4.1).
// Versioned main-image offsets are selected by the main NSO Build ID: 1.0.1 (44ae9fd12897c7028bdc393bb0d833d3) is
// active and verified; 1.0.0 (7253a3bbe715d0922d83a27f62b9e065) is catalogued with its offsets unpopulated and is
// rejected at boot until verified.
//
// Modes, selected from the limit every frame:
// - Native 60 (default): engine fields follow the game's native 60 Hz path; screens where the game's 30/60 setter
//   main+0x61c61c asks for 30 Hz (title, world map, menus; nvn.SyncInterval 2) are unlocked to 60 Hz by default
//   unless CRAFTED_FR_RESPECT_INTERVAL=1 opts back into the Switch 30 Hz cap.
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
//
// Render quality switches (live UE4 console variables, per present; see cvars_present):
// - CRAFTED_DYNAMIC_RES=off/0 (default): r.DynamicResolution.Quality is held at 0 so UE4's dynamic resolution
//   (which scales the game's internal resolution through r.DynamicResolution.LevelN on top of r.ScreenPercentage,
//   fixed by the game at 66% once at startup) stops changing the internal render size in gameplay. With on/1 the
//   variable is left to the game (Switch behavior: 1 in gameplay). runtime/gfx_res.c reads the same setting for the
//   host's own 3D render-scale adaptation, so both layers follow one switch.
// - CRAFTED_AA=off or smaa: native UE4 AA is off (r.PostProcessAAQuality 0, r.DefaultFeature.AntiAliasing 0); SMAA
//   is drawn by runtime/vk_smaa. CRAFTED_AA=fxaa: native FXAA (r.PostProcessAAQuality at the game's value,
//   r.DefaultFeature.AntiAliasing 1).
// - CRAFTED_SHADOWS / CRAFTED_BLOOM=on (default): the game's own values, tracked live and restored after an off
//   period. off: r.ShadowQuality / r.BloomQuality held at 0.
// - CRAFTED_VIGNETTE=on (default): the game's own r.Tonemapper.Quality, tracked live and restored after an off
//   period. off: r.Tonemapper.Quality held at 1, the lowest UE4 4.18 tonemapper quality that drops the vignette
//   (and the grain and film shadow tint) while keeping the filmic tonemapper and its film contrast. The game's
//   scalability lowers Quality from its registered default 5 to 2.
// - CRAFTED_SHARPEN=0 (default, off): percent 0 to 100 mapped to r.Tonemapper.Sharpen 0.0 to 1.0 (the engine
//   clamps the CVar at 10); 0 leaves the game's own value (0.0) alone, higher values hold the CVar and restoring
//   0 restores the tracked original.
// The game applies its scalability values a moment after the CVars exist (r.ShadowQuality 5 -> 3, r.BloomQuality
// 5 -> 3, r.DefaultFeature.AntiAliasing 2 -> 1, r.DynamicResolution.Quality 0 -> 1, r.Tonemapper.Quality 5 -> 2);
// nothing is latched or written until those defaults have moved, so "on" and the captured originals are the
// game's values and not the registration defaults.
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---- Versioned game profiles indexed by main NSO Build ID ----
// Only values located and verified from a local extraction of the exact Build ID may be populated. The Build ID is
// read from the NSO0 header of exefs/main (bytes 0x40..0x60, trailing NULs trimmed); unknown Build IDs and known
// profiles that are not populated yet are rejected at boot instead of applying another version's offsets.
enum { GAME_PROFILE_OK = 0, GAME_PROFILE_UNKNOWN = -1, GAME_PROFILE_UNPOPULATED = -2 };

typedef struct {
    const char *build_id;
    const char *version;
    int populated;
    uint32_t engine_ptr;              // global holding a pointer to the GEngine slot
    uint32_t engine_tick;             // main offset of UEngine::UpdateTimeAndHandleMaxTickRate (UE4 4.18.3)
    uint32_t engine_mode_fn;          // main offset of the game's 30/60 mode setter
    uint32_t app_fixed_dt_slot;       // globals holding pointers to FApp fields
    uint32_t app_dt_slot;
    uint32_t app_benchmarking_slot;
    uint32_t app_fixed_step_slot;
    uint32_t cvar_dof_data_slot;      // CVarDepthOfFieldQuality.Data (TConsoleVariableData<int32>*, UE4 4.18.3)
    uint32_t cvar_bloom_data_slot;    // r.BloomQuality, registered default 5
    uint32_t cvar_shadow_data_slot;   // r.ShadowQuality, registered default 5
    uint32_t cvar_post_aa_data_slot;  // r.PostProcessAAQuality, registered default 4
    uint32_t cvar_screen_pct_data_slot; // r.ScreenPercentage (float), registered default 100, read for logs only
    uint32_t cvar_feature_aa_data_slot; // r.DefaultFeature.AntiAliasing, registered default 2 (TAA); game uses 1 (FXAA)
    uint32_t cvar_dyn_res_data_slot;    // r.DynamicResolution.Quality, registered default 0; game uses 1 in gameplay
    uint32_t cvar_tonemap_q_data_slot;  // r.Tonemapper.Quality, registered default 5; game scalability sets 2
    uint32_t cvar_sharpen_data_slot;    // r.Tonemapper.Sharpen (float), registered default 0.0
    uint32_t cvar_reg_post_fn;        // main offset of the renderer CVar registration block (signature check)
    uint32_t cvar_reg_drs_fn;         // main offset of the dynamic resolution CVar registration block
    uint32_t cvar_reg_tonemap_fn;     // main offset of the postprocess CVar block that registers r.Tonemapper.Sharpen
} GameProfile;

static const GameProfile game_profiles[] = {
    {
        .build_id = "44ae9fd12897c7028bdc393bb0d833d3",
        .version = "1.0.1",
        .populated = 1,
        .engine_ptr = 0x6036b38u,
        .engine_tick = 0x24b9d30u,
        .engine_mode_fn = 0x61c61cull,
        .app_fixed_dt_slot = 0x6036bb8u,
        .app_dt_slot = 0x6036c38u,
        .app_benchmarking_slot = 0x6036a38u,
        .app_fixed_step_slot = 0x6036a40u,
        .cvar_dof_data_slot = 0x6098d50u,
        .cvar_bloom_data_slot = 0x6098c48u,
        .cvar_shadow_data_slot = 0x6098ca8u,
        .cvar_post_aa_data_slot = 0x6098cd8u,
        .cvar_screen_pct_data_slot = 0x6098d68u,
        .cvar_feature_aa_data_slot = 0x69073f0u,
        .cvar_dyn_res_data_slot = 0x6907510u,
        .cvar_tonemap_q_data_slot = 0x6907468u,
        .cvar_sharpen_data_slot = 0x68a8bb0u,
        .cvar_reg_post_fn = 0xab4a58u,
        .cvar_reg_drs_fn = 0x2320d28u,
        .cvar_reg_tonemap_fn = 0x1655facull,
    },
    {
        // Local base v0 main Build ID (1.0.0). No offset has been located/verified for this profile yet, so it stays
        // zeroed and is refused at boot until a local 1.0.0 audit populates every field above.
        .build_id = "7253a3bbe715d0922d83a27f62b9e065",
        .version = "1.0.0",
        .populated = 0,
    },
};

// Parses the Build ID from the first 0x60 bytes of an NSO0 header (bytes 0x40..0x60, trailing NULs trimmed) into
// lowercase hex. Returns 0 on success, non-zero for a malformed or empty header.
static int game_profile_parse_build_id(const uint8_t *hdr, size_t len, char out[65]) {
    if (len < 0x60 || memcmp(hdr, "NSO0", 4) != 0) return -1;
    size_t n = 0x20;
    while (n > 0 && hdr[0x40 + n - 1] == 0) n--;
    if (n == 0) return -2;
    for (size_t i = 0; i < n; i++) snprintf(out + 2 * i, 3, "%02x", hdr[0x40 + i]);
    out[2 * n] = '\0';
    return 0;
}

// Reads only the header of exefs/main (path) and extracts its NSO0 Build ID.
static int game_profile_read_build_id(const char *path, char out[65]) {
#ifdef CRAFTED_GAME_PROFILE_TEST
    FILE *f = fopen(path, "rb");
#else
    extern FILE *plat_fopen(const char *path, const char *mode);
    FILE *f = plat_fopen(path, "rb");
#endif
    if (!f) return -1;
    uint8_t hdr[0x60];
    size_t n = fread(hdr, 1, sizeof hdr, f);
    fclose(f);
    return game_profile_parse_build_id(hdr, n, out);
}

static const GameProfile *game_profile_find(const char *build_id) {
    if (!build_id) return NULL;
    for (size_t i = 0; i < sizeof game_profiles / sizeof game_profiles[0]; i++)
        if (!strcmp(game_profiles[i].build_id, build_id)) return &game_profiles[i];
    return NULL;
}

// Selects the profile whose Build ID matches: GAME_PROFILE_OK (with *out set), GAME_PROFILE_UNPOPULATED for a known
// profile without verified offsets, or GAME_PROFILE_UNKNOWN.
static int game_profile_select(const char *build_id, const GameProfile **out) {
    const GameProfile *p = game_profile_find(build_id);
    if (!p) return GAME_PROFILE_UNKNOWN;
    if (!p->populated) return GAME_PROFILE_UNPOPULATED;
    if (out) *out = p;
    return GAME_PROFILE_OK;
}

#ifndef CRAFTED_GAME_PROFILE_TEST
#include "cfg.h"
#include "dispatch.h"
#include "frame_pace.h"
#include "game_profile.h"
#include "gfx.h"
#include "host.h"
#include "platform/platform.h"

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
#define ENGINE_NEW_FRC_AVG_TIME 0xbe0u // float smoothed frame time (s) that the new FRC returns as the tick delta
#define ENGINE_NATIVE_HZ 60.0f
#define ENGINE_EXPECT_FIXED 0
#define CVAR_DOF_EXPECT_NATIVE 2
// Render CVar data slots (TConsoleVariableData<int32>* slots, UE4 4.18.3) come from the selected version profile:
// the first group is filled by the renderer CVar registration block, the second by the dynamic resolution block;
// both blocks store the data pointer at their shown offsets (see docs/yoshi-port.md).
#define CVAR_BLOOM_DEFAULT 5
#define CVAR_SHADOW_DEFAULT 5
#define CVAR_POST_AA_DEFAULT 4
#define CVAR_FEATURE_AA_DEFAULT 2
#define CVAR_TONEMAP_Q_DEFAULT 5             // registration default; the game's scalability lowers it to 2
#define CVAR_TONEMAP_Q_VIGNETTE_OFF 1        // UE4 4.18 quality 1 keeps the filmic tonemapper and film contrast, drops vignette/grain/shadow tint
#define CVAR_SHARPEN_UNIT 100.0f             // CRAFTED_SHARPEN percent 0..100 -> r.Tonemapper.Sharpen 0.0..1.0
#define CVAR_SETTLE_NS 10000000000ull        // wait at most this long for the game's scalability values
#define GAME_NATIVE_HZ CRAFTED_NATIVE_HZ
#define LIMIT_MIN_HZ 20
#define LIMIT_MAX_HZ 240
#define MAX_STEP_SEC (1.0 / 30.0)
#define PAUSE_RESET_SEC 0.1

enum { FR_NONE, FR_NATIVE, FR_VARIABLE, FR_FIXED };

static const GameProfile *fr_profile;   // selected by frame_rate_select_profile (main Build ID)
static uint64_t engine_slot;
static int engine_state;       // 0 not checked yet, 1 matched, -1 left alone
static uint64_t dof_cvar_slot, dof_data_ptr;
static int dof_state;          // 0 waiting for UE4 init, 1 matched, -1 left alone
static int32_t dof_orig = CVAR_DOF_EXPECT_NATIVE;
// TConsoleVariableData<int32> pointers live in globals of main; each slot is read atomically, checked with
// mem_guest_readable and cached like the DOF one.
typedef struct {
    uint32_t slot;             // main offset of the global holding TConsoleVariableData<int32>*
    uint64_t addr;             // guest address of that global (0: not installed)
    uint64_t data;             // cached data pointer
    const char *name;          // CVar name for logs
} CvarSlot;
// Slots are filled from fr_profile in frame_rate_install (each version profile carries its own offsets).
static CvarSlot cv_bloom = {0, 0, 0, "r.BloomQuality"};
static CvarSlot cv_shadow = {0, 0, 0, "r.ShadowQuality"};
static CvarSlot cv_post_aa = {0, 0, 0, "r.PostProcessAAQuality"};
static CvarSlot cv_screen_pct = {0, 0, 0, "r.ScreenPercentage"};
static CvarSlot cv_feature_aa = {0, 0, 0, "r.DefaultFeature.AntiAliasing"};
static CvarSlot cv_dyn_res = {0, 0, 0, "r.DynamicResolution.Quality"};
static CvarSlot cv_tonemap_q = {0, 0, 0, "r.Tonemapper.Quality"};
static CvarSlot cv_sharpen = {0, 0, 0, "r.Tonemapper.Sharpen"};
static int cvars_ok;           // 1 when main carried the expected registration blocks and all slots are inside it
static int cvars_state;        // 0 waiting for UE4 and the game's scalability values, 1 latched, -1 left alone
static uint64_t cvars_install_ns;
static int32_t cv_orig_post_aa = 4, cv_orig_shadow = 3, cv_orig_bloom = 3;
static int32_t cv_orig_tonemap_q = CVAR_TONEMAP_Q_DEFAULT;
static float cv_orig_sharpen;
static int cv_ctl_shadow, cv_ctl_bloom, cv_ctl_dyn_res, cv_ctl_vignette, cv_ctl_sharpen;   // 1 while we hold the CVar
static float cv_held_sharpen;     // last sharpen value we wrote (to tell a live setting change from a game write)
static int32_t cv_last_dyn_res;   // last non-zero r.DynamicResolution.Quality the game asked for (Switch: 1)
static uint64_t app_fixed_dt_addr, app_dt_addr, app_bench_addr, app_step_addr;
static int app_state;
static double app_fixed_dt;
static int app_unlocked;
static uint8_t orig_smooth_bit, orig_upper_type, orig_newfrc_bit;
static float orig_blend = 0.1f, orig_avg_time;
static int fr_mode = FR_NONE;
static double fr_target_hz, fr_step = 1.0 / 60.0, fr_debt;
static double fr_dt_ema;
static int fr_hyst_active;
static uint64_t fr_last_tick_ns;
static uint64_t fr_log_ticks, fr_cap_frames, fr_resets;
static double fr_real_sum, fr_game_sum, fr_eng_sum;
static uint64_t fr_log_ns;
static volatile int fr_win_interval = 1;
static volatile uint64_t fr_win_period_ns;
static int fr_debug = -1;

// Called by nvn_api_obj.c whenever the game window's present interval or paced period is computed.
void frame_rate_note_window_interval(int interval, uint64_t period_ns) {
    __atomic_store_n(&fr_win_interval, interval, __ATOMIC_RELAXED);
    __atomic_store_n(&fr_win_period_ns, period_ns, __ATOMIC_RELAXED);
}

// Opt-in override CRAFTED_FPS_60_NATIVE=0 routes a 60 FPS limit through FR_FIXED instead of FR_NATIVE.
// Unset or 1 preserves the existing native 60 behavior.
static int fps_60_native(void) {
    const char *v = cfg_get("CRAFTED_FPS_60_NATIVE");
    if (!v || !*v) return 1;
    return strcmp(v, "0") != 0 && !cfg_ci_eq(v, "off") && !cfg_ci_eq(v, "false") && !cfg_ci_eq(v, "no");
}

static int fr_respect_interval_on(void) {
    return fr_parse_respect_interval(cfg_get("CRAFTED_FR_RESPECT_INTERVAL"));
}

static int fr_hysteresis_on(void) {
    const char *v = cfg_get("CRAFTED_FR_HYSTERESIS");
    if (!v || !*v) return 1;
    return strcmp(v, "0") != 0 && !cfg_ci_eq(v, "off") && !cfg_ci_eq(v, "false") && !cfg_ci_eq(v, "no");
}

static const char *fr_mode_name(int mode) {
    switch (mode) {
    case FR_NATIVE: return "FR_NATIVE";
    case FR_FIXED: return "FR_FIXED";
    case FR_VARIABLE: return "FR_VARIABLE";
    default: return "FR_NONE";
    }
}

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

// Reads the main NSO0 Build ID from exefs and activates the matching versioned profile. Called by boot.c before
// ldr_load so an unknown or unpopulated build is rejected with a clear error before any lifted code runs.
void frame_rate_select_profile(const char *exefs) {
    if (!exefs || !*exefs) rt_fatal("game profile: no ExeFS directory configured");
    char path[1024], build_id[65];
    snprintf(path, sizeof path, "%s/main", exefs);
    if (game_profile_read_build_id(path, build_id) != 0)
        rt_fatal("game profile: cannot read a main NSO0 Build ID from %s", path);
    const GameProfile *prof = NULL;
    int rc = game_profile_select(build_id, &prof);
    if (rc == GAME_PROFILE_OK) {
        fr_profile = prof;
        rt_log("game profile: Yoshi's Crafted World %s (main Build ID %s)", prof->version, prof->build_id);
        return;
    }
    if (rc == GAME_PROFILE_UNPOPULATED) {
        const GameProfile *known = game_profile_find(build_id);
        rt_fatal("game profile: Yoshi's Crafted World %s (main Build ID %s) is recognized but its versioned addresses "
                 "are not populated yet; refusing to run with another version's offsets",
                 known ? known->version : "?", build_id);
    }
    char known[512] = "";
    for (size_t i = 0; i < sizeof game_profiles / sizeof game_profiles[0]; i++) {
        const GameProfile *k = &game_profiles[i];
        snprintf(known + strlen(known), sizeof known - strlen(known), "%s%s %s (%s)", i ? ", " : "", k->version,
                 k->build_id, k->populated ? "populated" : "not populated");
    }
    rt_fatal("game profile: unsupported main Build ID %s from %s; known profiles: %s", build_id, path, known);
}

void frame_rate_install(void) {
    if (!fr_profile) frame_rate_select_profile(rt_config()->exefs);
    const GameProfile *prof = fr_profile;
    if (!prof || !prof->populated) {
        rt_log("frame rate: no populated game profile selected; the frame limit only paces presents");
        return;
    }
    const RtLoaded *m = ldr_module(0);
    if (strcmp(m->name, "main") || (uint64_t)prof->engine_ptr + 8 > m->size ||
        !rt_dispatch_lookup(m->base + prof->engine_tick)) {
        rt_log("frame rate: not the expected main; the frame limit only paces presents");
        return;
    }
    uint64_t slot = *(const uint64_t *)(uintptr_t)(m->base + prof->engine_ptr);
    if (slot < m->base || slot + 8 > m->base + m->size) {
        rt_log("frame rate: GEngine slot %#llx is outside main; the frame limit only paces presents",
               (unsigned long long)slot);
        return;
    }
    engine_slot = slot;
    uint64_t ptrs[4];
    const uint32_t slots[4] = {prof->app_fixed_dt_slot, prof->app_dt_slot, prof->app_benchmarking_slot,
                               prof->app_fixed_step_slot};
    for (int i = 0; i < 4; i++) {
        ptrs[i] = *(const uint64_t *)(uintptr_t)(m->base + slots[i]);
        if (ptrs[i] < m->base || ptrs[i] >= m->base + m->size) {
            rt_log("frame rate: FApp field %u (%#x) reads %#llx, outside main; the frame limit only paces presents",
                   i, slots[i], (unsigned long long)ptrs[i]);
            return;
        }
    }
    app_fixed_dt_addr = ptrs[0], app_dt_addr = ptrs[1], app_bench_addr = ptrs[2], app_step_addr = ptrs[3];
    if ((uint64_t)prof->cvar_dof_data_slot + 8 <= m->size) dof_cvar_slot = m->base + prof->cvar_dof_data_slot;
    cv_bloom.slot = prof->cvar_bloom_data_slot;
    cv_shadow.slot = prof->cvar_shadow_data_slot;
    cv_post_aa.slot = prof->cvar_post_aa_data_slot;
    cv_screen_pct.slot = prof->cvar_screen_pct_data_slot;
    cv_feature_aa.slot = prof->cvar_feature_aa_data_slot;
    cv_dyn_res.slot = prof->cvar_dyn_res_data_slot;
    cv_tonemap_q.slot = prof->cvar_tonemap_q_data_slot;
    cv_sharpen.slot = prof->cvar_sharpen_data_slot;
    // Signature of this exact main build for the render CVars: the two registration blocks exist and every data slot
    // is inside the image. Otherwise the render quality switches stay off (the frame limit and DOF are unaffected).
    if (rt_dispatch_lookup(m->base + prof->cvar_reg_post_fn) &&
        rt_dispatch_lookup(m->base + prof->cvar_reg_drs_fn) &&
        rt_dispatch_lookup(m->base + prof->cvar_reg_tonemap_fn) &&
        (uint64_t)cv_bloom.slot + 8 <= m->size && (uint64_t)cv_shadow.slot + 8 <= m->size &&
        (uint64_t)cv_post_aa.slot + 8 <= m->size && (uint64_t)cv_screen_pct.slot + 8 <= m->size &&
        (uint64_t)cv_feature_aa.slot + 8 <= m->size && (uint64_t)cv_dyn_res.slot + 8 <= m->size &&
        (uint64_t)cv_tonemap_q.slot + 8 <= m->size && (uint64_t)cv_sharpen.slot + 8 <= m->size) {
        CvarSlot *cslots[] = {&cv_bloom, &cv_shadow, &cv_post_aa, &cv_screen_pct, &cv_feature_aa, &cv_dyn_res,
                              &cv_tonemap_q, &cv_sharpen};
        for (unsigned i = 0; i < sizeof cslots / sizeof *cslots; i++) cslots[i]->addr = m->base + cslots[i]->slot;
        cvars_install_ns = plat_now_ns();
        cvars_ok = 1;
    } else {
        rt_log("cvars: main is not the expected %s render CVar layout; CRAFTED_AA, CRAFTED_SHADOWS, CRAFTED_BLOOM, "
               "CRAFTED_DYNAMIC_RES, CRAFTED_VIGNETTE and CRAFTED_SHARPEN leave the engine CVars alone", prof->version);
    }
    if (!rt_dispatch_lookup(m->base + prof->engine_mode_fn))
        rt_log("frame rate: the game's 30/60 mode setter main+%#llx was not found; fixed fields still apply",
               (unsigned long long)prof->engine_mode_fn);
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
    if (hz <= 0) return 0.0;
    if (hz == GAME_NATIVE_HZ && fps_60_native()) return 0.0;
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

// Reads the TConsoleVariableData<int32>* pointer from a CVar slot, with the same guest checks as the DOF toggle.
static volatile int32_t *cvar_data(CvarSlot *c) {
    if (!c->addr) return NULL;
    uint64_t dp = __atomic_load_n((const volatile uint64_t *)(uintptr_t)c->addr, __ATOMIC_ACQUIRE);
    if (!dp || (dp & 3) || dp >= RT_ADDRESS_LIMIT) return NULL;
    if (dp != c->data) {
        if (!mem_guest_readable(dp, 8)) return NULL;
        c->data = dp;
    }
    return (volatile int32_t *)(uintptr_t)dp;
}

static int32_t cvar_read(const volatile int32_t *v, int i) { return __atomic_load_n(&v[i], __ATOMIC_ACQUIRE); }

// GameThread value v[0], RenderThread value v[1], like the DOF toggle.
static void cvar_store_both(volatile int32_t *v, int32_t val) {
    __atomic_store_n(&v[0], val, __ATOMIC_RELEASE);
    __atomic_store_n(&v[1], val, __ATOMIC_RELEASE);
}

// TConsoleVariableData<float> has the same two-slot layout as the int32 one (v[0] GameThread, v[1]
// RenderThread): the pair is read and written as atomic 32-bit float bit patterns.
static float cvar_read_f32(const volatile int32_t *v, int i) {
    int32_t bits = __atomic_load_n(&v[i], __ATOMIC_ACQUIRE);
    float val;
    memcpy(&val, &bits, 4);
    return val;
}

static void cvar_store_both_f32(volatile int32_t *v, float val) {
    int32_t bits;
    memcpy(&bits, &val, 4);
    __atomic_store_n(&v[0], bits, __ATOMIC_RELEASE);
    __atomic_store_n(&v[1], bits, __ATOMIC_RELEASE);
}

// One of the three on/off render CVars. on: the game owns the CVar and its current value is tracked as the native
// one (so a later off -> on restores it). off: the CVar is held at 0 and logged once per change.
static void cvars_apply_onoff(CvarSlot *c, const char *setting, int32_t *orig, int *controlled, int want_off,
                              uint64_t present) {
    volatile int32_t *v = cvar_data(c);
    if (!v) return;
    int32_t gt = cvar_read(v, 0), rt = cvar_read(v, 1);
    if (!want_off) {
        if (*controlled) {
            cvar_store_both(v, *orig);
            *controlled = 0;
            rt_log("cvars: %s restored to %d (%s=on) at present %llu", c->name, *orig, setting,
                   (unsigned long long)present);
        } else if (gt == rt) {
            *orig = gt;
        }
        return;
    }
    if (!*controlled) {
        *controlled = 1;
        if (gt == rt) *orig = gt;
        if (gt != 0 || rt != 0) {
            cvar_store_both(v, 0);
            rt_log("cvars: %s set to 0 (%s=off, was %d) at present %llu", c->name, setting, gt,
                   (unsigned long long)present);
        } else {
            rt_log("cvars: %s held at 0 (%s=off) at present %llu", c->name, setting, (unsigned long long)present);
        }
    } else if (gt != 0 || rt != 0) {
        cvar_store_both(v, 0);
        rt_log("cvars: %s reset to 0 (%s=off, game wrote %d) at present %llu", c->name, setting, gt,
               (unsigned long long)present);
    }
}

// Native UE4 anti-aliasing. off and smaa want no native AA (SMAA is a renderer pass in runtime/vk_smaa); fxaa wants
// the game's post-process FXAA: r.PostProcessAAQuality at its captured value and r.DefaultFeature.AntiAliasing 1.
static void cvars_apply_aa(uint64_t present) {
    volatile int32_t *vp = cvar_data(&cv_post_aa), *vf = cvar_data(&cv_feature_aa);
    if (!vp || !vf) return;
    int mode = cfg_aa();
    int fxaa = mode == CFG_AA_FXAA;
    int32_t want_p = fxaa ? cv_orig_post_aa : 0;
    int32_t want_f = fxaa ? 1 : 0;
    int32_t pg = cvar_read(vp, 0), pr = cvar_read(vp, 1), fg = cvar_read(vf, 0), fr = cvar_read(vf, 1);
    if (pg == want_p && pr == want_p && fg == want_f && fr == want_f) return;
    cvar_store_both(vp, want_p);
    cvar_store_both(vf, want_f);
    const char *setting = fxaa ? "fxaa" : mode == CFG_AA_OFF ? "off" : "smaa";
    rt_log("cvars: native AA %s (CRAFTED_AA=%s): r.PostProcessAAQuality %d -> %d, r.DefaultFeature.AntiAliasing %d -> %d at present %llu",
           fxaa ? "FXAA" : "off", setting, pg, want_p, fg, want_f, (unsigned long long)present);
}

// UE4 dynamic resolution. off (default): r.DynamicResolution.Quality is held at 0, so the engine keeps the game's
// r.ScreenPercentage and stops picking r.DynamicResolution.LevelN per frame. on: the game's own values stand
// (Switch behavior, Quality 1 in gameplay); switching on live restores the last non-zero value the game asked for.
static void cvars_apply_dynres(uint64_t present) {
    volatile int32_t *v = cvar_data(&cv_dyn_res);
    if (!v) return;
    int on = cfg_bool("CRAFTED_DYNAMIC_RES");
    int32_t gt = cvar_read(v, 0), rt = cvar_read(v, 1);
    if (gt == rt && gt > 0) cv_last_dyn_res = gt;
    if (on) {
        if (cv_ctl_dyn_res) {
            int32_t back = cv_last_dyn_res > 0 ? cv_last_dyn_res : 0;
            if (back > 0) cvar_store_both(v, back);
            cv_ctl_dyn_res = 0;
            rt_log("cvars: r.DynamicResolution.Quality restored to %d (CRAFTED_DYNAMIC_RES=on, Switch behavior) at present %llu",
                   back, (unsigned long long)present);
        }
        return;
    }
    if (!cv_ctl_dyn_res) {
        cv_ctl_dyn_res = 1;
        if (gt != 0 || rt != 0) {
            cvar_store_both(v, 0);
            rt_log("cvars: r.DynamicResolution.Quality set to 0 (CRAFTED_DYNAMIC_RES=off, was %d) at present %llu", gt,
                   (unsigned long long)present);
        } else {
            rt_log("cvars: r.DynamicResolution.Quality held at 0 (CRAFTED_DYNAMIC_RES=off) at present %llu",
                   (unsigned long long)present);
        }
    } else if (gt != 0 || rt != 0) {
        cvar_store_both(v, 0);
        rt_log("cvars: r.DynamicResolution.Quality reset to 0 (CRAFTED_DYNAMIC_RES=off, game wrote %d) at present %llu",
               gt, (unsigned long long)present);
    }
}

// CRAFTED_VIGNETTE. on: the game owns r.Tonemapper.Quality and its current value is tracked as the native one (2
// after scalability). off: r.Tonemapper.Quality is held at 1, which in UE4 4.18 keeps the filmic tonemapper and
// its film contrast while disabling the vignette, the grain and the film shadow tint.
static void cvars_apply_vignette(uint64_t present) {
    volatile int32_t *v = cvar_data(&cv_tonemap_q);
    if (!v) return;
    int32_t gt = cvar_read(v, 0), rt = cvar_read(v, 1);
    if (cfg_vignette()) {
        if (cv_ctl_vignette) {
            cvar_store_both(v, cv_orig_tonemap_q);
            cv_ctl_vignette = 0;
            rt_log("cvars: r.Tonemapper.Quality restored to %d (CRAFTED_VIGNETTE=on) at present %llu",
                   cv_orig_tonemap_q, (unsigned long long)present);
        } else if (gt == rt) {
            cv_orig_tonemap_q = gt;
        }
        return;
    }
    if (!cv_ctl_vignette) {
        cv_ctl_vignette = 1;
        if (gt == rt) cv_orig_tonemap_q = gt;
        if (gt != CVAR_TONEMAP_Q_VIGNETTE_OFF || rt != CVAR_TONEMAP_Q_VIGNETTE_OFF) {
            cvar_store_both(v, CVAR_TONEMAP_Q_VIGNETTE_OFF);
            rt_log("cvars: r.Tonemapper.Quality set to %d (CRAFTED_VIGNETTE=off, was %d) at present %llu",
                   CVAR_TONEMAP_Q_VIGNETTE_OFF, gt, (unsigned long long)present);
        } else {
            rt_log("cvars: r.Tonemapper.Quality held at %d (CRAFTED_VIGNETTE=off) at present %llu",
                   CVAR_TONEMAP_Q_VIGNETTE_OFF, (unsigned long long)present);
        }
    } else if (gt != CVAR_TONEMAP_Q_VIGNETTE_OFF || rt != CVAR_TONEMAP_Q_VIGNETTE_OFF) {
        cvar_store_both(v, CVAR_TONEMAP_Q_VIGNETTE_OFF);
        rt_log("cvars: r.Tonemapper.Quality reset to %d (CRAFTED_VIGNETTE=off, game wrote %d) at present %llu",
               CVAR_TONEMAP_Q_VIGNETTE_OFF, gt, (unsigned long long)present);
    }
}

// CRAFTED_SHARPEN. 0: r.Tonemapper.Sharpen is left to the game (0.0 native) and its current value is tracked as
// the original. 1..100: the CVar is held at percent / 100 (0.01..1.0 engine units) on both slots; the tonemapper
// reads the RenderThread value v[1] and clamps it to 0..10.
static void cvars_apply_sharpen(uint64_t present) {
    volatile int32_t *v = cvar_data(&cv_sharpen);
    if (!v) return;
    int pct = cfg_sharpen();
    float gt = cvar_read_f32(v, 0), rt = cvar_read_f32(v, 1);
    if (pct <= 0) {
        if (cv_ctl_sharpen) {
            cvar_store_both_f32(v, cv_orig_sharpen);
            cv_ctl_sharpen = 0;
            cv_held_sharpen = 0.0f;
            rt_log("cvars: r.Tonemapper.Sharpen restored to %.2f (CRAFTED_SHARPEN=0) at present %llu",
                   cv_orig_sharpen, (unsigned long long)present);
        } else if (gt == rt) {
            cv_orig_sharpen = gt;
        }
        return;
    }
    float want = (float)pct / CVAR_SHARPEN_UNIT;
    if (!cv_ctl_sharpen) {
        cv_ctl_sharpen = 1;
        if (gt == rt) cv_orig_sharpen = gt;
        cv_held_sharpen = want;
        if (gt != want || rt != want) {
            cvar_store_both_f32(v, want);
            rt_log("cvars: r.Tonemapper.Sharpen set to %.2f (CRAFTED_SHARPEN=%d%%, was %.2f) at present %llu",
                   want, pct, gt, (unsigned long long)present);
        } else {
            rt_log("cvars: r.Tonemapper.Sharpen held at %.2f (CRAFTED_SHARPEN=%d%%) at present %llu", want, pct,
                   (unsigned long long)present);
        }
    } else if (gt != want || rt != want) {
        cvar_store_both_f32(v, want);
        if (cv_held_sharpen != want)
            rt_log("cvars: r.Tonemapper.Sharpen set to %.2f (CRAFTED_SHARPEN=%d%%, was %.2f) at present %llu",
                   want, pct, gt, (unsigned long long)present);
        else
            rt_log("cvars: r.Tonemapper.Sharpen reset to %.2f (CRAFTED_SHARPEN=%d%%, game wrote %.2f) at present %llu",
                   want, pct, gt, (unsigned long long)present);
        cv_held_sharpen = want;
    }
}

// Latches the game's native render settings once UE4 and the game's scalability pass have initialized them, then
// applies the CRAFTED_AA, CRAFTED_SHADOWS, CRAFTED_BLOOM, CRAFTED_DYNAMIC_RES, CRAFTED_VIGNETTE and
// CRAFTED_SHARPEN switches.
static void cvars_present(void) {
    if (!cvars_ok || cvars_state < 0) return;
    uint64_t present = rt_presents();
    volatile int32_t *v_paa = cvar_data(&cv_post_aa), *v_faa = cvar_data(&cv_feature_aa);
    volatile int32_t *v_sh = cvar_data(&cv_shadow), *v_bl = cvar_data(&cv_bloom);
    volatile int32_t *v_dr = cvar_data(&cv_dyn_res), *v_tq = cvar_data(&cv_tonemap_q);
    volatile int32_t *v_shp = cvar_data(&cv_sharpen);
    if (!v_paa || !v_faa || !v_sh || !v_bl || !v_dr || !v_tq || !v_shp) return;
    if (!cvars_state) {
        int32_t paa = cvar_read(v_paa, 0), faa = cvar_read(v_faa, 0), sh = cvar_read(v_sh, 0);
        int32_t bl = cvar_read(v_bl, 0), dr = cvar_read(v_dr, 0), tq = cvar_read(v_tq, 0);
        float shp = cvar_read_f32(v_shp, 0);
        // The values below move from their registration defaults when the game applies scalability
        // (observed together within a frame or two: 2 -> 1, 0 -> 1, 5 -> 3, 5 -> 3, 5 -> 2). Wait for that so the
        // captured originals are the game's values, not the registration defaults; fall back to the current
        // values after CVAR_SETTLE_NS.
        int changed = faa != CVAR_FEATURE_AA_DEFAULT && dr != 0 && sh != CVAR_SHADOW_DEFAULT &&
                      bl != CVAR_BLOOM_DEFAULT && tq != CVAR_TONEMAP_Q_DEFAULT;
        if (!changed && plat_now_ns() - cvars_install_ns < CVAR_SETTLE_NS) return;
        cv_orig_post_aa = paa > 0 ? paa : CVAR_POST_AA_DEFAULT;
        cv_orig_shadow = sh;
        cv_orig_bloom = bl;
        cv_orig_tonemap_q = tq;
        cv_orig_sharpen = shp;
        if (dr > 0) cv_last_dyn_res = dr;
        cvars_state = 1;
        float pct = 0.0f;
        volatile int32_t *v_sp = cvar_data(&cv_screen_pct);
        if (v_sp) {
            int32_t raw = cvar_read(v_sp, 0);
            memcpy(&pct, &raw, 4);
        }
        rt_log("cvars: game render settings at present %llu: r.PostProcessAAQuality=%d r.DefaultFeature.AntiAliasing=%d r.ShadowQuality=%d r.BloomQuality=%d r.DynamicResolution.Quality=%d r.Tonemapper.Quality=%d r.Tonemapper.Sharpen=%.2f r.ScreenPercentage=%.1f",
               (unsigned long long)present, paa, faa, sh, bl, dr, tq, shp, pct);
    }
    cvars_apply_aa(present);
    cvars_apply_onoff(&cv_shadow, "CRAFTED_SHADOWS", &cv_orig_shadow, &cv_ctl_shadow,
                      !cfg_onoff_mode(cfg_value("CRAFTED_SHADOWS")), present);
    cvars_apply_onoff(&cv_bloom, "CRAFTED_BLOOM", &cv_orig_bloom, &cv_ctl_bloom,
                      !cfg_onoff_mode(cfg_value("CRAFTED_BLOOM")), present);
    cvars_apply_dynres(present);
    cvars_apply_vignette(present);
    cvars_apply_sharpen(present);
}

// New-FRC ideal FPS from a step. The engine's new frame-rate control treats an ideal of exactly 30 or 60 as the
// native console modes and remaps the frame time against their thresholds instead of using the step it is given;
// fixed modes nudge those two exact values by one float ulp so the step written to ENGINE_NEW_FRC_AVG_TIME is used.
static float fr_ideal_of_step(double step) {
    float fps = (float)(1.0 / step);
    if (fps == 30.0f || fps == 60.0f) fps = nextafterf(fps, 1000.0f);
    return fps;
}

// In native 60 mode, unlock 30 Hz title/map/menu screens (where main+0x61c61c wrote ideal=30 and interval=2)
// up to native 60 Hz unless CRAFTED_FR_RESPECT_INTERVAL=1 opts back into the Switch 30 Hz cap.
static void fr_native_unlock_apply(uint64_t e) {
    if (fr_respect_interval_on()) {
        app_fixed_dt_follow(1);
        return;
    }
    volatile float *ideal = (volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_IDEAL);
    volatile float *avg = (volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_AVG_TIME);
    volatile float *sm_lo = (volatile float *)(uintptr_t)(e + ENGINE_SMOOTH_LOWER);
    volatile float *sm_hi = (volatile float *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER);
    const float nat_dt = 1.0f / ENGINE_NATIVE_HZ;
    if (*ideal < ENGINE_NATIVE_HZ) {
        *ideal = ENGINE_NATIVE_HZ;
        if (*avg > nat_dt) *avg = nat_dt;
    }
    if (*sm_lo < 30.0f) *sm_lo = 30.0f;
    if (*sm_hi < ENGINE_NATIVE_HZ) *sm_hi = ENGINE_NATIVE_HZ;
    int win_interval = __atomic_load_n(&fr_win_interval, __ATOMIC_RELAXED);
    app_fixed_dt_follow(win_interval >= 2 ? 0 : 1);
}

// In unlimited (variable) mode, keep the new-FRC and fixed/smooth clamps off after main+0x61c61c runs.
static void fr_variable_apply(uint64_t e) {
    volatile uint8_t *flags = (volatile uint8_t *)(uintptr_t)(e + ENGINE_FLAGS);
    volatile uint8_t *newfrc = (volatile uint8_t *)(uintptr_t)(e + ENGINE_NEW_FRC);
    volatile uint8_t *upper_type = (volatile uint8_t *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER_TYPE);
    uint8_t want_flags = (uint8_t)(*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT));
    if (*flags != want_flags) *flags = want_flags;
    uint8_t want_newfrc = (uint8_t)(*newfrc & ~ENGINE_NEW_FRC_BIT);
    if (*newfrc != want_newfrc) *newfrc = want_newfrc;
    if (*upper_type != 2) *upper_type = 2;
    app_fixed_dt_follow(0);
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
        orig_avg_time = *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_AVG_TIME);
        engine_state = 1;
    }
    double hz = frame_limit_hz();
    int want = isinf(hz) ? FR_VARIABLE : hz == 0.0 ? FR_NATIVE : FR_FIXED;
    int hz_changed = (want == FR_FIXED && fr_mode == FR_FIXED && hz != fr_target_hz);
    volatile uint8_t *newfrc = (volatile uint8_t *)(uintptr_t)(e + ENGINE_NEW_FRC);
    volatile uint8_t *upper_type = (volatile uint8_t *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER_TYPE);
    volatile float *fixed_rate = (volatile float *)(uintptr_t)(e + ENGINE_FIXED_RATE);
    if (want != fr_mode || hz_changed) {
        fr_mode = want;
        fr_last_tick_ns = 0;
        fr_debt = 0;
        fr_dt_ema = 0.0;
        fr_hyst_active = 0;
        fr_real_sum = fr_game_sum = fr_eng_sum = 0;
        fr_log_ns = 0;
        fr_log_ticks = fr_cap_frames = fr_resets = 0;
        int interval = __atomic_load_n(&fr_win_interval, __ATOMIC_RELAXED);
        uint64_t period_ns = __atomic_load_n(&fr_win_period_ns, __ATOMIC_RELAXED);
        char target_buf[32];
        if (want == FR_NATIVE) {
            fr_target_hz = 0.0;
            *flags = (uint8_t)((*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT)) | orig_smooth_bit);
            *newfrc = (uint8_t)((*newfrc & ~ENGINE_NEW_FRC_BIT) | orig_newfrc_bit);
            *upper_type = orig_upper_type;
            *fixed_rate = ENGINE_NATIVE_HZ;
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = orig_blend;
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_AVG_TIME) = orig_avg_time;
            app_fixed_dt_follow(1);
            fr_native_unlock_apply(e);
            int eff_iv = fr_effective_interval(interval, fr_respect_interval_on());
            if (!period_ns && eff_iv > 0) period_ns = (uint64_t)eff_iv * 1000000000ull / GAME_NATIVE_HZ;
            double nat_hz = eff_iv > 0 ? (double)GAME_NATIVE_HZ / (double)eff_iv : (double)GAME_NATIVE_HZ;
            snprintf(target_buf, sizeof target_buf, "%.3g Hz", nat_hz);
        } else if (want == FR_VARIABLE) {
            fr_target_hz = INFINITY;
            *flags = (uint8_t)(*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT));
            *newfrc = (uint8_t)(*newfrc & ~ENGINE_NEW_FRC_BIT);
            *upper_type = 2;
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = orig_blend;
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_AVG_TIME) = orig_avg_time;
            app_fixed_dt_follow(0);
            period_ns = 0;
            snprintf(target_buf, sizeof target_buf, "unlimited");
        } else {
            fr_target_hz = hz;
            fr_step = 1.0 / hz;
            // Nintendo's new frame rate control drives the engine's fixed step: ideal FPS at +0x76c and the
            // smoothing upper bound at +0x764. Fixed-frame-rate flag stays off.
            *flags = (uint8_t)(*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT));
            *newfrc = (uint8_t)((*newfrc & ~ENGINE_NEW_FRC_BIT) | ENGINE_NEW_FRC_BIT);
            *(volatile float *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER) = (float)(hz > 200.0 ? hz : 200.0);
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_IDEAL) = fr_ideal_of_step(fr_step);
            // The new-FRC tick delta is ENGINE_NEW_FRC_AVG_TIME (the smoothed frame time the engine otherwise updates
            // from the real frame interval with this blend rate). Hold the blend at 0 so that value stays the step
            // written below, instead of following the jittery real frame interval: 60 native works the same way (the
            // ideal-60 path pins the tick delta to 1/60), and with a steady delta the game logic sees the same
            // fixed tick at 144/240 as at 60.
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = 0.0f;
            *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_AVG_TIME) = (float)fr_step;
            app_fixed_dt_follow(0);
            period_ns = (uint64_t)(1e9 / hz);
            snprintf(target_buf, sizeof target_buf, "%.3g Hz", hz);
        }
        rt_log("pacing: mode=%s limit=%s target=%s period=%.3f ms (%llu ns) interval=%d native60=%d (present %llu)",
               fr_mode_name(want), cfg_value("CRAFTED_FPS_LIMIT"), target_buf,
               period_ns / 1e6, (unsigned long long)period_ns, interval, fps_60_native(),
               (unsigned long long)rt_presents());
    }
    if (e_out) *e_out = e;
    return e;
}

// Per-frame clock correction for fixed-step modes. Called once per game frame from nn::oe::TryPopNotificationMessage
// (the engine's per-frame notification poll, runtime/ov_system.c ov_try_pop).
void frame_rate_tick(void) {
    uint64_t e = frame_rate_engine(NULL);
    if (!e || fr_mode != FR_FIXED) {
        if (e && fr_mode == FR_NATIVE) fr_native_unlock_apply(e);
        else if (e && fr_mode == FR_VARIABLE) fr_variable_apply(e);
        if (fr_debug < 0) fr_debug = cfg_bool("CRAFTED_FR_DEBUG");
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
    if (fr_debug < 0) fr_debug = cfg_bool("CRAFTED_FR_DEBUG");
    uint64_t now = plat_now_ns();
    int win_interval = __atomic_load_n(&fr_win_interval, __ATOMIC_RELAXED);
    double base = fr_fixed_base_step_sec(fr_target_hz, win_interval, GAME_NATIVE_HZ, fr_respect_interval_on(),
                                         MAX_STEP_SEC);
    double dt = fr_last_tick_ns ? (double)(now - fr_last_tick_ns) * 1e-9 : 0.0;
    if (fr_last_tick_ns && dt > 0.0 && dt < base * 0.5) return;   // more than one poll in the same frame
    int unfocused_pause = !gfx_window_focused() && !cfg_bool("CRAFTED_ASSUME_FOCUS");
    if (!fr_last_tick_ns) {
        fr_step = base;
        fr_debt = 0.0;
        fr_dt_ema = 0.0;
        fr_hyst_active = 0;
    } else if (unfocused_pause || dt <= 0.0 || dt > PAUSE_RESET_SEC) {
        fr_step = base;
        fr_debt = 0.0;
        fr_dt_ema = 0.0;
        fr_hyst_active = 0;
        fr_resets++;
    } else {
        // Clock debt correction: normal frames advance one fixed base step. Jitter within 1.5 base steps is
        // absorbed by the debt; if real time runs ahead beyond that (the PC cannot keep up), the step grows by the
        // excess and settles at the real frame interval, capped at 1/30 s. Capped time is dropped, never paid back
        // later as fast-forward, so the game never runs slow before the cap and never faster than real time.
        double base_eff = base;
        if (fr_target_hz > 60.0 && fr_hysteresis_on()) {
            double clamped_dt = dt < base ? base : (dt > MAX_STEP_SEC ? MAX_STEP_SEC : dt);
            fr_dt_ema = fr_dt_ema > 0.0 ? (0.9 * fr_dt_ema + 0.1 * clamped_dt) : clamped_dt;
            if (!fr_hyst_active && fr_dt_ema > 1.35 * base) fr_hyst_active = 1;
            else if (fr_hyst_active && fr_dt_ema < 1.15 * base) fr_hyst_active = 0;
            if (fr_hyst_active) {
                base_eff = fr_dt_ema;
                if (base_eff < base) base_eff = base;
                if (base_eff > MAX_STEP_SEC) base_eff = MAX_STEP_SEC;
            }
        } else {
            fr_dt_ema = 0.0;
            fr_hyst_active = 0;
        }
        double threshold = 1.5 * base_eff;
        double lo_debt = fr_hyst_active ? -0.5 * base : -base;
        double avail = fr_debt + dt;
        double step = base_eff;
        if (avail > threshold) {
            step = base_eff + (avail - threshold);
            if (step > MAX_STEP_SEC) {
                step = MAX_STEP_SEC;
                fr_cap_frames++;
            }
        } else if (fr_hyst_active && (avail - step) < lo_debt) {
            step = avail - lo_debt;
            if (step < base) step = base;
        }
        fr_debt = avail - step;
        if (fr_debt < -base) fr_debt = -base;
        if (fr_debt > threshold - base_eff) fr_debt = threshold - base_eff;   // capped time is lost, never paid back as fast-forward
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
    float ours = fr_ideal_of_step(fr_step);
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
    *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = 0.0f;
    *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_AVG_TIME) = (float)fr_step;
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

// Each present: re-assert the fixed fields the game's 30/60 setter does not own, and run the DOF and render CVar
// switches.
void frame_rate_present(void) {
    dof_present();
    cvars_present();
    uint64_t e = frame_rate_engine(NULL);
    if (!e) return;
    if (fr_mode == FR_NATIVE) {
        fr_native_unlock_apply(e);
        return;
    }
    if (fr_mode == FR_VARIABLE) {
        fr_variable_apply(e);
        return;
    }
    if (fr_mode != FR_FIXED) return;
    volatile uint8_t *flags = (volatile uint8_t *)(uintptr_t)(e + ENGINE_FLAGS);
    volatile uint8_t *newfrc = (volatile uint8_t *)(uintptr_t)(e + ENGINE_NEW_FRC);
    uint8_t want_flags = (uint8_t)(*flags & ~(ENGINE_FIXED_BIT | ENGINE_SMOOTH_BIT));
    if (*flags != want_flags) *flags = want_flags;
    if (!(*newfrc & ENGINE_NEW_FRC_BIT)) *newfrc = (uint8_t)((*newfrc & ~ENGINE_NEW_FRC_BIT) | ENGINE_NEW_FRC_BIT);
    float upper = (float)(fr_target_hz > 200.0 ? fr_target_hz : 200.0);
    if (*(volatile float *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER) != upper)
        *(volatile float *)(uintptr_t)(e + ENGINE_SMOOTH_UPPER) = upper;
    float want_rate = fr_ideal_of_step(fr_step);
    if (*(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_IDEAL) != want_rate)
        *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_IDEAL) = want_rate;
    if (*(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) != 0.0f)
        *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_BLEND) = 0.0f;
    float want_step = (float)fr_step;
    if (*(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_AVG_TIME) != want_step)
        *(volatile float *)(uintptr_t)(e + ENGINE_NEW_FRC_AVG_TIME) = want_step;
    app_fixed_dt_follow(0);
}
#endif // CRAFTED_GAME_PROFILE_TEST
