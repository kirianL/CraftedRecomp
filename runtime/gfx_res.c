// Rendering resolution and dynamic resolution scaling for Yoshi's Crafted World.
//
// Yoshi's Crafted World renders its 3D viewport at 1268x716 inside a 1584x892 buffer (docked 1080p) and upscales
// it to the 1920x1080 window image. Multiplying scene scale by CRAFTED_SCENE_BASE (1080 / 716 = 1.50838) makes
// 100% scene scale match the window's height (1913x1080 at 1080p, 2550x1440 at 1440p, 3825x2160 at 4K).
// Output aspect ratio is 16:9.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "game_profile.h"
#include "gfx.h"
#include "gfx_wsys.h"
#include "host.h"
#include "platform/platform.h"
#include "vk.h"

#define DYN_STEP 0.05f
#define DYN_WINDOW_NS 500000000ull
#define DYN_HOLD_NS 1000000000ull
#define DYN_HIGH 0.92
#define DYN_LOW 0.70
#define DYN_AIM 0.82

// Preventive VRAM protection (runs every present, with or without dynamic resolution): when VRAM use stays above 91%
// of the budget after the regular texture eviction (vk_texture.c sweep_pressure), the 3D render scale steps down and
// only returns toward the configured maximum after use stays below 78% for a while. Samples are taken every 8 presents.
// On GPUs with a budget of at most 4608 MiB (CRAFTED_VRAM_SCALE_CAP auto) the thresholds are 85% and 72% instead.
#define VRAM_SAMPLE_EVERY 8
#define VRAM_HIGH 0.91
#define VRAM_LOW 0.78
#define VRAM_DOWN_SAMPLES 12   // 96 frames above the high threshold before a step down
#define VRAM_UP_SAMPLES 24     // 192 frames below the low threshold before a step back up
#define VRAM_DOWN_COOLDOWN 24  // 192 frames between step-downs
#define VRAM_UP_COOLDOWN 16    // 128 frames between step-ups
#define VRAM_DOWN_FACTOR 0.88f

static PlatMutex res_lock = PLAT_MUTEX_INIT;
static float cur_out = 1, cur_max = 1, cur_scene = 1;
static volatile float cur_scene_pub = 1;   // lock-free copy for diagnostics (vk_device.c device-lost report)
static int dyn_on;
static uint64_t win_start, win_frames, hold_until;
static double win_busy_ns;
// VRAM protection state (res_lock): vram_ceiling is the highest scale the VRAM controller allows (cur_max until a
// step down); the high and low runs count samples in a row above 91% and below 78%.
static float vram_ceiling = 1;
static uint32_t vram_seq, vram_high_run, vram_low_run, vram_down_hold, vram_up_hold;

static void scene_set(float s) {
    cur_scene = s;
    __atomic_store_n(&cur_scene_pub, s, __ATOMIC_RELAXED);
}

// Yoshi's Crafted World executes r.SetRes 1920x1080f on level load in both Docked and Handheld modes (only
// r.ScreenPercentage changes: 66% -> 716p docked vs 44.4% -> 480p handheld), so the NVN display backbuffer is
// always 1080 tall. Returning 720 in handheld would overscale the 1920x1080 display image to 2880x1620 on 1080p
// windows and push 3D buffers past 4K.
static int console_height(void) { return 1080; }

static volatile float game_shape = 16.0f / 9.0f;   // width / height of the resolution the game last asked for

// CRAFTED_GAME_ASPECT as width / height. Auto follows the window (between 16:10 and 32:9); the named choices pin
// the shape. Unknown values are 16:9.
double gfx_game_aspect(void) {
    const char *v = cfg_start_value("CRAFTED_GAME_ASPECT");
    if (!strcmp(v, "16:9")) return 16.0 / 9.0;
    if (!strcmp(v, "16:10")) return 16.0 / 10.0;
    if (!strcmp(v, "21:9")) return 64.0 / 27.0;
    if (!strcmp(v, "32:9")) return 32.0 / 9.0;
    if (!strcmp(v, "auto")) {
        int w = 0, h = 0;
        wsys_client_size(&w, &h);
        if (w <= 0 || h <= 0) gfx_cfg_window_size(&w, &h);
        double r = h > 0 ? (double)w / (double)h : 16.0 / 9.0;
        return r < 16.0 / 10.0 ? 16.0 / 10.0 : r > 32.0 / 9.0 ? 32.0 / 9.0 : r;
    }
    return 16.0 / 9.0;
}

