// Adapted from TotK Recomp runtime/boot.c @ afae80c (MIT, Copyright (c) 2026 Valiantsin Dzerakh), itself from
// MacNativeGames games/totk/runtime/loader.c and services.c @ b75be8cf (MIT, Copyright (c) 2026 MacNativeGames
// contributors) and LAS Recomp runtime/main.c @ da35b83 (MIT, Copyright (c) 2026 Peiikai).
// The boot driver: the guest main thread runs the game's own nn::init::Start with three host callbacks, the second of
// which runs DT_INIT of main, subsdk0 and sdk; Start then calls nnMain. UE4's FEngineLoop runs from nnMain.
//
// Checkpoints (logged on every run):
//   module constructors    every module's constructor flag reads 2 after its DT_INIT
//   nnMain                 the game's entry, observed through its export
//   nvnBootstrapLoader     the first NVN call, in UE4's NVN RHI bring-up (nvn_procs.c reports it through
//                          rt_boot_event). --boot ends here with exit code 0.
//   present N              nvnQueuePresentTexture (nvn_api_obj.c, rt_frame_presented). --frames N ends the run after
//                          the Nth present with exit code 0.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "cfg.h"
#include "diag_bundle.h"
#include "fs.h"
#include "game_profile.h"
#include "gfx.h"
#include "host.h"
#include "fps_overlay.h"
#include "menu.h"
#include "osk.h"
#include "input.h"
#include "nvn.h"
#include "platform/platform.h"

// runtime/frame_rate.c: reads exefs/main's NSO0 Build ID, activates the matching versioned profile, and stops with a
// clear error for unknown or unpopulated Build IDs.
void frame_rate_select_profile(const char *exefs);

// nn::init::Start for Yoshi's Crafted World (NintendoSDK 4.4.1, 4 arguments):
// Start(main thread handle, arguments region, loader_ready, module_inits).
#define SYM_INIT_START "_ZN2nn4init5StartEmmPFvvES2_"
#define INIT_START_ARGS 4
#define CTOR_DONE 2   // a module's constructor flag after its DT_INIT ran the init_array

// Main guest thread launch settings, read from main.npdm META (priority at +0xE, core at +0xF, stack size at
// +0x1C) and handed to kernel.c (kern_main_thread_params). The values are the ones runtime/game_profile.h has for
// the game profile (44, 0, 0x20000); a profile with CRAFTED_MAIN_FROM_NPDM
// takes them from the user's main.npdm and checks them only against the kernel's ranges.
#define NPDM_PRIO_MAX 63
#define NPDM_CORE_MAX 3         // kernel.c NCORE
#define NPDM_STACK_MIN 0x1000u
#define NPDM_STACK_MAX (8u << 20)

static volatile int32_t inits_done;
uint64_t rt_guest_start_ns;

static uint32_t ctor_state(const RtLoaded *m) { return m->ctor_flag ? LD32(m->ctor_flag) : 0xffffffffu; }

static const char *caller(const Cpu *c, char *buf, int n) { return ldr_describe(c->x[30] - 4, buf, n); }

static void check_npdm(void) {
    size_t n;
    // Not hash-checked: cartridge and eShop releases differ in its ACID signature; the fields used are checked here.
    uint8_t *npdm = ldr_read_exefs(rt_config()->exefs, "main.npdm", &n);
    if (n < 0x80 || memcmp(npdm, "META", 4)) rt_fatal("boot: main.npdm has no META header");
    uint32_t stack;
    memcpy(&stack, npdm + 0x1C, 4);
    int prio = npdm[0xE], core = npdm[0xF];
    free(npdm);
#if CRAFTED_MAIN_FROM_NPDM
    // A profile without known main.npdm values: take them from the user's own file, checked only against the
    // kernel's ranges.
    if (prio > NPDM_PRIO_MAX || core >= NPDM_CORE_MAX || stack < NPDM_STACK_MIN || stack > NPDM_STACK_MAX ||
        (stack & 0xFFFu))
        rt_fatal("boot: main.npdm asks for priority %d, core %d, stack %#x, outside the kernel's ranges", prio, core,
                 stack);
    rt_log("boot: main thread from main.npdm: priority %d, core %d, stack %#x", prio, core, stack);
#else
    if (prio != CRAFTED_MAIN_PRIO || core != CRAFTED_MAIN_CORE || stack != CRAFTED_MAIN_STACK)
        rt_fatal("boot: main.npdm asks for priority %d, core %d, stack %#x; kernel.c builds %d, %d, %#x", prio, core,
                 stack, CRAFTED_MAIN_PRIO, CRAFTED_MAIN_CORE, CRAFTED_MAIN_STACK);
#endif
    kern_main_thread_params(prio, core, stack);
}

