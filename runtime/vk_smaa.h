// SMAA 1x in the replay's command stream, over the tonemapped 3D picture before any upscaler and before the
// UI/HUD (vk_exec_draw.c upscale_draw). The three compute passes (edge detection, blending weights with the
// upstream AreaTex/SearchTex lookup tables, neighborhood blending) are ported from iryoku/smaa
// (https://github.com/iryoku/smaa, commit 71c806a838bdd7d517df19192a20f0c61b3ca29d, MIT; see
// THIRD_PARTY/smaa/LICENSE.txt) and live in runtime/shaders/smaa_edge.comp, smaa_weights.comp and
// smaa_neighborhood.comp (compiled to runtime/smaa_*_spv.h by tools/build_shaders.py).
#pragma once
#include <stdint.h>
#include <vulkan/vulkan.h>

// The antialiased picture vk_smaa_apply produced: an RGBA8 image of the source's full extent (same size as the
// game's 3D buffer, so the temporal upscalers keep seeing the geometry they expect), its view and format, and
// the extent w x h in texels of the antialiased picture at its top-left corner.
typedef struct {
    VkImage image;
    VkImageView view;
    VkFormat format;
    uint32_t w, h;
} VkSmaaOut;

// 1 when CRAFTED_AA asks for SMAA (cfg.h cfg_aa_canonical: "smaa", "on" or "1"). "fxaa" (default), "off" / "0" and
// unrecognised values leave SMAA off; the native AA and the game's own post process handle those modes.
int vk_smaa_on(void);

// Records the three SMAA 1x compute passes into cb (outside a render pass) over the picture rect {x, y, w, h} of
// src (its extent sw x sh, sampled through src_view; x and y must be 0). The antialiased picture is written to an
// RGBA8 image and returned in out: same sw x sh extent, its first out->w x out->h texels hold the picture. src is
// only read. fence is the submission being recorded (images of an old size are freed once it completes).
// Returns 1 on success, 0 when SMAA is unavailable (allocation or pipeline creation failed; logged once).
int vk_smaa_apply(VkCommandBuffer cb, uint64_t fence, VkImage src, VkImageView src_view, VkFormat src_format,
                  uint32_t sw, uint32_t sh, const float rect[4], VkSmaaOut *out);

// Scales the antialiased picture of smaa (its smaa->w x smaa->h texels at the top-left) into dst at the rectangle
// out {x, y, w, h} with bilinear filtering, then makes it and the source writes visible to everything after it.
// For the game's own upscale draw and as the fallback when a replacement upscaler declines a frame. 0 when there
// is nothing to blit.
int vk_smaa_blit(VkCommandBuffer cb, VkImage dst, const int out[4], const VkSmaaOut *smaa);

// Before the device goes (vk_device.c destroy_all): frees the pipelines, samplers, lookup and intermediate images.
void vk_smaa_release(void);
