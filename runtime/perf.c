// Adapted from TotK Recomp runtime/perf.c @ afae80c (MIT, Copyright (c) 2026 Valiantsin Dzerakh), without the flight
// recorder, the performance overlay, the A/B blocks, the CPU placement switch and the sampling profiler.
// Frame timing (CRAFTED_TRACE=perf) and the frame-time summary: the graphics back end marks the render thread's waits
// (perf_begin / perf_end) and counts events (perf_count); perf_present logs them every 60 presents.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "cfg.h"
#include "gfx.h"
#include "host.h"
#include "platform/platform.h"

static volatile uint32_t prof_render_tid, prof_replay_tid;
static int perf_on;   // CRAFTED_TRACE=perf: event counts are taken. Wait times are always taken (frame-time summary).

static volatile int32_t gpu_forced;    // gfx_res.c: dynamic resolution reads the GPU's busy time
static volatile int64_t gpu_busy_acc;  // GPU busy ns since the last perf_gpu_busy_take

int perf_gpu_timing(void) { return (rt_trace & RT_TRACE_PERF) != 0 || __atomic_load_n(&gpu_forced, __ATOMIC_RELAXED); }
void perf_gpu_timing_force(int on) { __atomic_store_n(&gpu_forced, on != 0, __ATOMIC_RELAXED); }

void perf_gpu_busy(uint64_t ns) { plat_add64(&gpu_busy_acc, (int64_t)ns); }
uint64_t perf_gpu_busy_take(void) { return (uint64_t)plat_xchg64(&gpu_busy_acc, 0); }

void prof_start(void) {
    atexit(perf_summary_flush);   // boot.c's _exit path goes through prof_write instead
    perf_on = (rt_trace & RT_TRACE_PERF) != 0;
}

void prof_write(void) {
    perf_summary_flush();
    audio_dump_finish();
}

// ---- CRAFTED_TRACE=perf: frame interval and the time the render thread spends waiting, logged every 60 presents.
static uint64_t wait_ns[PERF_N], frame_ns[PERF_N], worst_ns[PERF_N];   // window totals, this frame, the slowest frame

uint64_t perf_begin(void) { return kern_now_ns(); }

void perf_replay_thread(void) { prof_replay_tid = plat_thread_id(); }

void perf_core_thread(int role) {
    static const char *const names[] = {"game main", "game render", "vk replay", "vk recorder", "vk present"};
    static int32_t said;
    int r = plat_thread_perf_core();
    if (r < 0 || role < 0 || role >= PCORE_N) return;
    if (__atomic_fetch_or(&said, 1 << role, __ATOMIC_RELAXED) & (1 << role)) return;
    rt_log("power: the %s thread %s the P-cores", names[role], r ? "prefers" : "could not select");
}

void perf_end(int kind, uint64_t t0) {
    if (!t0) return;
    uint32_t tid = plat_thread_id();
    if (tid != prof_render_tid && tid != prof_replay_tid) return;
    uint64_t d = kern_now_ns() - t0;
    if (tid == prof_render_tid && !prof_replay_tid) {   // one thread adds: no atomics on the synchronous path
        wait_ns[kind] += d;
        frame_ns[kind] += d;
        return;
    }
    __atomic_fetch_add(&wait_ns[kind], d, __ATOMIC_RELAXED);
    __atomic_fetch_add(&frame_ns[kind], d, __ATOMIC_RELAXED);
}

static volatile int64_t other_wait_ns;     // perf_gpu_wait on threads other than the render thread, over the window
static volatile int64_t render_wait_ns;    // the same on the render thread
void (*perf_gpu_stats)(PerfGpu *out);

void perf_gpu_wait(uint64_t t0) {
    if (!t0 || !perf_on) return;
    int64_t d = (int64_t)(kern_now_ns() - t0);
    plat_add64(plat_thread_id() == prof_render_tid ? &render_wait_ns : &other_wait_ns, d);
}

