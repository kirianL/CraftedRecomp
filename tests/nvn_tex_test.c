// Unit tests for NVN texture storage layout (runtime/nvn_tex.c) and block-linear deswizzle (runtime/tex_deswizzle.c).
// Covers NVN 4.4.1 sparse 64 KiB tiles (outside and inside the mip tail), layered 64 KiB alignment,
// non-sparse fallback parity, and swizzle/deswizzle/texels_box round-trips with padded GOB columns.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nvn_tex.h"
#include "tex.h"

const char *cfg_get(const char *key) {
    (void)key;
    return NULL;
}

static nvn_texdesc make_desc(uint8_t target, uint32_t flags, int format,
                             uint32_t w, uint32_t h, uint32_t d, uint32_t levels) {
    nvn_texdesc td = {0};
    td.target = target;
    td.flags = flags;
    td.format = format;
    td.width = w;
    td.height = h;
    td.depth = d;
    td.levels = levels;
    td.samples = 0;
    return td;
}

static void check_layout(const char *name, const nvn_texdesc *d, uint64_t want_size,
                         uint64_t want_layer, unsigned want_th, unsigned want_td,
                         uint32_t want_gobs0, uint32_t want_align) {
    nvn_texlayout L = {0};
    nvn_tex_layout(d, &L);
    uint32_t gx0 = nvn_tex_level_gobs_x(d, 0);
    if (L.size != want_size || L.layer_size != want_layer || L.tileH != want_th || L.tileD != want_td ||
        gx0 != want_gobs0 || L.align != want_align) {
        fprintf(stderr, "FAIL %s: got size=%#llx layer=%#llx th=%u td=%u gobs0=%u align=%u; "
                "want size=%#llx layer=%#llx th=%u td=%u gobs0=%u align=%u\n",
                name, (unsigned long long)L.size, (unsigned long long)L.layer_size, L.tileH, L.tileD, gx0, L.align,
                (unsigned long long)want_size, (unsigned long long)want_layer, want_th, want_td, want_gobs0, want_align);
        exit(1);
    }
}

static void check_same_as_non_sparse(const char *name, uint8_t target, uint32_t extra_flags, int format,
                                     uint32_t w, uint32_t h, uint32_t d, uint32_t levels) {
    nvn_texdesc sp = make_desc(target, 0x20u | extra_flags, format, w, h, d, levels);
    nvn_texdesc ns = make_desc(target, extra_flags, format, w, h, d, levels);
    nvn_texlayout Ls = {0}, Ln = {0};
    nvn_tex_layout(&sp, &Ls);
    nvn_tex_layout(&ns, &Ln);
    if (memcmp(&Ls, &Ln, sizeof Ls) != 0) {
        fprintf(stderr, "FAIL %s: sparse fallback differs from non-sparse "
                "(sp size=%#llx th=%u td=%u vs ns size=%#llx th=%u td=%u)\n",
                name, (unsigned long long)Ls.size, Ls.tileH, Ls.tileD,
                (unsigned long long)Ln.size, Ln.tileH, Ln.tileD);
        exit(1);
    }
    for (unsigned lv = 0; lv < (levels ? levels : 1u); lv++) {
        assert(nvn_tex_level_offset(&sp, lv) == nvn_tex_level_offset(&ns, lv));
        assert(nvn_tex_level_gobs_x(&sp, lv) == nvn_tex_level_gobs_x(&ns, lv));
        unsigned hs, ds, hn, dn;
        nvn_tex_level_tiles(&sp, lv, &hs, &ds);
        nvn_tex_level_tiles(&ns, lv, &hn, &dn);
        assert(hs == hn && ds == dn);
    }
}