// Width the game gets from its resolution update for the parsed w x h (recomp/patches.py, main+0x24b4bf4; the
// game's thread). A 16:9 resolution takes the shape CRAFTED_GAME_ASPECT selects at the same height, rounded to a
// multiple of 8 (1728x1080 at 16:10, 2560x1080 at 21:9); at 16:9 or auto on a 16:9 window it is unchanged.
uint32_t rt_game_width(uint32_t w, uint32_t h) {
    if (!h || (uint64_t)w * 9 != (uint64_t)h * 16) return w;
    double a = gfx_game_aspect();
    uint32_t nw = (uint32_t)((double)h * a / 8.0 + 0.5) * 8;
    if (nw < 8) nw = 8;
    game_shape = (float)nw / (float)h;
    static uint32_t logged;
    if (__atomic_exchange_n(&logged, nw * 4096 + h, __ATOMIC_RELAXED) != nw * 4096 + h)
        rt_log("gfx: game resolution %ux%u becomes %ux%u (CRAFTED_GAME_ASPECT=%s)", w, h, nw, h,
               cfg_start_value("CRAFTED_GAME_ASPECT"));
    return nw;
}

float gfx_game_shape(void) { return game_shape; }

// Projection x multiplier for the camera (recomp/patches.py, FMinimalViewInfo::CalculateProjectionMatrixGivenView):
// keeps the vertical field of view the 16:9 console views have and widens the horizontal field to the view's aspect
// (Hor+). CRAFTED_CAMERA_WIDTH scales the horizontal field on top: 100 leaves it alone, more than 100 shows more.
float rt_camera_proj_x(float aspect) {
    int pct = cfg_int("CRAFTED_CAMERA_WIDTH");
    if (pct < 50 || pct > 150) pct = 100;
    return aspect > 0.0f ? (16.0f / 9.0f) / aspect * (100.0f / (float)pct) : 1.0f;
}

static float out_scale_of(const char *res) {
    int w = 0, h = 0;
    if (!res) wsys_client_size(&w, &h);
    else if (sscanf(res, "%dx%d", &w, &h) != 2) h = 0;
    if (h <= 0) gfx_cfg_window_size(&w, &h);
    float fh = (float)h;
#ifdef __linux__
    const float shape = game_shape;   // the game's own shape, see rt_game_width
    if (w > 0 && shape > 0 && strcmp(cfg_value("CRAFTED_ASPECT"), "stretch") && (float)w / shape < fh)
        fh = (float)w / shape;
#endif
    float s = fh / (float)console_height();
    return s < 0.5f ? 0.5f : s > 4 ? 4 : s;
}

static float scene_scale(void) {
    if (!cfg_from_env("CRAFTED_RENDER_SCALE"))
        return (float)cfg_scene_scale() / 100.0f;
    int p = atoi(cfg_value("CRAFTED_RENDER_SCALE"));
    if (p <= 0) p = 100;
    return (p < 25 ? 25 : p > 400 ? 400 : p) / 100.0f;
}

// CRAFTED_VRAM_SCALE_CAP (default auto): on GPUs whose VRAM budget is at most 4608 MiB, the preventive VRAM pressure
// thresholds are 85% / 72% and borderless windows whose client area is taller than the configured window cap the 3D
// render scale at the configured height. "off", "0", "false" or "no" disable it; empty or any other value is auto.
#define VRAM_LOW_BUDGET_MAX (4608ull << 20)
static int vram_scale_cap_mode(void) {
    const char *v = cfg_get("CRAFTED_VRAM_SCALE_CAP");
    if (!v || !*v) return 1;
    return !(cfg_ci_eq(v, "off") || cfg_ci_eq(v, "0") || cfg_ci_eq(v, "false") || cfg_ci_eq(v, "no"));
}

// 1 when the device-local VRAM budget reported by vk_mem_vram is at most 4608 MiB; stores it in budget_out when given.
static int vram_low_budget_4g(uint64_t *budget_out) {
    uint64_t used = 0, budget = 0;
    int exact = 0;
    if (!vk_mem_vram(&used, &budget, &exact) || !budget || budget > VRAM_LOW_BUDGET_MAX) return 0;
    if (budget_out) *budget_out = budget;
    return 1;
}