static volatile int64_t replay_ns;         // perf_replay: summed over the window, any thread
static volatile int64_t frame_replay_ns;   // the same since the previous present (frame-time summary)

void perf_replay(uint64_t t0) {
    if (!t0) return;
    int64_t d = (int64_t)(kern_now_ns() - t0);
    plat_add64(&frame_replay_ns, d);
    if (perf_on) plat_add64(&replay_ns, d);
}

static volatile int64_t counts[PERF_CNT_N];   // running totals: the perf log takes differences

void perf_count(int kind) {
    if (perf_on) plat_inc64(&counts[kind]);
}

// ---- Frame-time summary, always on: every 60 s and at exit one line of frame count, mean fps, 1% low and the frames
// over 25/50/100 ms, then the worst frames of the period with the render thread's waits in them.
#define FT_BINS 1024              // 0.25 ms bins up to 256 ms; slower frames land in the last bin
#define FT_WORST 5
#define FT_PERIOD_NS 60000000000ull
typedef struct { uint64_t frame, ns, wait[PERF_N], replay; } FtWorst;
typedef struct { double active_s, wall_s, mean_active, mean_wall; } FtRates;
typedef struct {
    double frame_ms, xlate_ms, pipe_ms, tex_other_ms, astc_ms, replay_ms;
    double fence_ms, drain_ms, pace_ms, unaccounted_ms, overlap_ms;
} FtWorstSplit;
static struct {
    uint64_t t0, frames, sum, over25, over50, over100, max_ns;
    double sumsq;
    uint32_t hist[FT_BINS];
    FtWorst worst[FT_WORST];   // slowest first
    int nworst;
} ft;
static uint64_t summary_t0;   // start of the current period (0: not started)

static void ft_rates_calc(uint64_t frames, uint64_t sum_ns, uint64_t t0, uint64_t now, FtRates *out) {
    out->active_s = (double)sum_ns / 1e9;
    out->wall_s = now >= t0 ? (double)(now - t0) / 1e9 : 0.0;
    out->mean_active = out->active_s > 0.0 ? (double)frames / out->active_s : 0.0;
    out->mean_wall = out->wall_s > 0.0 ? (double)frames / out->wall_s : 0.0;
}

static void ft_worst_split(const FtWorst *w, FtWorstSplit *out) {
    uint64_t astc_ns = w->wait[PERF_ASTC];
    uint64_t tex_other_ns = w->wait[PERF_TEX] > astc_ns ? w->wait[PERF_TEX] - astc_ns : 0;
    // PERF_ASTC is nested inside PERF_TEX in upload() (standalone only in WriteTexels); taking the max avoids
    // double-counting ASTC inside upload() while still accounting for standalone WriteTexels ASTC time.
    uint64_t tex_total_ns = w->wait[PERF_TEX] > astc_ns ? w->wait[PERF_TEX] : astc_ns;
    // replay (vk_exec_record) includes waits that happened inside it, so accounted_ns can exceed w->ns.
    double accounted_ns = (double)w->wait[PERF_XLATE] + (double)w->wait[PERF_PIPE] + (double)tex_total_ns +
                          (double)w->wait[PERF_FENCE] + (double)w->wait[PERF_DRAIN] + (double)w->wait[PERF_PACE] +
                          (double)w->replay;
    double frame_ns_d = (double)w->ns;
    double diff_ns = frame_ns_d - accounted_ns;

    out->frame_ms = frame_ns_d / 1e6;
    out->xlate_ms = (double)w->wait[PERF_XLATE] / 1e6;
    out->pipe_ms = (double)w->wait[PERF_PIPE] / 1e6;
    out->tex_other_ms = (double)tex_other_ns / 1e6;
    out->astc_ms = (double)astc_ns / 1e6;
    out->replay_ms = (double)w->replay / 1e6;
    out->fence_ms = (double)w->wait[PERF_FENCE] / 1e6;
    out->drain_ms = (double)w->wait[PERF_DRAIN] / 1e6;
    out->pace_ms = (double)w->wait[PERF_PACE] / 1e6;
    out->unaccounted_ms = diff_ns > 0.0 ? diff_ns / 1e6 : 0.0;
    out->overlap_ms = diff_ns < 0.0 ? -diff_ns / 1e6 : 0.0;
}

