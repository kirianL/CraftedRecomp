// Prebuilt indexed shader pack (<profile>/shader-cache/shader-prebuilt.pack):
// a sorted (code_hash, stage) index over zlib-compressed shader answers plus SPIR-V and reflection.
// The pack is only trusted when its header matches the active translator and host options and, on every
// lookup, when the translated answers agree byte for byte with the live answers under the pack's .use mask.
#pragma once
#include <stdint.h>

#define SHADER_PREBUILT_MAGIC "TKSPB001"
#define SHADER_PREBUILT_VERSION 1u
#define SHADER_PREBUILT_HEADER_SIZE 88u
#define SHADER_PREBUILT_ENTRY_SIZE 64u
// Header (little-endian): magic[8], version u32, count u32, flags u32 (bit 0 reduced, bits 8..15 sbuf_align),
// reserved u32, xlate_id[64] (ASCII hex of the translator .id, NUL padded). Index: sorted by (code_hash, stage),
// 64 bytes an entry: code_hash[32], stage u32, payload_flags u32 (1 = zlib), offset u64, comp_size u32, raw_size u32,
// spv_size u32, res_size u32. Entry data decompresses to:
// u32 answers_size, u32 use_size, GfxShaderAnswers, 20-byte .use record, SPIR-V words, reflection JSON.

// Counters for the shader summary: prebuilt hits, entries whose answers differed under .use, on-demand translations,
// and entries loaded from the index (0 when no usable pack is loaded).
void gfx_shader_prebuilt_stats(uint64_t *hits, uint64_t *mismatches, uint64_t *translations, uint64_t *entries);