static void stats_line(void) {
    RtStats s = rt_stats();
    rt_logf("boot: passed (%llu SVCs, %llu threads)\n", (unsigned long long)s.svcs, (unsigned long long)s.threads);
}

// ---- the three callbacks of nn::init::Start (rtld's job on hardware)
static void cb_loader_ready(Cpu *c) {
    (void)c;
    rt_log("boot: rtld callback: modules linked");
}

// DT_INIT registers the module with musl (__nnmusl_init_dso) and runs its init_array; the constructor flag reads 2
// afterwards. The loaded modules are initialised in layout order (runtime/layout.py: main, subsdk0..subsdk9 when
// present, sdk), the order the SDK expects without a plugin. the game has main, subsdk0 and sdk; Yoshi's Crafted
// World has main and sdk only, so the list comes from the loader instead of a fixed set of names.
static void cb_module_inits(Cpu *c) {
    if (plat_cas32(&inits_done, 0, 0)) rt_fatal("boot: module constructors requested twice");
    int nm = ldr_count();
    if (nm <= 0) rt_fatal("boot: no modules loaded");
    for (int k = 0; k < nm; k++) {
        const RtLoaded *m = ldr_module(k);
        uint64_t entries = m->init_array_size / 8;
        if (!m->init) rt_fatal("boot: %s has no DT_INIT", m->name);
        rt_log("boot: ENTER %s DT_INIT (%llu init_array entries)", m->name, (unsigned long long)entries);
        rt_call(c, m->init, 0);
        uint32_t state = ctor_state(m);
        rt_log("boot: DT_INIT %s done, constructor flag %u", m->name, state);
        if (state != CTOR_DONE)
            rt_fatal("boot: %s DT_INIT left its constructor flag at %u, not %d", m->name, state, CTOR_DONE);
    }
    plat_xchg32(&inits_done, 1);
}

static void cb_module_finis(Cpu *c) {
    char lr[128];
    rt_fatal("boot: the game asked for module finalizers (from %s): the guest exited", caller(c, lr, sizeof lr));
}

// ---- checkpoints
static void run_end(void) {
    stats_line();
    fflush(stdout);
    fflush(stderr);
    fs_save_flush();
    if (!rt_config()->null_gfx) vk_pipeline_save();
    prof_write();   // plat_exit runs no atexit handlers
    diag_session_end();
    plat_exit(0);   // other guest threads are still running; nothing of theirs needs an orderly end
}

// what "nvn": nvnBootstrapLoader(detail), the first NVN call. Ends --boot; returns otherwise.
void rt_boot_event(const char *what, Cpu *c, const char *detail) {
    char at[128];
    if (strcmp(what, "nvn")) rt_fatal("boot: unknown checkpoint %s", what);
    rt_log("boot: first NVN call nvnBootstrapLoader(\"%s\") from %s", detail, caller(c, at, sizeof at));
    if (rt_config()->boot) run_end();
}