static void ft_report(uint64_t now, const char *tag) {
    if (ft.frames && ft.sum) {
        uint64_t cut = (ft.frames + 99) / 100, acc = 0, low = 0;   // the slowest 1% of frames
        for (int b = FT_BINS - 1; b >= 0; b--) {
            acc += ft.hist[b];
            if (acc >= cut) { low = (uint64_t)(b + 1) * 250000ull; break; }   // upper edge of the bin
        }
        FtRates r;
        ft_rates_calc(ft.frames, ft.sum, ft.t0, now, &r);
        double mean_ns = (double)ft.sum / (double)ft.frames;
        double var = ft.sumsq / (double)ft.frames - mean_ns * mean_ns;
        double stddev_ms = var > 0.0 ? sqrt(var) / 1e6 : 0.0;
        rt_log("frametime: %s: %llu frames; active %.1f s (mean %.1f fps), wall %.1f s (mean %.1f fps), 1%% low %.1f fps, p99 %.2f ms, stddev %.2f ms, max %.2f ms, over 25 ms %llu, 50 ms %llu, 100 ms %llu",
               tag, (unsigned long long)ft.frames, r.active_s, r.mean_active, r.wall_s, r.mean_wall,
               low ? 1e9 / low : 0.0, low / 1e6, stddev_ms, ft.max_ns / 1e6, (unsigned long long)ft.over25,
               (unsigned long long)ft.over50, (unsigned long long)ft.over100);
        for (int i = 0; i < ft.nworst; i++) {
            const FtWorst *w = &ft.worst[i];
            FtWorstSplit s;
            ft_worst_split(w, &s);
            if (s.overlap_ms > 0.0)
                rt_log("frametime:   worst frame %llu: %.1f ms; shader translation %.1f, pipeline build %.1f, texture other %.1f, astc %.1f, replay %.1f, fence wait %.1f, drain %.1f, pacing %.1f, unaccounted %.1f (overlap %.1f; replay includes waits)",
                       (unsigned long long)w->frame, s.frame_ms, s.xlate_ms, s.pipe_ms, s.tex_other_ms, s.astc_ms,
                       s.replay_ms, s.fence_ms, s.drain_ms, s.pace_ms, s.unaccounted_ms, s.overlap_ms);
            else
                rt_log("frametime:   worst frame %llu: %.1f ms; shader translation %.1f, pipeline build %.1f, texture other %.1f, astc %.1f, replay %.1f, fence wait %.1f, drain %.1f, pacing %.1f, unaccounted %.1f",
                       (unsigned long long)w->frame, s.frame_ms, s.xlate_ms, s.pipe_ms, s.tex_other_ms, s.astc_ms,
                       s.replay_ms, s.fence_ms, s.drain_ms, s.pace_ms, s.unaccounted_ms);
        }
    }
    memset(&ft, 0, sizeof ft);
    ft.t0 = now;
}

__attribute__((weak)) void gfx_exit_log(void) {}

static int ft_from = -1, ft_to;

void perf_summary_flush(void) {   // at exit (prof_write)
    if (summary_t0) {
        ft_report(kern_now_ns(), ft_from > 0 || ft_to ? "range" : "exit");
        gfx_exit_log();
    }
    summary_t0 = 0;
}

static void ft_range_init(void) {
    if (ft_from >= 0) return;
    ft_from = 0;
    const char *e = cfg_get("CRAFTED_FT_RANGE");
    if (e && *e) sscanf(e, "%d-%d", &ft_from, &ft_to);
}

