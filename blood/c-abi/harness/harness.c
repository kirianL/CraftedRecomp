// Bit-exact comparison and benchmark of the Blood NVN layout/deswizzle DLL (c-abi) against CraftedRecomp's
// runtime/nvn_tex.c and runtime/tex_deswizzle.c. Uses the same descriptors as tests/nvn_tex_test.c plus random ones.
// Build: see build_harness.cmd. Run from this folder with yoshi_layout.dll next to the exe.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "yoshi_layout.h"
#include "nvn_tex.h"
#include "tex.h"

const char *cfg_get(const char *key) { (void)key; return NULL; }

typedef yoshi_layout_AbiLayout (*fn_compute)(const yoshi_layout_AbiDesc *);
typedef uint32_t (*fn_gobs_x)(const yoshi_layout_AbiDesc *, uint32_t);
typedef uint64_t (*fn_offset)(const yoshi_layout_AbiDesc *, uint32_t);
typedef uint64_t (*fn_tiles)(const yoshi_layout_AbiDesc *, uint32_t);
typedef int32_t (*fn_swizzle)(const yoshi_layout_AbiDesc *, uint32_t, uint32_t, const uint8_t *, size_t, uint64_t,
                               uint8_t *, size_t);
typedef int32_t (*fn_deswizzle)(const yoshi_layout_AbiDesc *, uint32_t, uint32_t, const uint8_t *, size_t,
                                 uint8_t *, size_t, uint64_t);

static fn_compute b_compute;
static fn_gobs_x b_gobs_x;
static fn_offset b_offset;
static fn_tiles b_tiles;
static fn_swizzle b_swizzle;
static fn_deswizzle b_deswizzle;

static int failures;
#define FAIL(...) do { failures++; printf("FAIL: " __VA_ARGS__); putchar('\n'); } while (0)

static nvn_texdesc make_desc(uint8_t target, uint32_t flags, int format, uint32_t w, uint32_t h, uint32_t d,
                              uint32_t levels, int samples) {
    nvn_texdesc td = {0};
    td.target = target;
    td.flags = (int)flags;
    td.format = format;
    td.width = w;
    td.height = h;
    td.depth = d;
    td.levels = levels;
    td.samples = samples;
    return td;
}

static yoshi_layout_AbiDesc to_abi(const nvn_texdesc *d) {
    yoshi_layout_AbiDesc a = {0};
    a.target = d->target;
    a.format = d->format;
    a.flags = (uint32_t)d->flags;
    a.samples = d->samples;
    a.width = d->width;
    a.height = d->height;
    a.depth = d->depth;
    a.levels = d->levels;
    a.stride = d->stride;
    a.pkg_block_h = (int)d->pkg_block_h;
    return a;
}

static const char *g_cur = "";

static void check_layout(const char *name, const nvn_texdesc *d) {
    g_cur = name;
    yoshi_layout_AbiDesc a = to_abi(d);
    nvn_texlayout Lc = {0};
    nvn_tex_layout(d, &Lc);
    yoshi_layout_AbiLayout Lb = b_compute(&a);
    if (Lc.size != Lb.size || Lc.layer_size != Lb.layer_size || Lc.align != Lb.align ||
        Lc.layers != Lb.layers || Lc.bpb != Lb.bpb || Lc.tileH != Lb.tile_h || Lc.tileD != Lb.tile_d) {
        FAIL("%s layout: C size=%#llx layer=%#llx align=%u layers=%u bpb=%u th=%u td=%u | Blood size=%#llx "
             "layer=%#llx align=%u layers=%u bpb=%u th=%u td=%u", name, (unsigned long long)Lc.size,
             (unsigned long long)Lc.layer_size, Lc.align, Lc.layers, Lc.bpb, Lc.tileH, Lc.tileD,
             (unsigned long long)Lb.size, (unsigned long long)Lb.layer_size, Lb.align, Lb.layers, Lb.bpb, Lb.tile_h,
             Lb.tile_d);
    }
    uint32_t nlv = d->levels ? d->levels : 1;
    for (uint32_t lv = 0; lv < nlv + 2; lv++) {   // +2: out-of-range levels too
        uint32_t gc = nvn_tex_level_gobs_x(d, lv), gb = b_gobs_x(&a, lv);
        uint64_t oc = nvn_tex_level_offset(d, lv), ob = b_offset(&a, lv);
        uint64_t bc = 0, bb = 0;
        unsigned th = 0, td = 0;
        nvn_tex_level_tiles(d, lv, &th, &td);
        bc = (uint64_t)th | ((uint64_t)td << 32);
        bb = b_tiles(&a, lv);
        if (gc != gb || oc != ob || bc != bb) {
            FAIL("%s level %u: C gobs_x=%u off=%#llx tiles=%#llx | Blood gobs_x=%u off=%#llx tiles=%#llx", name, lv, gc,
                 (unsigned long long)oc, (unsigned long long)bc, gb, (unsigned long long)ob,
                 (unsigned long long)bb);
        }
    }
    (void)g_cur;
}