static void check_roundtrip(const char *name, const nvn_texdesc *d, unsigned level, unsigned layer, uint32_t want_gx) {
    nvn_texlayout L = {0};
    nvn_tex_layout(d, &L);
    uint32_t row_bytes = 0, rows = 0, slices = 0, bpb = 0, gx = 0;
    uint64_t base = 0;
    unsigned th = 0, td = 0;
    assert(nvn_deswizzle_geom(d, level, layer, &row_bytes, &rows, &slices, &base, &th, &td, &bpb) == 0);
    gx = nvn_tex_level_gobs_x(d, level);
    assert(gx == want_gx);
    uint32_t unpadded_gx = (row_bytes + 63u) / 64u;
    uint32_t bh = 1u << th, bd = 1u << td;
    uint64_t blocks_y = (rows + 8u * bh - 1u) / (8u * bh);
    uint64_t blocks_z = (slices + bd - 1u) / bd;
    uint64_t lvl_bytes = (uint64_t)gx * blocks_y * blocks_z * (512ull << (th + td));
    assert(base + lvl_bytes <= L.size);

    size_t pitch = (size_t)row_bytes + 19u;
    size_t lin_sz = pitch * rows * slices;
    uint8_t *src = malloc(lin_sz);
    uint8_t *dst = malloc(lin_sz);
    uint8_t *bl = malloc((size_t)L.size);
    assert(src && dst && bl);

    const uint8_t sentinel = 0xA5;
    memset(bl, sentinel, (size_t)L.size);
    memset(dst, 0x5A, lin_sz);
    for (uint32_t z = 0; z < slices; z++)
        for (uint32_t y = 0; y < rows; y++)
            for (uint32_t x = 0; x < row_bytes; x++)
                src[((size_t)z * rows + y) * pitch + x] = (uint8_t)((x * 37u + y * 17u + z * 13u + level * 7u + 1u) & 0xFFu);

    assert(nvn_swizzle(d, level, layer, src, pitch, bl) == 0);
    // Verify padded GOB columns beyond ceil(row_bytes / 64) were not written.
    if (gx > unpadded_gx) {
        uint64_t block_sz = 512ull << (th + td);
        for (uint64_t bz = 0; bz < blocks_z; bz++)
            for (uint64_t by = 0; by < blocks_y; by++)
                for (uint64_t bx = unpadded_gx; bx < gx; bx++) {
                    uint64_t off = base + ((bz * blocks_y + by) * gx + bx) * block_sz;
                    for (uint64_t i = 0; i < block_sz; i++) {
                        if (bl[off + i] != sentinel) {
                            fprintf(stderr, "FAIL %s: padding GOB touched at off=%#llx\n", name, (unsigned long long)(off + i));
                            exit(1);
                        }
                    }
                }
    }
    assert(nvn_deswizzle(d, level, layer, bl, dst, pitch) == 0);
    for (uint32_t z = 0; z < slices; z++)
        for (uint32_t y = 0; y < rows; y++) {
            if (memcmp(src + ((size_t)z * rows + y) * pitch, dst + ((size_t)z * rows + y) * pitch, row_bytes) != 0) {
                fprintf(stderr, "FAIL %s: roundtrip mismatch at z=%u y=%u\n", name, z, y);
                exit(1);
            }
        }

    // Verify nvn_texels_box read and write match full-level deswizzle on a sub-region crossing 16B/64B boundaries.
    uint32_t bx = row_bytes > 80u ? 13u : 0u;
    uint32_t bw_sub = row_bytes > bx + 71u ? 71u : row_bytes - bx;
    uint32_t by = rows > 19u ? 5u : 0u;
    uint32_t bh_sub = rows > by + 11u ? 11u : rows - by;
    uint32_t bz = slices > 1u ? 1u : 0u;
    size_t sub_pitch = (size_t)bw_sub + 5u;
    uint8_t *sub = malloc(sub_pitch * bh_sub);
    assert(sub);
    assert(nvn_texels_box(d, level, layer, bx, by, bz, bw_sub, bh_sub, bl, sub, sub_pitch, 1) == 0);
    for (uint32_t r = 0; r < bh_sub; r++) {
        assert(memcmp(sub + r * sub_pitch, src + ((size_t)bz * rows + (by + r)) * pitch + bx, bw_sub) == 0);
        for (uint32_t i = 0; i < bw_sub; i++)
            sub[r * sub_pitch + i] ^= 0x3Cu;
    }
    assert(nvn_texels_box(d, level, layer, bx, by, bz, bw_sub, bh_sub, bl, sub, sub_pitch, 0) == 0);
    assert(nvn_deswizzle(d, level, layer, bl, dst, pitch) == 0);
    for (uint32_t r = 0; r < bh_sub; r++) {
        for (uint32_t i = 0; i < bw_sub; i++) {
            uint8_t want = (uint8_t)(src[((size_t)bz * rows + (by + r)) * pitch + bx + i] ^ 0x3Cu);
            assert(dst[((size_t)bz * rows + (by + r)) * pitch + bx + i] == want);
        }
    }

    free(sub);
    free(bl);
    free(dst);
    free(src);
}