// Returns the replay time since the previous present.
static uint64_t ft_frame(uint64_t frame, uint64_t now, uint64_t d) {
    int64_t rep = plat_xchg64(&frame_replay_ns, 0);
    ft_range_init();
    if (ft_from > 0 && ((long long)frame < ft_from || (ft_to && (long long)frame > ft_to))) {
        if (!summary_t0) summary_t0 = now;
        return (uint64_t)rep;
    }
    if (!summary_t0) {   // the first present starts the period; there is no interval yet
        summary_t0 = now;
        ft.t0 = now;
        return (uint64_t)rep;
    }
    if (!ft.frames) ft.t0 = now;   // first frame inside a CRAFTED_FT_RANGE window
    ft.frames++;
    ft.sum += d;
    ft.sumsq += (double)d * (double)d;
    if (d > ft.max_ns) ft.max_ns = d;
    uint64_t b = d / 250000ull;
    ft.hist[b < FT_BINS ? b : FT_BINS - 1]++;
    if (d > 25000000ull) ft.over25++;
    if (d > 50000000ull) ft.over50++;
    if (d > 100000000ull) ft.over100++;
    if (d > 25000000ull && (ft.nworst < FT_WORST || d > ft.worst[FT_WORST - 1].ns)) {
        int i = ft.nworst < FT_WORST ? ft.nworst++ : FT_WORST - 1;
        while (i > 0 && ft.worst[i - 1].ns < d) ft.worst[i] = ft.worst[i - 1], i--;
        ft.worst[i].frame = frame;
        ft.worst[i].ns = d;
        memcpy(ft.worst[i].wait, frame_ns, sizeof frame_ns);
        ft.worst[i].replay = (uint64_t)rep;
    }
    if (!ft_from && now - summary_t0 >= FT_PERIOD_NS) {
        ft_report(now, "60 s");
        summary_t0 = now;
    }
    return (uint64_t)rep;
}

// The second line of the 60-frame window: GPU busy time (timestamps), the time threads waited for GPU fences, VRAM and
// process memory, and which side holds the frame back. pace: the frame waited for pacing at least 15% of the window;
// gpu: the GPU was busy for 80% of the frame interval or more (without timestamps: threads waited for fences for half
// the interval or more); cpu otherwise.
static void perf_gpu_line(uint64_t frame, double interval_ms, double pace_share, uint64_t n) {
    PerfGpu g;
    memset(&g, 0, sizeof g);
    if (perf_gpu_stats) perf_gpu_stats(&g);
    double rw = plat_xchg64(&render_wait_ns, 0) / 1e6 / n, ow = plat_xchg64(&other_wait_ns, 0) / 1e6 / n;
    double gpu_ms = g.have_gpu ? g.gpu_ns / 1e6 / n : 0;
    char gs[96], vs[96];
    if (g.have_gpu) snprintf(gs, sizeof gs, "gpu avg %.2f ms (%llu parts timed, %llu not)", gpu_ms,
                             (unsigned long long)g.gpu_parts, (unsigned long long)g.gpu_missed);
    else snprintf(gs, sizeof gs, "gpu avg n/a");
    if (g.have_vram) snprintf(vs, sizeof vs, "vram %.0f of %.0f MiB%s", g.vram_used / 1048576.0, g.vram_budget / 1048576.0,
                              g.vram_exact ? "" : " (own allocations of the heap size)");
    else snprintf(vs, sizeof vs, "vram n/a");
    uint64_t res, prv;
    plat_process_memory(&res, &prv);
    const char *bound = pace_share >= 0.15 ? "pace"
                      : g.have_gpu ? (gpu_ms >= 0.8 * interval_ms ? "gpu" : "cpu")
                      : (rw + ow >= 0.5 * interval_ms ? "gpu" : "cpu");
    rt_log("perf: frame %llu: %s; fence wait per frame: render thread %.2f ms, other threads %.2f ms; %s; ram working set "
           "%.0f MiB, private %.0f MiB; bound: %s",
           (unsigned long long)frame, gs, rw, ow, vs, res / 1048576.0, prv / 1048576.0, bound);
}

