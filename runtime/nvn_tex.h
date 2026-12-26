// Adapted from TotK Recomp runtime/nvn_tex.h @ afae80c (MIT, Copyright (c) 2026 Valiantsin Dzerakh).
// NVN texture storage layout (Tegra X1 block-linear), see nvn_tex.c.
// Ported from MacNativeGames games/totk/third_party/d2r_gfx/gfx/nvn/nvn_tex.h @ b75be8cf (zlib, deko3d-derived; see nvn_tex.c).
// nvn_texdesc and nvn_texlayout are defined in nvn_obj.h.
#pragma once
#include <stdint.h>
#include "nvn_obj.h"

void nvn_tex_layout(const nvn_texdesc *d, nvn_texlayout *o);
uint64_t nvn_tex_level_offset(const nvn_texdesc *d, unsigned level);
int nvn_fmt_bpb(int format, int *bw, int *bh);   // Bytes per block (0 = unknown format), block width and height
// Base block-linear geometry resolved once (one resolve_tiles pass), shared by every level and layer query.
typedef struct nvn_texbase {
    unsigned dpl;           // dimensions: 1, 2 or 3
    int layered;
    uint32_t w, h, z;       // base dimensions after shape()
    uint32_t sx, sy;        // sample scale
    uint32_t bpb, bw, bh;   // bytes per block, block width and height
    unsigned tileH, tileD;  // base block height / depth (log2 GOBs)
    unsigned w_align;       // sparse tile width alignment in GOBs (1 when not sparse)
    uint64_t layer_size;    // bytes per layer (whole texture when not layered)
} nvn_texbase;
// Resolves the base geometry once. 1 for block-linear textures, 0 for unknown formats, BUFFER or LINEAR layouts.
int nvn_tex_base_geom(const nvn_texdesc *d, nvn_texbase *b);
// Per-level geometry from a resolved base: level byte offset, width in 64-byte GOB columns, and block height/depth of the level.
uint64_t nvn_tex_base_level_offset(const nvn_texbase *b, unsigned level);
uint32_t nvn_tex_base_level_gobs_x(const nvn_texbase *b, unsigned level);
void nvn_tex_base_level_tiles(const nvn_texbase *b, unsigned level, unsigned *tileH, unsigned *tileD);
// Block height / block depth actually used by level `level` (log2 of the GOB count): the per-level block height shrinks with that level's row count (block rows), and deswizzling uses it level by level
void nvn_tex_level_tiles(const nvn_texdesc *d, unsigned level, unsigned *tileH, unsigned *tileD);
// Width of level `level` in 64-byte GOB columns (including sparse tile width alignment outside the mip tail); 0 if not block-linear.
uint32_t nvn_tex_level_gobs_x(const nvn_texdesc *d, unsigned level);

/* LINEAR_RENDER_TARGET (0x40) uses pitch storage even without LINEAR (0x10).
   TOTK's CPU-loaded water height/mask textures use that flag alone. */
static inline int nvn_tex_is_linear(const nvn_texdesc *d) { return (d->flags & 0x50) != 0; }
static inline uint32_t nvn_tex_linear_stride(const nvn_texdesc *d) {
    if (d->stride) return d->stride;
    int bw, bh; int bpb = nvn_fmt_bpb(d->format, &bw, &bh);
    uint32_t align = (d->flags & 0x40) ? 128 : 32;
    return (((d->width + bw - 1) / bw) * bpb + align - 1) & ~(align - 1);
}