// ---- --shot: the presented texture as a PNG
// Deflated with zlib, each row filtered with PNG's Up filter. The stored (uncompressed) blocks this writer used before
// made 8 MB files of a 1920x1080 shot, and image viewers that re-encode large files showed them with false colour steps
// (the "banding" of Milestones 4 and 5: the texels read back were smooth). crc32_update and png_chunk are from TotK
// Recomp runtime/boot.c rt_write_png.
static uint32_t crc32_update(uint32_t crc, const uint8_t *p, size_t n) {
    static uint32_t table[256];
    if (!table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    for (size_t i = 0; i < n; i++) crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return crc;
}

static void png_chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n) {
    uint8_t hdr[8] = {(uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n};
    memcpy(hdr + 4, type, 4);
    uint32_t crc = crc32_update(crc32_update(~0u, hdr + 4, 4), data, n) ^ ~0u;
    uint8_t tail[4] = {(uint8_t)(crc >> 24), (uint8_t)(crc >> 16), (uint8_t)(crc >> 8), (uint8_t)crc};
    fwrite(hdr, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    fwrite(tail, 1, 4, f);
}

void rt_write_png(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h) {
    uint64_t row = 1 + 4ull * w, raw_n = row * h;
    uint8_t *raw = malloc(raw_n);
    if (!raw) rt_fatal("boot: out of memory for the shot");
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *cur = rgba + 4ull * w * y, *up = y ? cur - 4ull * w : NULL;
        uint8_t *o = raw + y * row;
        o[0] = 2;   // filter: Up, each byte less the byte above it
        for (uint64_t i = 0; i < 4ull * w; i++) o[1 + i] = (uint8_t)(cur[i] - (up ? up[i] : 0));
    }
    uLongf zn = compressBound((uLong)raw_n);
    uint8_t *z = malloc(zn);
    if (!z) rt_fatal("boot: out of memory for the shot");
    if (compress2(z, &zn, raw, (uLong)raw_n, 6) != Z_OK) rt_fatal("boot: cannot compress the shot");
    FILE *f = plat_fopen(path, "wb");
    if (!f) rt_fatal("boot: cannot write %s", path);
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    uint8_t ihdr[13] = {(uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w,
                        (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8), (uint8_t)h, 8, 6, 0, 0, 0};
    fwrite(sig, 1, 8, f);
    png_chunk(f, "IHDR", ihdr, 13);
    png_chunk(f, "IDAT", z, (uint32_t)zn);
    png_chunk(f, "IEND", NULL, 0);
    if (fclose(f)) rt_fatal("boot: cannot write %s", path);
    free(z);
    free(raw);
}

// The presented texture through the back end's ReadTexels (8-bit RGBA or BGRA), as TotK Recomp runtime/boot.c
// save_shot does.
static void save_shot(const tex_t *t, const char *path) {
    int fmt = t->d.format;
    int bgra = fmt == NVN_FORMAT_BGRA8 || fmt == NVN_FORMAT_BGRA8_SRGB;
    if (!bgra && fmt != NVN_FORMAT_RGBA8 && fmt != NVN_FORMAT_RGBA8_SRGB)
        rt_fatal("boot: --shot supports 8-bit RGBA and BGRA targets, the presented texture has NVN format %#x", fmt);
    uint32_t w = t->d.width, h = t->d.height;
    if (!rt_config()->null_gfx && gfx_replay_async()) gfx_backend()->finish();   // the frame may still be queued
    // At the host's size where the back end renders the window image larger (the render scale, vk_texture.c): read
    // through ReadTexels it would go back to the game's size
    uint8_t *px = gfx_backend()->read_host ? gfx_backend()->read_host(t, &w, &h) : NULL;
    if (!px) {
        w = t->d.width, h = t->d.height;
        px = malloc(4ull * w * h);
        if (!px) rt_fatal("boot: out of memory for the shot");
        view_t view;
        memset(&view, 0, sizeof view);
        NVNcopyRegion r = {.width = (int)w, .height = (int)h, .depth = 1};
        gfx_backend()->read_texels(t, &view, &r, px, 4ull * w, 4ull * w * h);
    }
    if (bgra)
        for (uint64_t i = 0; i < 4ull * w * h; i += 4) {
            uint8_t x = px[i];
            px[i] = px[i + 2];
            px[i + 2] = x;
        }
    for (uint64_t i = 3; i < 4ull * w * h; i += 4) px[i] = 255;   // the window's alpha is not shown
    rt_write_png(path, px, w, h);
    free(px);
    rt_logf("boot: shot %s (%ux%u)\n", path, w, h);
}

// CRAFTED_SHOTS=<first>-<last>[/<step>]: debug, every step-th present from first through last saved as
// shot-<present>.png in CRAFTED_SHOTS_DIR (default the working directory), for following a change over frames (the
// washed-out frames around a menu, issue 10). Each shot waits for the GPU, so the run slows while it lasts.
static void shots_frame(const tex_t *t, uint64_t n) {
    static int init;
    static uint64_t first, last, step = 1;
    if (!init) {
        init = 1;
        const char *e = cfg_get("CRAFTED_SHOTS");
        if (e && sscanf(e, "%llu-%llu/%llu", (unsigned long long *)&first, (unsigned long long *)&last,
                        (unsigned long long *)&step) >= 2 && step)
            rt_logf("boot: shots of presents %llu-%llu every %llu\n", (unsigned long long)first,
                    (unsigned long long)last, (unsigned long long)step);
        else
            first = last = 0;
    }
    if (!first || n < first || n > last || (n - first) % step) return;
    const char *dir = cfg_get("CRAFTED_SHOTS_DIR");
    char path[1024];
    snprintf(path, sizeof path, "%s%sshot-%06llu.png", dir ? dir : "", dir ? "/" : "", (unsigned long long)n);
    save_shot(t, path);
}

static volatile uint64_t presents;
uint64_t rt_presents(void) { return __atomic_load_n(&presents, __ATOMIC_RELAXED); }

// The nth present of the game's window t (n from 1). --frames N ends the run at the Nth.
void rt_frame_presented(const tex_t *t, uint64_t n) {
    __atomic_store_n(&presents, n, __ATOMIC_RELAXED);
    input_frame(n);
    menu_test_frame(n);
    osk_test_frame(n);
    fps_overlay_frame();
    shots_frame(t, n);
    const RtConfig *cfg = rt_config();
    uint64_t want = cfg->frames;
    if (!want || n < want) return;
    if (cfg->shot) save_shot(t, cfg->shot);
    GfxStats g = gfx_stats();
    rt_logf("boot: present %llu reached (nvn calls %llu, distinct procs %llu, unimplemented %llu, validation errors "
            "%llu, shader failures %llu, draws skipped %llu)\n", (unsigned long long)n,
            (unsigned long long)g.nvn_calls, (unsigned long long)g.nvn_distinct, (unsigned long long)g.unimplemented,
            (unsigned long long)g.validation_errors, (unsigned long long)g.shader_failures,
            (unsigned long long)g.draws_skipped);
    run_end();
}

// ---- the guest main thread
static uint64_t cb_addr[3];

static void guest_main(Cpu *c) {
    uint32_t handle = kern_main_thread(&c);
    uint64_t start = ldr_symbol(SYM_INIT_START);
    if (!start) rt_fatal("boot: %s is not exported", SYM_INIT_START);
    char d[128];
    rt_log("boot: ENTER nn::init::Start at %s, main thread %#x", ldr_describe(start, d, sizeof d), handle);
    // nn::init::Start(main thread handle, arguments region, loader_ready, module_inits[, module_finis])
    if (INIT_START_ARGS == 5)
        rt_call_top(c, start, 5, (uint64_t)handle, (uint64_t)0, cb_addr[0], cb_addr[1], cb_addr[2]);
    else
        rt_call_top(c, start, 4, (uint64_t)handle, (uint64_t)0, cb_addr[0], cb_addr[1]);
    rt_fatal("boot: nn::init::Start returned");
}

static void prewarm_main(void *arg) {
    (void)arg;
    vk_pipeline_prewarm();
}

void rt_boot(void) {
    const RtConfig *cfg = rt_config();
    frame_rate_select_profile(cfg->exefs);
    check_npdm();
    rt_log("boot: graphics back end %s", gfx_backend()->name);
    PlatThread *warm = NULL;
    if (!cfg->null_gfx) {
        if (!cfg->shot) vk_pipeline_async_enable();   // a --shot image must not depend on build timing
        // Shaders and pipelines recorded in earlier runs are made ready while the modules load; the guest waits.
        warm = plat_thread_new(prewarm_main, NULL, "prewarm");
    }
    ldr_load(cfg->exefs);
    cb_addr[0] = hostfn_register("<rtld loader_ready>", cb_loader_ready);
    cb_addr[1] = hostfn_register("<rtld module_inits>", cb_module_inits);
    cb_addr[2] = hostfn_register("<rtld module_finis>", cb_module_finis);
    hostfn_seal();
    frame_rate_install();
    uint64_t held = plat_now_ms();
    if (warm) plat_thread_join(warm);
    else if (!cfg->null_gfx) vk_pipeline_prewarm();
    held = plat_now_ms() - held;
    rt_log("boot: guest starts %llu ms after process start (%llu ms of it waiting for the prewarm)",
           (unsigned long long)(plat_process_uptime_ns() / 1000000), (unsigned long long)held);
    rt_guest_start_ns = kern_now_ns();
    kern_run_on_guest_main(guest_main);
    rt_fatal("boot: the guest main thread ended");
}
