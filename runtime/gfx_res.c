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
#include "ov.h"
#include "platform/platform.h"
#include "vk.h"

#define DYN_STEP 0.05f
#define DYN_WINDOW_NS 500000000ull
#define DYN_HOLD_NS 1000000000ull
#define DYN_HIGH 0.92
#define DYN_LOW 0.70
#define DYN_AIM 0.82

static PlatMutex res_lock = PLAT_MUTEX_INIT;
static float cur_out = 1, cur_max = 1, cur_scene = 1;
static int dyn_on;
static uint64_t win_start, win_frames, hold_until;
static double win_busy_ns;

static int console_height(void) { return ov_handheld() ? 720 : 1080; }

double gfx_game_aspect(void) { return 16.0 / 9.0; }
float gfx_game_shape(void) { return 16.0f / 9.0f; }

static float out_scale_of(const char *res) {
    int w = 0, h = 0;
    if (!res) wsys_client_size(&w, &h);
    else if (sscanf(res, "%dx%d", &w, &h) != 2) h = 0;
    if (h <= 0) gfx_cfg_window_size(&w, &h);
    float fh = (float)h;
#ifdef __linux__
    const float shape = 16.0f / 9.0f;
    if (w > 0 && strcmp(cfg_value("CRAFTED_ASPECT"), "stretch") && (float)w / shape < fh)
        fh = (float)w / shape;
#endif
    float s = fh / (float)console_height();
    return s < 0.5f ? 0.5f : s > 4 ? 4 : s;
}

static float scene_scale(void) {
    if (!cfg_from_env("CRAFTED_RENDER_SCALE")) {
        int pct = cfg_int("CRAFTED_SCENE_SCALE");
        return (pct < 50 ? 50 : pct > 120 ? 120 : pct) / 100.0f;
    }
    int p = atoi(cfg_value("CRAFTED_RENDER_SCALE"));
    if (p <= 0) p = 100;
    return (p < 25 ? 25 : p > 400 ? 400 : p) / 100.0f;
}

void gfx_res_apply(void) {
    plat_mutex_lock(&res_lock);
    float out = out_scale_of(NULL), max = scene_scale() * CRAFTED_SCENE_BASE;
    int dyn = cfg_bool("CRAFTED_DYNAMIC_RES");
    if (dyn != dyn_on || max != cur_max) {
        hold_until = 0;
        rt_log("gfx: dynamic resolution %s", dyn ? "on: the 3D render scale follows the GPU's load" : "off");
        perf_gpu_timing_force(dyn);
        win_start = win_frames = 0, win_busy_ns = 0;
        perf_gpu_busy_take();
    }
    if (!dyn || max != cur_max || !dyn_on) cur_scene = max;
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

void gfx_res_frame(void) {
    if (!__atomic_load_n(&dyn_on, __ATOMIC_RELAXED)) return;
    plat_mutex_lock(&res_lock);
    uint64_t now = plat_now_ns();
    if (!dyn_on) goto out;
    win_busy_ns += (double)perf_gpu_busy_take();
    if (!win_start) win_start = now, win_frames = 0, win_busy_ns = 0;
    win_frames++;
    if (now - win_start < DYN_WINDOW_NS || !win_frames) goto out;
    double share = win_busy_ns / (double)win_frames / budget_ns();
    win_start = now, win_frames = 0, win_busy_ns = 0;
    if (now < hold_until || !(share > 0)) goto out;
    float lo = cur_max * 0.5f, s = cur_scene;
    if (lo < 0.25f) lo = 0.25f;
    if (share > DYN_HIGH && s > lo) s = (float)(s * sqrt(DYN_AIM / share));
    else if (share < DYN_LOW && s < cur_max) s = (float)fmin(s * sqrt(DYN_AIM / share), s + 2 * DYN_STEP);
    else goto out;
    s = roundf(s / DYN_STEP) * DYN_STEP;
    s = s < lo ? lo : s > cur_max ? cur_max : s;
    if (fabsf(s - cur_scene) < DYN_STEP / 2) goto out;
    rt_log("gfx: dynamic resolution: GPU busy %.0f%% of the frame, 3D render scale %.0f%% -> %.0f%%", share * 100,
           cur_scene * 100, s * 100);
    cur_scene = s;
    hold_until = now + DYN_HOLD_NS;
    vk_texture_set_render_scale(cur_out, cur_scene);
out:
    plat_mutex_unlock(&res_lock);
}

float gfx_res_scene_scale(void) {
    plat_mutex_lock(&res_lock);
    float s = cur_scene;
    plat_mutex_unlock(&res_lock);
    return s;
}