void gfx_res_apply(void) {
    plat_mutex_lock(&res_lock);
    float out = out_scale_of(NULL), max = scene_scale() * CRAFTED_SCENE_BASE;
    uint64_t vram_budget = 0;
    if (vram_scale_cap_mode() && vram_low_budget_4g(&vram_budget) && gfx_cfg_window_mode() == WINDOW_MODE_BORDERLESS &&
        !cfg_from_env("CRAFTED_RENDER_SCALE") && cfg_scene_scale() == 100) {
        int cw = 0, ch = 0, cfg_w = 0, cfg_h = 0;
        wsys_client_size(&cw, &ch);
        gfx_cfg_window_size(&cfg_w, &cfg_h);
        if (ch > cfg_h && cfg_h > 0 && out > 0.0f) {
            float cap_total = ((float)cfg_h / (float)console_height()) * CRAFTED_SCENE_BASE;
            float capped_max = cap_total / out;
            if (capped_max < max && capped_max > 0.0f) {
                max = capped_max;
                static int logged_ch, logged_cfg_h;
                if (logged_ch != ch || logged_cfg_h != cfg_h) {
                    logged_ch = ch, logged_cfg_h = cfg_h;
                    rt_log("gfx: vram scale cap: borderless %dx%d on <=4 GiB GPU (budget %.0f MiB); capping 3D render "
                           "scale to cfg %dx%d (max %.3f, CRAFTED_VRAM_SCALE_CAP=off disables)",
                           cw, ch, vram_budget / 1048576.0, cfg_w, cfg_h, max);
                }
            }
        }
    }
    int dyn = cfg_bool("CRAFTED_DYNAMIC_RES");
    if (dyn != dyn_on || max != cur_max) {
        hold_until = 0;
        rt_log("gfx: dynamic resolution %s", dyn ? "on: the 3D render scale follows the GPU's load" : "off");
        perf_gpu_timing_force(dyn);
        win_start = win_frames = 0, win_busy_ns = 0;
        perf_gpu_busy_take();
        vram_seq = vram_high_run = vram_low_run = vram_down_hold = vram_up_hold = 0;
    }
    if (!dyn || max != cur_max || !dyn_on) {
        scene_set(max);
        vram_ceiling = max;
    } else if (vram_ceiling > max || !(vram_ceiling > 0)) {
        vram_ceiling = max;
    }
    dyn_on = dyn, cur_out = out, cur_max = max;
    vk_texture_set_render_scale(cur_out, cur_scene);
    vk_texture_set_dof_scale(cfg_dof() == CFG_DOF_FULL);
    plat_mutex_unlock(&res_lock);
}

static double budget_ns(void) {
    double hz = frame_limit_hz();
    if (isinf(hz)) hz = gfx_window_refresh_hz() >= 20 ? gfx_window_refresh_hz() : 60;
    if (hz <= 0) hz = game_native_hz();
    return 1e9 / hz;
}