static uint64_t rng_state = 0x123456789ABCDEF0ull;
static uint32_t rnd(uint32_t n) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return (uint32_t)(rng_state % n);
}

static const int FORMATS[] = {0x01, 0x05, 0x09, 0x0A, 0x16, 0x19, 0x25, 0x29, 0x2e, 0x35, 0x37, 0x3d, 0x41, 0x44,
                                0x45, 0x48, 0x4b, 0x51, 0x67, 0x76, 0x79, 0x94, 0x9a, 0x9c, 0x22, 0x7a};
static const int NFORMATS = (int)(sizeof FORMATS / sizeof *FORMATS);
static const uint32_t FLAGS[] = {0, 0x8, 0x20, 0x28, 0x10, 0x40, 0x200, 0x220, 0x24, 0x2};
static const int NFLAGS = (int)(sizeof FLAGS / sizeof *FLAGS);
static const uint8_t TARGETS[] = {0, 1, 2, 3, 4, 6, 8, 9, 10};
static const int NTARGETS = (int)(sizeof TARGETS / sizeof *TARGETS);
static const int SAMPLES[] = {0, 1, 2, 4, 8};
static const int NSAMPLES = (int)(sizeof SAMPLES / sizeof *SAMPLES);

static void check_deswizzle(const char *name, const nvn_texdesc *d, uint32_t level, uint32_t layer) {
    yoshi_layout_AbiDesc a = to_abi(d);
    uint32_t row_bytes = 0, rows = 0, slices = 0, bpb = 0;
    uint64_t base = 0;
    unsigned th = 0, td = 0;
    int rc = nvn_deswizzle_geom(d, level, layer, &row_bytes, &rows, &slices, &base, &th, &td, &bpb);
    yoshi_layout_AbiLayout Lb = b_compute(&a);
    if (rc != 0) {
        // both must refuse: Blood returns -1
        size_t lin_sz = 4096, bl_sz = 4096;
        uint8_t *lin = (uint8_t *)malloc(lin_sz);
        uint8_t *bl = (uint8_t *)malloc(bl_sz);
        memset(lin, 1, lin_sz);
        memset(bl, 2, bl_sz);
        int32_t br = b_deswizzle(&a, level, layer, bl, bl_sz, lin, lin_sz, 16);
        if (br != -1) FAIL("%s level %u layer %u: C refused (%d) but Blood returned %d", name, level, layer, rc, br);
        free(lin);
        free(bl);
        return;
    }
    uint32_t gx = nvn_tex_level_gobs_x(d, level);
    if (gx == 0) {
        FAIL("%s level %u: gobs_x 0", name, level);
        return;
    }
    uint64_t pitch = (uint64_t)row_bytes + 19;
    size_t lin_sz = (size_t)(pitch * rows * slices);
    size_t bl_sz = (size_t)Lb.size;
    uint8_t *src = (uint8_t *)malloc(lin_sz), *c_lin = (uint8_t *)malloc(lin_sz), *b_lin = (uint8_t *)malloc(lin_sz);
    uint8_t *c_bl = (uint8_t *)malloc(bl_sz), *b_bl = (uint8_t *)malloc(bl_sz);
    if (!src || !c_lin || !b_lin || !c_bl || !b_bl) {
        FAIL("%s: out of memory", name);
        return;
    }
    for (uint32_t z = 0; z < slices; z++)
        for (uint32_t y = 0; y < rows; y++)
            for (uint32_t x = 0; x < row_bytes; x++)
                src[(size_t)(z * (uint64_t)rows + y) * pitch + x] =
                    (uint8_t)((x * 37u + y * 17u + z * 13u + level * 7u + 1u) & 0xFFu);
    memset(c_bl, 0xA5, bl_sz);
    memset(b_bl, 0xA5, bl_sz);
    memset(c_lin, 0x5A, lin_sz);
    memset(b_lin, 0x5A, lin_sz);
    if (nvn_swizzle(d, level, layer, src, (size_t)pitch, c_bl) != 0) FAIL("%s: C nvn_swizzle failed", name);
    int32_t r = b_swizzle(&a, level, layer, src, lin_sz, pitch, b_bl, bl_sz);
    if (r != 0) FAIL("%s level %u layer %u: Blood yoshi_swizzle returned %d", name, level, layer, r);
    if (memcmp(c_bl, b_bl, bl_sz) != 0) {
        size_t i = 0;
        while (c_bl[i] == b_bl[i]) i++;
        FAIL("%s level %u layer %u: swizzle differs at byte %zu (%#x vs %#x)", name, level, layer, i, c_bl[i], b_bl[i]);
    }
    if (nvn_deswizzle(d, level, layer, c_bl, c_lin, (size_t)pitch) != 0) FAIL("%s: C nvn_deswizzle failed", name);
    r = b_deswizzle(&a, level, layer, b_bl, bl_sz, b_lin, lin_sz, pitch);
    if (r != 0) FAIL("%s level %u layer %u: Blood yoshi_deswizzle returned %d", name, level, layer, r);
    if (memcmp(c_lin, b_lin, lin_sz) != 0) {
        size_t i = 0;
        while (c_lin[i] == b_lin[i]) i++;
        FAIL("%s level %u layer %u: deswizzle differs at byte %zu", name, level, layer, i);
    }
    for (uint32_t z = 0; z < slices; z++)
        for (uint32_t y = 0; y < rows; y++)
            if (memcmp(src + (size_t)(z * (uint64_t)rows + y) * pitch, c_lin + (size_t)(z * (uint64_t)rows + y) * pitch,
                       row_bytes) != 0) {
                FAIL("%s level %u layer %u: roundtrip mismatch at z=%u y=%u", name, level, layer, z, y);
                z = slices;
                y = rows;
            }
    free(src), free(c_lin), free(b_lin), free(c_bl), free(b_bl);
}