int main(void) {
    // 1. Sparse cases confirmed in copies2.log (Yoshi's Crafted World UE4 cooked Switch textures).
    nvn_texdesc t_2688 = make_desc(1, 0x20, 0x48, 2688, 288, 1, 1);
    check_layout("2688x288 DXT5 sparse", &t_2688, 0x160000, 0x160000, 3, 0, 176, 512);

    nvn_texdesc t_1920x912 = make_desc(1, 0x20, 0x48, 1920, 912, 1, 1);
    check_layout("1920x912 DXT5 sparse", &t_1920x912, 0x200000, 0x200000, 3, 0, 128, 512);

    nvn_texdesc t_384 = make_desc(1, 0x20, 0x48, 384, 384, 1, 1);
    check_layout("384x384 DXT5 sparse", &t_384, 0x40000, 0x40000, 3, 0, 32, 512);

    nvn_texdesc t_1920x1080_dxt1 = make_desc(1, 0x20, 0x45, 1920, 1080, 1, 1);
    check_layout("1920x1080 DXT1 sparse", &t_1920x1080_dxt1, 0x140000, 0x140000, 3, 0, 64, 512);

    nvn_texdesc t_2320x1080 = make_desc(1, 0x20, 0x48, 2320, 1080, 1, 1);
    check_layout("2320x1080 DXT5 sparse", &t_2320x1080, 0x320000, 0x320000, 3, 0, 160, 512);

    nvn_texdesc t_rgba16f = make_desc(1, 0x20, 0x29, 2048, 2048, 1, 1);
    check_layout("2048x2048 RGBA16F sparse", &t_rgba16f, 0x2000000, 0x2000000, 3, 0, 256, 512);

    nvn_texdesc t_bgra256 = make_desc(1, 0x20, 0x9c, 256, 256, 1, 1);
    check_layout("256x256 BGRA8 sparse", &t_bgra256, 0x40000, 0x40000, 4, 0, 16, 512);

    nvn_texdesc t_bgra512 = make_desc(1, 0x20, 0x9a, 512, 256, 1, 1);
    check_layout("512x256 BGRA8 sparse", &t_bgra512, 0x80000, 0x80000, 4, 0, 32, 512);

    // 2. Sparse mip chains crossing into the mip tail.
    nvn_texdesc t_rgtc2 = make_desc(1, 0x20, 0x4b, 512, 512, 1, 10);
    check_layout("512x512 lv10 RGTC2 sparse", &t_rgtc2, 0x55e00, 0x55e00, 3, 0, 32, 512);
    assert(nvn_tex_level_offset(&t_rgtc2, 0) == 0);
    assert(nvn_tex_level_offset(&t_rgtc2, 1) == 0x40000);
    assert(nvn_tex_level_offset(&t_rgtc2, 2) == 0x50000);
    assert(nvn_tex_level_offset(&t_rgtc2, 3) == 0x54000);
    assert(nvn_tex_level_offset(&t_rgtc2, 4) == 0x55000);
    assert(nvn_tex_level_offset(&t_rgtc2, 5) == 0x55400);
    assert(nvn_tex_level_gobs_x(&t_rgtc2, 0) == 32);
    assert(nvn_tex_level_gobs_x(&t_rgtc2, 1) == 16);
    assert(nvn_tex_level_gobs_x(&t_rgtc2, 2) == 8);
    unsigned th, td;
    nvn_tex_level_tiles(&t_rgtc2, 0, &th, &td); assert(th == 3 && td == 0);
    nvn_tex_level_tiles(&t_rgtc2, 1, &th, &td); assert(th == 3 && td == 0);
    nvn_tex_level_tiles(&t_rgtc2, 2, &th, &td); assert(th == 2 && td == 0);
    nvn_tex_level_tiles(&t_rgtc2, 3, &th, &td); assert(th == 1 && td == 0);
    nvn_tex_level_tiles(&t_rgtc2, 4, &th, &td); assert(th == 0 && td == 0);

    nvn_texdesc t_768 = make_desc(1, 0x20, 0x48, 768, 768, 1, 10);
    assert(nvn_tex_level_gobs_x(&t_768, 0) == 48);
    assert(nvn_tex_level_gobs_x(&t_768, 1) == 32);  // 384x384: 24 rounded to 32 (still sparse)
    assert(nvn_tex_level_gobs_x(&t_768, 2) == 12);  // 192x192: in mip tail (unaligned)
    assert(nvn_tex_level_offset(&t_768, 1) == 0x90000);
    assert(nvn_tex_level_offset(&t_768, 2) == 0xd0000);
    nvn_tex_level_tiles(&t_768, 1, &th, &td); assert(th == 3 && td == 0);
    nvn_tex_level_tiles(&t_768, 2, &th, &td); assert(th == 3 && td == 0);  // lh=48 > 32, keeps th=3
    nvn_tex_level_tiles(&t_768, 3, &th, &td); assert(th == 2 && td == 0);  // 96x96: lh=24 <= 32, shrinks to th=2

    // 3. Sparse base level smaller than one sparse tile (numTiles == 0): exact fallback to non-sparse.
    check_same_as_non_sparse("1260x240 DXT5 tail", 1, 0, 0x48, 1260, 240, 1, 1);
    check_same_as_non_sparse("1920x240 DXT5 tail", 1, 0, 0x48, 1920, 240, 1, 1);
    check_same_as_non_sparse("64x64 DXT5 tail", 1, 0, 0x48, 64, 64, 1, 1);
    check_same_as_non_sparse("256x256 DXT1 tail", 1, 0, 0x45, 256, 256, 1, 1);

    // 4. 1-bpp, 2-bpp, 3D sparse, and layered/cubemap 64 KiB layer alignment.
    nvn_texdesc t_r8 = make_desc(1, 0x20, 0x01, 256, 256, 1, 1);
    check_layout("256x256 R8 sparse", &t_r8, 0x10000, 0x10000, 5, 0, 4, 512);

    nvn_texdesc t_r16 = make_desc(1, 0x20, 0x05, 256, 128, 1, 1);
    check_layout("256x128 R16 sparse", &t_r16, 0x10000, 0x10000, 4, 0, 8, 512);

    nvn_texdesc t_3d = make_desc(2, 0x20, 0x25, 64, 64, 16, 1);
    check_layout("64x64x16 RGBA8 3D sparse", &t_3d, 0x40000, 0x40000, 2, 4, 4, 512);

    nvn_texdesc t_3d_one = make_desc(2, 0x20, 0x25, 32, 32, 16, 1);
    check_layout("32x32x16 RGBA8 3D 1-tile", &t_3d_one, 0x10000, 0x10000, 2, 4, 2, 512);

    nvn_texdesc t_single_m2 = make_desc(1, 0x20, 0x48, 256, 256, 1, 2);
    check_layout("256x256 lv2 DXT5 non-layered", &t_single_m2, 0x14000, 0x14000, 3, 0, 16, 512);

    nvn_texdesc t_arr = make_desc(4, 0x20, 0x48, 256, 256, 3, 2);
    check_layout("256x256x3 lv2 DXT5 2D_ARRAY sparse", &t_arr, 0x60000, 0x20000, 3, 0, 16, 512);

    nvn_texdesc t_cube = make_desc(8, 0x20, 0x48, 256, 256, 1, 2);
    check_layout("256x256 lv2 DXT5 CUBEMAP sparse", &t_cube, 0xc0000, 0x20000, 3, 0, 16, 512);

    // 5. Non-eligible sparse descriptors fall back to standard layout.
    check_same_as_non_sparse("1D sparse", 0, 0, 0x25, 256, 1, 1, 1);
    check_same_as_non_sparse("1D_ARRAY sparse", 3, 0, 0x25, 256, 4, 1, 1);
    check_same_as_non_sparse("BUFFER sparse", 10, 0, 0x25, 256, 1, 1, 1);
    check_same_as_non_sparse("LINEAR sparse", 1, 0x10, 0x25, 256, 256, 1, 1);
    check_same_as_non_sparse("DISPLAY sparse", 1, 0x02, 0x25, 256, 256, 1, 1);
    check_same_as_non_sparse("RGB32 12-byte sparse", 1, 0, 0x22, 256, 256, 1, 1);
    {
        nvn_texdesc sp = make_desc(1, 0x20, 0x48, 384, 384, 1, 1);
        nvn_texdesc ns = make_desc(1, 0x00, 0x48, 384, 384, 1, 1);
        sp.pkg_block_h = 3;
        ns.pkg_block_h = 3;
        nvn_texlayout Ls = {0}, Ln = {0};
        nvn_tex_layout(&sp, &Ls);
        nvn_tex_layout(&ns, &Ln);
        assert(memcmp(&Ls, &Ln, sizeof Ls) == 0);
        assert(nvn_tex_level_gobs_x(&sp, 0) == nvn_tex_level_gobs_x(&ns, 0));
    }

    // 6. Non-sparse regressions (standard block-linear layout preserved).
    nvn_texdesc ns_384 = make_desc(1, 0x00, 0x48, 384, 384, 1, 1);
    check_layout("384x384 DXT5 non-sparse", &ns_384, 0x30000, 0x30000, 4, 0, 24, 512);

    nvn_texdesc ns_1920 = make_desc(1, 0x08, 0x45, 1920, 1080, 1, 1);
    check_layout("1920x1080 DXT1 non-sparse", &ns_1920, 0x168000, 0x168000, 4, 0, 60, 512);

    // MINIMAL_LAYOUT (0x200) shrinks layout when default footprint > minimal footprint.
    nvn_texdesc ns_def = make_desc(1, 0x00, 0x25, 256, 72, 1, 1);
    nvn_texdesc ns_min = make_desc(1, 0x200, 0x25, 256, 72, 1, 1);
    nvn_texlayout Ld = {0}, Lm = {0};
    nvn_tex_layout(&ns_def, &Ld);
    nvn_tex_layout(&ns_min, &Lm);
    assert(Ld.tileH == 3 && Lm.tileH == 0 && Lm.size < Ld.size);

    // LINEAR and LINEAR_RENDER_TARGET.
    nvn_texdesc lin = make_desc(1, 0x10, 0x25, 100, 16, 1, 1);
    check_layout("LINEAR RGBA8", &lin, 416u * 16u, 416u * 16u, 0, 0, 0, 32);
    nvn_texdesc lin_rt = make_desc(1, 0x40, 0x25, 100, 16, 1, 1);
    check_layout("LINEAR_RT RGBA8", &lin_rt, 512u * 16u, 512u * 16u, 0, 0, 0, 128);

    // 7. Swizzle / deswizzle / nvn_texels_box round-trips on padded sparse textures.
    check_roundtrip("rt 384x384 DXT5", &t_384, 0, 0, 32);
    check_roundtrip("rt 2688x288 DXT5", &t_2688, 0, 0, 176);
    check_roundtrip("rt 1920x1080 DXT1", &t_1920x1080_dxt1, 0, 0, 64);
    check_roundtrip("rt 512x512 RGTC2 mip0", &t_rgtc2, 0, 0, 32);
    check_roundtrip("rt 512x512 RGTC2 mip1", &t_rgtc2, 1, 0, 16);
    check_roundtrip("rt 512x512 RGTC2 mip2", &t_rgtc2, 2, 0, 8);
    check_roundtrip("rt 512x512 RGTC2 mip3", &t_rgtc2, 3, 0, 4);
    check_roundtrip("rt 256x256 R8", &t_r8, 0, 0, 4);
    check_roundtrip("rt 64x64x16 RGBA8 3D", &t_3d, 0, 0, 4);
    check_roundtrip("rt 256x256x3 DXT5 layer2", &t_arr, 0, 2, 16);

    puts("nvn_tex_test: passed");
    return 0;
}
