// Pure frame-pacing math shared by nvn_api_obj.c, frame_rate.c, diag_bundle.c, and tests/frame_pace_test.py.
// Keeps Title Screen / World Map / menu 30 Hz requests (nvn.SyncInterval 2) unlocked to the player's configured
// framerate by default, while preserving explicit CRAFTED_FPS_LIMIT caps (including 30 FPS) and opt-in legacy
// Switch interval locking via CRAFTED_FR_RESPECT_INTERVAL=1.
#pragma once
#include <math.h>
#include <stdint.h>

static inline int fr_ci_eq_ascii(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        unsigned char ca = (unsigned char)*a, cb = (unsigned char)*b;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + ('a' - 'A'));
        if (ca != cb) return 0;
    }
    return *a == 0 && *b == 0;
}

// Default 0: unlock guest interval >= 2 screens to the user's configured framerate.
// Opt-in 1/on/true/yes: restore legacy Switch 30 Hz lock when the game sets present interval >= 2.
static inline int fr_parse_respect_interval(const char *v) {
    if (!v || !*v) return 0;
    if (fr_ci_eq_ascii(v, "0") || fr_ci_eq_ascii(v, "off") || fr_ci_eq_ascii(v, "false") || fr_ci_eq_ascii(v, "no"))
        return 0;
    return 1;
}

static inline int fr_effective_interval(int guest_interval, int respect_interval) {
    int iv = guest_interval > 0 ? guest_interval : 1;
    if (!respect_interval && iv >= 2) return 1;
    return iv;
}

static inline uint64_t fr_present_period_ns(double hz, int guest_interval, uint64_t vsync_hz, int respect_interval,
                                            double *target_hz_out) {
    int iv = guest_interval > 0 ? guest_interval : 1;
    if (isinf(hz)) {
        if (target_hz_out) *target_hz_out = INFINITY;
        return 0;
    }
    if (hz > 0.0) {
        double eff_hz = hz;
        if (iv >= 2 && respect_interval) {
            double int_hz = (double)vsync_hz / (double)iv;
            if (eff_hz > int_hz) eff_hz = int_hz;
        }
        if (target_hz_out) *target_hz_out = eff_hz;
        return (uint64_t)(1e9 / eff_hz);
    }
    int eff_iv = fr_effective_interval(iv, respect_interval);
    if (target_hz_out) *target_hz_out = (double)vsync_hz / (double)eff_iv;
    return (uint64_t)eff_iv * 1000000000ull / vsync_hz;
}

static inline double fr_fixed_base_step_sec(double target_hz, int guest_interval, int native_hz, int respect_interval,
                                            double max_step_sec) {
    double base = 1.0 / target_hz;
    if (guest_interval >= 2 && respect_interval) {
        double int_base = (double)guest_interval / (double)native_hz;
        if (int_base > max_step_sec) int_base = max_step_sec;
        if (int_base > base) base = int_base;
    }
    return base;
}
