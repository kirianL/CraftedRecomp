// Runtime button-glyph replacement for the game's Slate font atlas (runtime/vk_glyphs.c).
//
// The game draws its Switch button icons (face buttons, Plus/Minus, ...) as glyphs of the UI font
// NintendoExt003, rasterized by the engine into one 1024x1024 R8 font atlas texture in a mirrored pool. The engine
// updates that atlas with buffer->texture copies from a guest staging buffer; vk_texture.c intercepts those copies
// and recognizes the native icon cells by content probes. This module overwrites only those cells, in the linear
// copy of the atlas, with the clean-room icons of the active style (tools/build_glyphs.py generates
// runtime/vk_glyphs_data.h and runtime/assets/glyphs/). The game's storage is never modified, and style SWITCH
// leaves the native atlas and its copy path untouched.
#pragma once
#include <stdint.h>

// Style value of the dedicated Legion Go glyph row (vk_glyph_masks row 5: xbox, dualsense, switch, steamdeck,
// generic, legiongo). It is the next INPUT_GLYPH_* value after INPUT_GLYPH_GENERIC; vk_glyphs_style() returns it
// for CRAFTED_GLYPHS=legiongo (aliases legion, legiongo2, lenovo) and for AUTO with an INPUT_PAD_KIND_LEGIONGO pad,
// so the set works whether or not runtime/input.h carries its own INPUT_GLYPH_LEGIONGO enumerator.
#define VK_GLYPH_STYLE_LEGIONGO 6

// Effective glyph style (INPUT_GLYPH_* from input.h, or VK_GLYPH_STYLE_LEGIONGO), never AUTO; safe from any thread.
int vk_glyphs_style(void);

// Linear (CPU-deswizzled) level 0 of the font atlas, edited in place for the effective style: every recognized
// native button-glyph cell rectangle is replaced by the clean-room icon for its action, all other pixels are left
// untouched. width, height and pitch are in pixels/bytes of the R8 atlas (pitch >= width). Returns the number of
// cells replaced; *changed (may be NULL) is set to 1 when any pixel was written. No-op for style SWITCH.
int vk_glyphs_apply_linear(uint8_t *linear, uint32_t width, uint32_t height, uint32_t pitch, int *changed);

// One-line log helpers (rate-limited): a style change that re-uploaded already tracked atlases, and none needed.
void vk_glyphs_log_refresh(int style, int atlases);