static double now_s(void) {
    static LARGE_INTEGER freq;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart / (double)freq.QuadPart;
}

int main(void) {
    HMODULE h = LoadLibraryA("yoshi_layout.dll");
    if (!h) {
        printf("FAIL: cannot load yoshi_layout.dll (%lu)\n", GetLastError());
        return 1;
    }
    b_compute = (fn_compute)GetProcAddress(h, "yoshi_layout_compute");
    b_gobs_x = (fn_gobs_x)GetProcAddress(h, "yoshi_layout_level_gobs_x");
    b_offset = (fn_offset)GetProcAddress(h, "yoshi_layout_level_offset");
    b_tiles = (fn_tiles)GetProcAddress(h, "yoshi_layout_level_tiles");
    b_swizzle = (fn_swizzle)GetProcAddress(h, "yoshi_swizzle");
    b_deswizzle = (fn_deswizzle)GetProcAddress(h, "yoshi_deswizzle");
    if (!b_compute || !b_gobs_x || !b_offset || !b_tiles || !b_swizzle || !b_deswizzle) {
        printf("FAIL: missing exports\n");
        return 1;
    }

    // 1. The descriptors of tests/nvn_tex_test.c.
    nvn_texdesc known[24];
    int nk = 0;
    known[nk++] = make_desc(1, 0x20, 0x48, 2688, 288, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x48, 1920, 912, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x48, 384, 384, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x45, 1920, 1080, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x48, 2320, 1080, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x29, 2048, 2048, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x9c, 256, 256, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x9a, 512, 256, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x4b, 512, 512, 1, 10, 0);
    known[nk++] = make_desc(1, 0x20, 0x48, 768, 768, 1, 10, 0);
    known[nk++] = make_desc(1, 0x20, 0x48, 1260, 240, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x45, 256, 256, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x01, 256, 256, 1, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x05, 256, 128, 1, 1, 0);
    known[nk++] = make_desc(2, 0x20, 0x25, 64, 64, 16, 1, 0);
    known[nk++] = make_desc(2, 0x20, 0x25, 32, 32, 16, 1, 0);
    known[nk++] = make_desc(1, 0x20, 0x48, 256, 256, 1, 2, 0);
    known[nk++] = make_desc(4, 0x20, 0x48, 256, 256, 3, 2, 0);
    known[nk++] = make_desc(8, 0x20, 0x48, 256, 256, 1, 2, 0);
    known[nk++] = make_desc(1, 0x00, 0x48, 384, 384, 1, 1, 0);
    known[nk++] = make_desc(1, 0x08, 0x45, 1920, 1080, 1, 1, 0);
    known[nk++] = make_desc(1, 0x00, 0x25, 256, 72, 1, 1, 0);
    known[nk++] = make_desc(1, 0x200, 0x25, 256, 72, 1, 1, 0);
    known[nk++] = make_desc(1, 0x10, 0x25, 100, 16, 1, 1, 0);
    for (int i = 0; i < nk; i++) check_layout("known", &known[i]);
    {
        nvn_texdesc a = make_desc(1, 0x20, 0x48, 384, 384, 1, 1, 0), b = make_desc(1, 0x00, 0x48, 384, 384, 1, 1, 0);
        a.pkg_block_h = 3;
        b.pkg_block_h = 3;
        check_layout("pkg", &a);
        check_layout("pkg", &b);
    }
    printf("layout checks on known descriptors: %d, failures %d\n", nk + 2, failures);

    // 2. Random descriptors.
    int nrand = 3000;
    for (int i = 0; i < nrand; i++) {
        int fmt = FORMATS[rnd((uint32_t)NFORMATS)];
        uint8_t tgt = TARGETS[rnd((uint32_t)NTARGETS)];
        uint32_t flags = FLAGS[rnd((uint32_t)NFLAGS)];
        uint32_t w = 1 + rnd(4096), h = 1 + rnd(2048), d = 1 + rnd(64);
        uint32_t maxlv = 1;
        while ((w >> maxlv) > 0 || (h >> maxlv) > 0) {
            maxlv++;
            if (maxlv >= 12) break;
        }
        uint32_t lv = 1 + rnd(maxlv);
        int smp = SAMPLES[rnd((uint32_t)NSAMPLES)];
        nvn_texdesc d0 = make_desc(tgt, flags, fmt, w, h, d, lv, smp);
        check_layout("random", &d0);
    }
    printf("layout checks on %d random descriptors: failures %d\n", nrand, failures);

    // 3. Deswizzle round trips: known small/medium cases plus random ones.
    int ndes = 0;
    nvn_texdesc dw[10];
    int ndw = 0;
    dw[ndw++] = make_desc(1, 0x20, 0x48, 384, 384, 1, 1, 0);
    dw[ndw++] = make_desc(1, 0x20, 0x48, 2688, 288, 1, 1, 0);
    dw[ndw++] = make_desc(1, 0x20, 0x45, 1920, 1080, 1, 1, 0);
    dw[ndw++] = make_desc(1, 0x20, 0x4b, 512, 512, 1, 10, 0);
    dw[ndw++] = make_desc(1, 0x20, 0x01, 256, 256, 1, 1, 0);
    dw[ndw++] = make_desc(2, 0x20, 0x25, 64, 64, 16, 1, 0);
    dw[ndw++] = make_desc(4, 0x20, 0x48, 256, 256, 3, 2, 0);
    dw[ndw++] = make_desc(1, 0x10, 0x25, 100, 16, 1, 1, 0);
    dw[ndw++] = make_desc(1, 0x40, 0x9c, 320, 180, 1, 1, 0);
    for (int i = 0; i < ndw; i++) {
        uint32_t nlv = dw[i].levels ? dw[i].levels : 1;
        for (uint32_t lv = 0; lv < nlv && lv < 4; lv++) {
            uint32_t nl = dw[i].target == 4 ? 3 : dw[i].target == 8 ? 6 : 1;
            for (uint32_t ly = 0; ly < nl; ly++) {
                check_deswizzle("known-dw", &dw[i], lv, ly);
                ndes++;
            }
        }
    }
    for (int i = 0; i < 200; i++) {
        int fmt = FORMATS[rnd((uint32_t)NFORMATS)];
        uint32_t flags = FLAGS[rnd((uint32_t)NFLAGS)];
        uint8_t tgt = TARGETS[rnd((uint32_t)NTARGETS)];
        uint32_t w = 1 + rnd(512), h = 1 + rnd(512), d = 1 + rnd(8);
        uint32_t lv = 1 + rnd(6);
        int smp = SAMPLES[rnd((uint32_t)NSAMPLES)];
        nvn_texdesc d0 = make_desc(tgt, flags, fmt, w, h, d, lv, smp);
        // bound the storage so 200 cases stay fast
        nvn_texlayout L = {0};
        nvn_tex_layout(&d0, &L);
        if (L.size > (8u << 20)) continue;
        check_deswizzle("random-dw", &d0, 0, 0);
        ndes++;
    }
    printf("deswizzle checks: %d, failures %d\n", ndes, failures);

    // 4. Benchmarks.
    {
        // layout: 16 descriptors, 4,000,000 calls
        nvn_texdesc lb[16];
        yoshi_layout_AbiDesc la[16];
        for (int i = 0; i < 16; i++) {
            lb[i] = make_desc(TARGETS[i % NTARGETS], FLAGS[i % NFLAGS], FORMATS[i % NFORMATS], 64u + (uint32_t)i * 97u,
                               64u + (uint32_t)i * 53u, 1u + (uint32_t)(i % 8), 1u + (uint32_t)(i % 6),
                               SAMPLES[i % NSAMPLES]);
            la[i] = to_abi(&lb[i]);
        }
        const int iters = 2000000;
        volatile uint64_t sink = 0;
        double t0 = now_s();
        for (int i = 0; i < iters; i++) {
            nvn_texlayout L = {0};
            nvn_tex_layout(&lb[i & 15], &L);
            sink += L.size;
        }
        double tc = now_s() - t0;
        t0 = now_s();
        for (int i = 0; i < iters; i++) {
            yoshi_layout_AbiLayout L = b_compute(&la[i & 15]);
            sink += L.size;
        }
        double tb = now_s() - t0;
        printf("bench layout            : C %.2f ns/op, Blood %.2f ns/op (%.2fx) [%d calls]\n", tc * 1e9 / iters,
               tb * 1e9 / iters, tb / tc, iters);
        printf("  (sink %llu)\n", (unsigned long long)sink);
    }
    {
        // deswizzle: 384x384 DXT5 sparse (256 KiB storage) x 2000, and 2688x288 DXT5 sparse (0x160000) x 300
        nvn_texdesc d0 = make_desc(1, 0x20, 0x48, 384, 384, 1, 1, 0), d1 = make_desc(1, 0x20, 0x48, 2688, 288, 1, 1, 0);
        nvn_texdesc dws[2] = {d0, d1};
        int reps[2] = {2000, 300};
        for (int k = 0; k < 2; k++) {
            nvn_texdesc *d = &dws[k];
            yoshi_layout_AbiDesc a = to_abi(d);
            uint32_t row_bytes, rows, slices, bpb;
            uint64_t base;
            unsigned th, td;
            nvn_deswizzle_geom(d, 0, 0, &row_bytes, &rows, &slices, &base, &th, &td, &bpb);
            yoshi_layout_AbiLayout L = b_compute(&a);
            uint64_t pitch = (uint64_t)row_bytes + 19;
            size_t lin_sz = (size_t)(pitch * rows * slices);
            uint8_t *lin = (uint8_t *)malloc(lin_sz), *bl1 = (uint8_t *)malloc((size_t)L.size);
            uint8_t *bl2 = (uint8_t *)malloc((size_t)L.size), *out = (uint8_t *)malloc(lin_sz);
            for (size_t i = 0; i < lin_sz; i++) lin[i] = (uint8_t)(i * 31u + 7u);
            memset(bl1, 0, (size_t)L.size);
            memset(bl2, 0, (size_t)L.size);
            double bytes = (double)lin_sz * (double)reps[k];
            double t0 = now_s();
            for (int i = 0; i < reps[k]; i++) nvn_deswizzle(d, 0, 0, bl1, out, (size_t)pitch);
            double tc = now_s() - t0;
            t0 = now_s();
            for (int i = 0; i < reps[k]; i++) b_deswizzle(&a, 0, 0, bl1, (size_t)L.size, out, lin_sz, pitch);
            double tb = now_s() - t0;
            // also time swizzle (linear -> block linear)
            t0 = now_s();
            for (int i = 0; i < reps[k]; i++) nvn_swizzle(d, 0, 0, lin, (size_t)pitch, bl1);
            double tcs = now_s() - t0;
            t0 = now_s();
            for (int i = 0; i < reps[k]; i++) b_swizzle(&a, 0, 0, lin, lin_sz, pitch, bl2, (size_t)L.size);
            double tbs = now_s() - t0;
            printf("bench deswizzle %-14s: C %8.2f ms (%6.1f MiB/s), Blood %8.2f ms (%6.1f MiB/s) (%.2fx) [%d calls]\n",
                   k == 0 ? "384x384 DXT5" : "2688x288 DXT5", tc * 1e3, bytes / tc / 1048576.0, tb * 1e3,
                   bytes / tb / 1048576.0, tb / tc, reps[k]);
            printf("bench swizzle   %-14s: C %8.2f ms (%6.1f MiB/s), Blood %8.2f ms (%6.1f MiB/s) (%.2fx) [%d calls]\n",
                   k == 0 ? "384x384 DXT5" : "2688x288 DXT5", tcs * 1e3, bytes / tcs / 1048576.0, tbs * 1e3,
                   bytes / tbs / 1048576.0, tbs / tcs, reps[k]);
            free(lin), free(bl1), free(bl2), free(out);
        }
    }
    printf(failures ? "HARNESS: FAILED (%d failures)\n" : "HARNESS: passed\n", failures);
    return failures ? 1 : 0;
}