void perf_present(uint64_t frame) {
    static uint64_t last, sum, max, n, win_start;
    static int64_t win_prev[PERF_CNT_N];
    prof_render_tid = plat_thread_id();
    if (rt_trace & RT_TRACE_SCHED) kern_sched_report(frame);
    uint64_t now = kern_now_ns(), d = last ? now - last : 0;
    ft_frame(frame, now, d);   // d is 0 on the first present: it only starts the period
    kern_core_diag_frame(frame, d);
    if (!(rt_trace & RT_TRACE_PERF)) {
        memset(frame_ns, 0, sizeof frame_ns);
        last = now;
        return;
    }
    static uint64_t slow_ns;   // CRAFTED_PERF_SLOW_MS (default 50): frames at least this long get a line of their own
    if (!slow_ns) {
        const char *e = cfg_get("CRAFTED_PERF_SLOW_MS");
        slow_ns = (uint64_t)(e && atoi(e) > 0 ? atoi(e) : 50) * 1000000ull;
    }
    if (last) {
        sum += d;
        n++;
        if (d > max) max = d, memcpy(worst_ns, frame_ns, sizeof worst_ns);
        if (d >= slow_ns)
            rt_log("perf: slow frame %llu: %.1f ms; blocked pipeline %.1f xlate %.1f texture %.1f astc %.1f fence %.1f pacing %.1f",
                   (unsigned long long)frame, d / 1e6, frame_ns[PERF_PIPE] / 1e6, frame_ns[PERF_XLATE] / 1e6,
                   frame_ns[PERF_TEX] / 1e6, frame_ns[PERF_ASTC] / 1e6, frame_ns[PERF_FENCE] / 1e6,
                   frame_ns[PERF_PACE] / 1e6);
    }
    memset(frame_ns, 0, sizeof frame_ns);
    last = now;
    if (!win_start) win_start = now;
    if (frame % 60) return;
    uint64_t span = now - win_start;
    int64_t win[PERF_CNT_N];
    for (int i = 0; i < PERF_CNT_N; i++) {
        int64_t v = __atomic_load_n(&counts[i], __ATOMIC_RELAXED);
        win[i] = v - win_prev[i];
        win_prev[i] = v;
    }
    uint64_t shader_keys, shader_xlated;
    gfx_shader_counts(&shader_keys, &shader_xlated);
    if (n && span)
        rt_log("perf: frame %llu: interval avg %.2f ms max %.2f ms (%.1f fps); render thread blocked: pacing %.0f%% fence %.0f%% drain %.0f%% pipeline build %.0f%% shader xlate %.0f%% texture %.0f%% (astc %.0f%%); pipelines built in background %lld, draws skipped pending %lld, waited %lld, waiting for a shader %lld, one-shot waited %lld; textures uploaded %lld re-uploaded %lld; slowest frame: xlate %.1f ms texture %.1f ms (astc %.1f) pipeline %.1f ms fence %.1f ms; shaders: %llu keys, %llu translated; replay avg %.2f ms",
               (unsigned long long)frame, sum / 1e6 / n, max / 1e6, n * 1e9 / sum, 100.0 * wait_ns[PERF_PACE] / span,
               100.0 * wait_ns[PERF_FENCE] / span, 100.0 * wait_ns[PERF_DRAIN] / span,
               100.0 * wait_ns[PERF_PIPE] / span, 100.0 * wait_ns[PERF_XLATE] / span,
               100.0 * wait_ns[PERF_TEX] / span, 100.0 * wait_ns[PERF_ASTC] / span,
               (long long)win[PERF_CNT_PIPE_ASYNC], (long long)win[PERF_CNT_PIPE_SKIP], (long long)win[PERF_CNT_PIPE_WAIT],
               (long long)win[PERF_CNT_SHADER_SKIP], (long long)win[PERF_CNT_ONESHOT_WAIT],
               (long long)win[PERF_CNT_TEX_UP], (long long)win[PERF_CNT_TEX_REUP], worst_ns[PERF_XLATE] / 1e6,
               worst_ns[PERF_TEX] / 1e6, worst_ns[PERF_ASTC] / 1e6, worst_ns[PERF_PIPE] / 1e6, worst_ns[PERF_FENCE] / 1e6,
               (unsigned long long)shader_keys, (unsigned long long)shader_xlated, plat_xchg64(&replay_ns, 0) / 1e6 / n);
    if (n && span) perf_gpu_line(frame, sum / 1e6 / n, (double)wait_ns[PERF_PACE] / span, n);
    sum = max = n = 0;
    memset(wait_ns, 0, sizeof wait_ns);
    win_start = now;
}

