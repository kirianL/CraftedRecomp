// Prebuilt indexed shader pack (<profile>/shader-cache/shader-prebuilt.pack):
// TKSPB001 (v1): sorted (code_hash, stage) index over zlib-compressed shader answers plus SPIR-V and reflection.
// TKSPB002 (v2): sorted (code_hash, stage, input_id) index supporting multiple answer variants per shader bytecode,
// plus explicit host capability flags (float64, subgroup[3], gather_bias, zero_locals).
// The pack is only trusted when its header matches the active translator and host options and, on every
// lookup, when the translated answers agree byte for byte with the live answers under the pack's .use mask.
#pragma once
#include <stdint.h>

#define SHADER_PREBUILT_MAGIC "TKSPB001"
#define SHADER_PREBUILT_VERSION 1u
#define SHADER_PREBUILT_HEADER_SIZE 88u
#define SHADER_PREBUILT_ENTRY_SIZE 64u

#define SHADER_PREBUILT_V2_MAGIC "TKSPB002"
#define SHADER_PREBUILT_V2_VERSION 2u
#define SHADER_PREBUILT_V2_ENTRY_SIZE 96u

#define SHADER_PREBUILT_FLAG_REDUCED     (1u << 0)
#define SHADER_PREBUILT_FLAG_SOFTFLOAT64 (1u << 1)
#define SHADER_PREBUILT_FLAG_ZERO_LOCALS (1u << 2)
#define SHADER_PREBUILT_FLAG_HOST_EXT    (1u << 3)
#define SHADER_PREBUILT_V1_FLAGS_MASK    0xff01u
#define SHADER_PREBUILT_V2_FLAGS_MASK    0xffff0fu

// Header (88 bytes, little-endian): magic[8], version u32, count u32, flags u32, reserved u32, xlate_id[64]
// (ASCII hex of the translator .id, NUL padded).
// - flags: bit 0 reduced, bit 1 softfloat64 (v2), bit 2 zero_locals (v2), bit 3 host_ext (v2),
//          bits 8..15 sbuf_align, bits 16..23 gather_bias (v2).
// - reserved: 0 for v1; for v2 (when host_ext set): sg_vs | (sg_fs << 8) | (sg_cs << 16), 0 byte = default 32.
// Index:
// - v1 (64 bytes, sorted by (code_hash, stage)): code_hash[32], stage u32, payload_flags u32 (1 = zlib),
//   offset u64, comp_size u32, raw_size u32, spv_size u32, res_size u32.
// - v2 (96 bytes, sorted by (code_hash, stage, input_id)): code_hash[32], input_id[32], stage u32,
//   payload_flags u32 (1 = zlib), offset u64, comp_size u32, raw_size u32, spv_size u32, res_size u32.
// Entry data decompresses to:
// u32 answers_size, u32 use_size, GfxShaderAnswers, 20-byte .use record, SPIR-V words, reflection JSON.

// Counters for the shader summary: prebuilt hits, entries whose answers differed under .use, on-demand translations,
// and entries loaded from the index (0 when no usable pack is loaded).
void gfx_shader_prebuilt_stats(uint64_t *hits, uint64_t *mismatches, uint64_t *translations, uint64_t *entries);