// VRAM protection step (res_lock held). Queries the budget every VRAM_SAMPLE_EVERY presents, steps the 3D render scale
// down after VRAM_DOWN_SAMPLES consecutive samples above VRAM_HIGH, and back up toward cur_max after VRAM_UP_SAMPLES
// consecutive samples below VRAM_LOW, with cooldowns in between.
static void vram_tick(void) {
    vram_seq++;
    if (vram_seq & (VRAM_SAMPLE_EVERY - 1)) return;
    if (vram_down_hold) vram_down_hold--;
    if (vram_up_hold) vram_up_hold--;
    uint64_t used = 0, budget = 0;
    int exact = 0;
    if (!vk_mem_vram(&used, &budget, &exact) || !budget) {
        vram_high_run = vram_low_run = 0;
        return;
    }
    double vram_high = VRAM_HIGH, vram_low = VRAM_LOW;
    if (vram_scale_cap_mode() && vram_low_budget_4g(NULL)) vram_high = 0.85, vram_low = 0.72;
    double ratio = (double)used / (double)budget;
    if (ratio >= vram_high) {
        vram_high_run++, vram_low_run = 0;
    } else if (ratio < vram_low) {
        vram_low_run++, vram_high_run = 0;
    } else {
        vram_high_run = vram_low_run = 0;   // between the thresholds: neither run counts
    }
    float lo = cur_max * 0.5f;
    if (lo < 0.25f) lo = 0.25f;
    if (vram_high_run >= VRAM_DOWN_SAMPLES && !vram_down_hold && cur_scene > lo) {
        float old = cur_scene, s = old * VRAM_DOWN_FACTOR;
        s = roundf(s / DYN_STEP) * DYN_STEP;
        if (s >= old) s = old - DYN_STEP;
        if (s < lo) s = lo;
        if (s < old) {
            uint64_t rel = vk_texture_released_bytes();
            rt_log("vram: pressure %.0f%% (%.0f of %.0f MiB) sustained above %.0f%%; 3D render scale %.0f%% -> %.0f%% "
                   "(preventive; released textures hold %.0f MiB)", ratio * 100, used / 1048576.0, budget / 1048576.0,
                   vram_high * 100, old / cur_max * 100, s / cur_max * 100, rel / 1048576.0);
            scene_set(s);
            vram_ceiling = s;
            vram_high_run = vram_low_run = 0;
            vram_down_hold = VRAM_DOWN_COOLDOWN;
            vram_up_hold = VRAM_UP_COOLDOWN;
            hold_until = plat_now_ns() + DYN_HOLD_NS;
            vk_texture_set_render_scale(cur_out, cur_scene);
        }
        return;
    }
    if (vram_low_run >= VRAM_UP_SAMPLES && !vram_up_hold && vram_ceiling < cur_max) {
        float old = cur_scene, old_c = vram_ceiling;
        float c = old_c + DYN_STEP, s = old + DYN_STEP;
        if (c > cur_max) c = cur_max;
        if (s > c) s = c;
        if (s > old || c > old_c) {
            rt_log("vram: pressure %.0f%% (%.0f of %.0f MiB) below %.0f%%; 3D render scale %.0f%% -> %.0f%% (restored)",
                   ratio * 100, used / 1048576.0, budget / 1048576.0, vram_low * 100, old / cur_max * 100,
                   s / cur_max * 100);
            scene_set(s);
            vram_ceiling = c;
            vram_high_run = vram_low_run = 0;
            vram_up_hold = VRAM_UP_COOLDOWN;
            vram_down_hold = 0;
            hold_until = plat_now_ns() + DYN_HOLD_NS;
            vk_texture_set_render_scale(cur_out, cur_scene);
        }
    }
}

void gfx_res_frame(void) {
    plat_mutex_lock(&res_lock);
    vram_tick();   // preventive VRAM scale-down runs on every present, dynamic resolution or not
    if (!__atomic_load_n(&dyn_on, __ATOMIC_RELAXED)) goto out;
    uint64_t now = plat_now_ns();
    if (!dyn_on) goto out;
    win_busy_ns += (double)perf_gpu_busy_take();
    if (!win_start) win_start = now, win_frames = 0, win_busy_ns = 0;
    win_frames++;
    if (now - win_start < DYN_WINDOW_NS || !win_frames) goto out;
    double share = win_busy_ns / (double)win_frames / budget_ns();
    win_start = now, win_frames = 0, win_busy_ns = 0;
    if (now < hold_until || !(share > 0)) goto out;
    float lo = cur_max * 0.5f, hi = vram_ceiling < cur_max ? vram_ceiling : cur_max, s = cur_scene;
    if (lo < 0.25f) lo = 0.25f;
    if (hi < lo) hi = lo;
    if (share > DYN_HIGH && s > lo) s = (float)(s * sqrt(DYN_AIM / share));
    else if (share < DYN_LOW && s < hi) s = (float)fmin(s * sqrt(DYN_AIM / share), s + 2 * DYN_STEP);
    else goto out;
    s = roundf(s / DYN_STEP) * DYN_STEP;
    s = s < lo ? lo : s > hi ? hi : s;
    if (fabsf(s - cur_scene) < DYN_STEP / 2) goto out;
    rt_log("gfx: dynamic resolution: GPU busy %.0f%% of the frame, 3D render scale %.0f%% -> %.0f%%", share * 100,
           cur_scene * 100, s * 100);
    scene_set(s);
    hold_until = now + DYN_HOLD_NS;
    vk_texture_set_render_scale(cur_out, cur_scene);
out:
    plat_mutex_unlock(&res_lock);
}

float gfx_res_scene_scale(void) { return __atomic_load_n(&cur_scene_pub, __ATOMIC_RELAXED); }