#ifdef CRAFTED_PERF_TEST
#include <stdarg.h>

unsigned rt_trace;
static uint64_t test_now_ns;
static char test_logs[8][512];
static int test_nlogs;

void rt_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *dst = test_nlogs < 8 ? test_logs[test_nlogs] : NULL;
    if (dst) {
        vsnprintf(dst, sizeof test_logs[0], fmt, ap);
        printf("%s\n", dst);
        test_nlogs++;
    }
    va_end(ap);
}
uint64_t kern_now_ns(void) { return test_now_ns; }
const char *cfg_get(const char *name) { (void)name; return NULL; }
void audio_dump_finish(void) {}
void gfx_shader_counts(uint64_t *keys, uint64_t *xlated) { *keys = 0; *xlated = 0; }
void kern_sched_report(uint64_t frame) { (void)frame; }
void kern_core_diag_frame(uint64_t frame, uint64_t interval_ns) { (void)frame; (void)interval_ns; }
uint32_t plat_thread_id(void) { return 1; }
int plat_thread_perf_core(void) { return -1; }
void plat_process_memory(uint64_t *res, uint64_t *prv) { *res = 0; *prv = 0; }

static int near_d(double a, double b, double eps) { return fabs(a - b) <= eps; }

int main(void) {
    int fail = 0;

    // 1. Trailing pause of 38.5 s: active_s vs wall_s and exact matching means.
    const uint64_t frames = 600;
    const uint64_t active_ns = 10000000000ull;   // 10.0 s active (60.0 fps)
    const uint64_t pause_ns = 38500000000ull;    // 38.5 s trailing pause -> 48.5 s wall
    const uint64_t t0 = 1000000000ull;
    const uint64_t now = t0 + active_ns + pause_ns;

    FtRates r;
    ft_rates_calc(frames, active_ns, t0, now, &r);
    double exp_wall_s = r.active_s + 38.5;
    double exp_mean_active = (double)frames / r.active_s;
    double exp_mean_wall = (double)frames / r.wall_s;
    if (!near_d(r.active_s, 10.0, 1e-12) || !near_d(r.wall_s, exp_wall_s, 1e-12) ||
        !near_d(r.mean_active, exp_mean_active, 1e-12) || !near_d(r.mean_wall, exp_mean_wall, 1e-12) ||
        near_d(r.mean_active, r.mean_wall, 1e-3)) {
        fprintf(stderr, "FAIL rates: active=%.6f wall=%.6f mean_active=%.6f mean_wall=%.6f\n",
                r.active_s, r.wall_s, r.mean_active, r.mean_wall);
        fail = 1;
    }

    // 2. Non-overlapping worst frame with non-zero PERF_ASTC inside PERF_TEX, PERF_FENCE, and PERF_DRAIN.
    FtWorst w;
    memset(&w, 0, sizeof w);
    w.frame = 42;
    w.ns = 100000000ull;             // 100.0 ms
    w.wait[PERF_XLATE] = 10000000ull; //  10.0 ms
    w.wait[PERF_PIPE] = 5000000ull;   //   5.0 ms
    w.wait[PERF_TEX] = 20000000ull;   //  20.0 ms (includes 12.0 ms ASTC)
    w.wait[PERF_ASTC] = 12000000ull;  //  12.0 ms -> tex_other = 8.0 ms
    w.wait[PERF_FENCE] = 15000000ull; //  15.0 ms
    w.wait[PERF_DRAIN] = 8000000ull;  //   8.0 ms
    w.wait[PERF_PACE] = 2000000ull;   //   2.0 ms
    w.replay = 25000000ull;           //  25.0 ms (sum accounted = 85.0 ms, unaccounted = 15.0 ms)

    FtWorstSplit s;
    ft_worst_split(&w, &s);
    double sum_ms = s.xlate_ms + s.pipe_ms + s.tex_other_ms + s.astc_ms + s.replay_ms +
                    s.fence_ms + s.drain_ms + s.pace_ms + s.unaccounted_ms;
    if (!near_d(s.tex_other_ms, 8.0, 1e-12) || !near_d(s.astc_ms, 12.0, 1e-12) ||
        !near_d(s.fence_ms, 15.0, 1e-12) || !near_d(s.drain_ms, 8.0, 1e-12) ||
        !near_d(s.unaccounted_ms, 15.0, 1e-12) || !near_d(s.overlap_ms, 0.0, 1e-12) ||
        !near_d(sum_ms, s.frame_ms, 1e-12)) {
        fprintf(stderr, "FAIL worst split: tex_other=%.3f astc=%.3f fence=%.3f drain=%.3f unacc=%.3f ov=%.3f sum=%.3f frame=%.3f\n",
                s.tex_other_ms, s.astc_ms, s.fence_ms, s.drain_ms, s.unaccounted_ms, s.overlap_ms, sum_ms, s.frame_ms);
        fail = 1;
    }

    // 3. Emit via ft_report and verify formatted strings.
    memset(&ft, 0, sizeof ft);
    test_nlogs = 0;
    ft.t0 = t0;
    ft.frames = frames;
    ft.sum = active_ns;
    double d_avg = (double)active_ns / (double)frames;
    ft.sumsq = (double)frames * d_avg * d_avg;
    ft.max_ns = w.ns;
    ft.hist[FT_BINS - 1] = 1;
    ft.hist[66] = (uint32_t)(frames - 1);
    ft.over25 = ft.over50 = 1;
    ft.worst[0] = w;
    ft.nworst = 1;
    ft_report(now, "exit");
    if (test_nlogs != 2 ||
        !strstr(test_logs[0], "active 10.0 s (mean 60.0 fps), wall 48.5 s (mean 12.4 fps)") ||
        !strstr(test_logs[1], "texture other 8.0, astc 12.0, replay 25.0, fence wait 15.0, drain 8.0, pacing 2.0, unaccounted 15.0")) {
        fprintf(stderr, "FAIL ft_report format (nlogs=%d)\n", test_nlogs);
        fail = 1;
    }

    // 4. Overlap case: replay includes waits, so accounted > frame_ms clamps unaccounted to 0 and reports overlap.
    FtWorst wo = w;
    wo.ns = 60000000ull; // 60.0 ms < 85.0 ms accounted -> overlap 25.0 ms
    FtWorstSplit so;
    ft_worst_split(&wo, &so);
    if (!near_d(so.unaccounted_ms, 0.0, 1e-12) || !near_d(so.overlap_ms, 25.0, 1e-12)) {
        fprintf(stderr, "FAIL overlap: unacc=%.3f overlap=%.3f\n", so.unaccounted_ms, so.overlap_ms);
        fail = 1;
    }

    if (!fail) printf("PASS: perf unit tests\n");
    return fail;
}
#endif
