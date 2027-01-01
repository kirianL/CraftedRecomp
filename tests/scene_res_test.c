// Standalone regression tests for P1 scene view tracking (runtime/vk_scene.c) and resolution scaling
// (runtime/gfx_res.c): Docked vs Handheld behavior, SceneCapture2D interference, orthographic and tiny preview passes,
// dynamic-resolution 10% views, resolution switches across frames, and borderless <=4 GiB VRAM capping.
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cfg.h"
#include "game_profile.h"
#include "gfx.h"
#include "gfx_wsys.h"
#include "host.h"
#include "ov.h"
#include "platform/platform.h"
#include "vk.h"
#include "vk_dlss.h"
#include "vk_fsr3.h"

// ---- configurable harness state
unsigned rt_trace = 0;
static int g_handheld = 0;
static int g_client_w = 1920, g_client_h = 1080;
static int g_cfg_w = 1920, g_cfg_h = 1080;
static int g_win_mode = WINDOW_MODE_WINDOWED;
static int g_scene_scale_pct = 100;
static int g_from_env_render_scale = 0;
static uint64_t g_vram_used = 1024ull << 20;
static uint64_t g_vram_budget = 8192ull << 20;
static float g_last_rs_out = 0.0f, g_last_rs_scene = 0.0f;
static int g_last_dof_scale = -1;
static int g_rs_calls = 0;
static uint64_t g_now_ns = 1000000000ull;

static int near_f(float a, float b) { return fabsf(a - b) < 1e-4f; }

// ---- platform / host / cfg / ov / ws / texture stubs
void rt_log(const char *fmt, ...) {
    (void)fmt;
}
void plat_mutex_lock(PlatMutex *m) { (void)m; }
void plat_mutex_unlock(PlatMutex *m) { (void)m; }
uint64_t plat_now_ns(void) { return g_now_ns; }
uint64_t kern_now_ns(void) { return g_now_ns; }

int ov_handheld(void) { return g_handheld; }

const char *cfg_value(const char *name) {
    if (!strcmp(name, "CRAFTED_UPSCALER")) return "fsr";
    if (!strcmp(name, "CRAFTED_RENDER_SCALE")) return "100";
    if (!strcmp(name, "CRAFTED_GAME_ASPECT")) return "16:9";
    if (!strcmp(name, "CRAFTED_ASPECT")) return "fit";
    return "";
}
const char *cfg_start_value(const char *name) { return cfg_value(name); }
const char *cfg_get(const char *name) {
    if (!strcmp(name, "CRAFTED_VRAM_SCALE_CAP")) return "auto";
    return NULL;
}
int cfg_int(const char *name) {
    if (!strcmp(name, "CRAFTED_FSR_SHARPNESS")) return 80;
    if (!strcmp(name, "CRAFTED_CAMERA_WIDTH")) return 100;
    return 0;
}
int cfg_bool(const char *name) {
    (void)name;
    return 0;
}
int cfg_from_env(const char *name) {
    if (!strcmp(name, "CRAFTED_RENDER_SCALE")) return g_from_env_render_scale;
    return 0;
}
int cfg_scene_scale(void) { return g_scene_scale_pct; }
int cfg_dof(void) { return CFG_DOF_OFF; }

void wsys_client_size(int *w, int *h) {
    if (w) *w = g_client_w;
    if (h) *h = g_client_h;
}
void gfx_cfg_window_size(int *w, int *h) {
    if (w) *w = g_cfg_w;
    if (h) *h = g_cfg_h;
}
int gfx_cfg_window_mode(void) { return g_win_mode; }
double gfx_window_refresh_hz(void) { return 60.0; }
double frame_limit_hz(void) { return 60.0; }
int game_native_hz(void) { return 60; }

void perf_gpu_timing_force(int on) { (void)on; }
uint64_t perf_gpu_busy_take(void) { return 0; }

int vk_mem_vram(uint64_t *used, uint64_t *budget, int *exact) {
    if (used) *used = g_vram_used;
    if (budget) *budget = g_vram_budget;
    if (exact) *exact = 1;
    return 1;
}
void vk_texture_set_render_scale(float out, float scene) {
    g_last_rs_out = out;
    g_last_rs_scene = scene;
    g_rs_calls++;
}
void vk_texture_set_dof_scale(int on) { g_last_dof_scale = on; }
uint64_t vk_texture_released_bytes(void) { return 0; }

// ---- Vulkan / VMA / temporal upscaler stubs referenced by vk_scene.c
VkCtx *vk_ctx(void) { return NULL; }
void vk_oom_release(void) {}
void vk_completion_add(uint64_t value, void (*fn)(void *arg), void *arg) {
    (void)value;
    if (fn) fn(arg);
}
void vk_queue_lock(void) {}
void vk_queue_unlock(void) {}

int fsr3_dispatch(VkCommandBuffer cb, const Fsr3Frame *f) { (void)cb; (void)f; return 0; }
int fsr3_failed(void) { return 0; }
void fsr3_release(void) {}
int dlss_dispatch(VkCommandBuffer cb, const Fsr3Frame *f) { (void)cb; (void)f; return 0; }
int dlss_failed(void) { return 0; }
void dlss_release(void) {}

VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetDeviceProcAddr(VkDevice device, const char *pName) {
    (void)device; (void)pName; return NULL;
}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateDescriptorSetLayout(
    VkDevice device, const VkDescriptorSetLayoutCreateInfo *pCreateInfo,
    const VkAllocationCallbacks *pAllocator, VkDescriptorSetLayout *pSetLayout) {
    (void)device; (void)pCreateInfo; (void)pAllocator; (void)pSetLayout;
    return VK_ERROR_INITIALIZATION_FAILED;
}
VKAPI_ATTR void VKAPI_CALL vkDestroyDescriptorSetLayout(
    VkDevice device, VkDescriptorSetLayout descriptorSetLayout, const VkAllocationCallbacks *pAllocator) {
    (void)device; (void)descriptorSetLayout; (void)pAllocator;
}
VKAPI_ATTR VkResult VKAPI_CALL vkCreatePipelineLayout(
    VkDevice device, const VkPipelineLayoutCreateInfo *pCreateInfo,
    const VkAllocationCallbacks *pAllocator, VkPipelineLayout *pPipelineLayout) {
    (void)device; (void)pCreateInfo; (void)pAllocator; (void)pPipelineLayout;
    return VK_ERROR_INITIALIZATION_FAILED;
}
VKAPI_ATTR void VKAPI_CALL vkDestroyPipelineLayout(
    VkDevice device, VkPipelineLayout pipelineLayout, const VkAllocationCallbacks *pAllocator) {
    (void)device; (void)pipelineLayout; (void)pAllocator;
}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateSampler(
    VkDevice device, const VkSamplerCreateInfo *pCreateInfo,
    const VkAllocationCallbacks *pAllocator, VkSampler *pSampler) {
    (void)device; (void)pCreateInfo; (void)pAllocator; (void)pSampler;
    return VK_ERROR_INITIALIZATION_FAILED;
}
VKAPI_ATTR void VKAPI_CALL vkDestroySampler(
    VkDevice device, VkSampler sampler, const VkAllocationCallbacks *pAllocator) {
    (void)device; (void)sampler; (void)pAllocator;
}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateShaderModule(
    VkDevice device, const VkShaderModuleCreateInfo *pCreateInfo,
    const VkAllocationCallbacks *pAllocator, VkShaderModule *pShaderModule) {
    (void)device; (void)pCreateInfo; (void)pAllocator; (void)pShaderModule;
    return VK_ERROR_INITIALIZATION_FAILED;
}
VKAPI_ATTR void VKAPI_CALL vkDestroyShaderModule(
    VkDevice device, VkShaderModule shaderModule, const VkAllocationCallbacks *pAllocator) {
    (void)device; (void)shaderModule; (void)pAllocator;
}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateComputePipelines(
    VkDevice device, VkPipelineCache pipelineCache, uint32_t createInfoCount,
    const VkComputePipelineCreateInfo *pCreateInfos, const VkAllocationCallbacks *pAllocator,
    VkPipeline *pPipelines) {
    (void)device; (void)pipelineCache; (void)createInfoCount; (void)pCreateInfos; (void)pAllocator; (void)pPipelines;
    return VK_ERROR_INITIALIZATION_FAILED;
}
VKAPI_ATTR void VKAPI_CALL vkDestroyPipeline(
    VkDevice device, VkPipeline pipeline, const VkAllocationCallbacks *pAllocator) {
    (void)device; (void)pipeline; (void)pAllocator;
}
VKAPI_ATTR VkResult VKAPI_CALL vkCreateImageView(
    VkDevice device, const VkImageViewCreateInfo *pCreateInfo,
    const VkAllocationCallbacks *pAllocator, VkImageView *pView) {
    (void)device; (void)pCreateInfo; (void)pAllocator; (void)pView;
    return VK_ERROR_INITIALIZATION_FAILED;
}
VKAPI_ATTR void VKAPI_CALL vkDestroyImageView(
    VkDevice device, VkImageView imageView, const VkAllocationCallbacks *pAllocator) {
    (void)device; (void)imageView; (void)pAllocator;
}
VKAPI_ATTR void VKAPI_CALL vkGetDeviceImageMemoryRequirements(
    VkDevice device, const VkDeviceImageMemoryRequirements *pInfo, VkMemoryRequirements2 *pMemoryRequirements) {
    (void)device; (void)pInfo; (void)pMemoryRequirements;
}
VKAPI_ATTR void VKAPI_CALL vkCmdPipelineBarrier2(VkCommandBuffer cb, const VkDependencyInfo *pDependencyInfo) {
    (void)cb; (void)pDependencyInfo;
}
VKAPI_ATTR void VKAPI_CALL vkCmdBindPipeline(VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p) {
    (void)cb; (void)bp; (void)p;
}
VKAPI_ATTR void VKAPI_CALL vkCmdPushConstants(
    VkCommandBuffer cb, VkPipelineLayout layout, VkShaderStageFlags stageFlags,
    uint32_t offset, uint32_t size, const void *pValues) {
    (void)cb; (void)layout; (void)stageFlags; (void)offset; (void)size; (void)pValues;
}
VKAPI_ATTR void VKAPI_CALL vkCmdDispatch(VkCommandBuffer cb, uint32_t x, uint32_t y, uint32_t z) {
    (void)cb; (void)x; (void)y; (void)z;
}
VKAPI_ATTR void VKAPI_CALL vkCmdBlitImage(
    VkCommandBuffer cb, VkImage src, VkImageLayout srcLayout, VkImage dst, VkImageLayout dstLayout,
    uint32_t regionCount, const VkImageBlit *pRegions, VkFilter filter) {
    (void)cb; (void)src; (void)srcLayout; (void)dst; (void)dstLayout;
    (void)regionCount; (void)pRegions; (void)filter;
}
VkResult vmaCreateImage(
    VmaAllocator allocator, const VkImageCreateInfo *pImageCreateInfo,
    const VmaAllocationCreateInfo *pAllocationCreateInfo, VkImage *pImage,
    VmaAllocation *pAllocation, VmaAllocationInfo *pAllocationInfo) {
    (void)allocator; (void)pImageCreateInfo; (void)pAllocationCreateInfo;
    (void)pImage; (void)pAllocation; (void)pAllocationInfo;
    return VK_ERROR_OUT_OF_DEVICE_MEMORY;
}
void vmaDestroyImage(VmaAllocator allocator, VkImage image, VmaAllocation allocation) {
    (void)allocator; (void)image; (void)allocation;
}
void vmaGetAllocationInfo(VmaAllocator allocator, VmaAllocation allocation, VmaAllocationInfo *pAllocationInfo) {
    (void)allocator; (void)allocation;
    if (pAllocationInfo) memset(pAllocationInfo, 0, sizeof *pAllocationInfo);
}

static void reset_scene(void) {
    vk_scene_frame_end();
    // Advance two clean frames with no views recorded? Keep direct bucket tests isolated by overwriting per frame.
}

static void test_flower_minigame_capture_and_main(void) {
    float w = 0, h = 0;

    // 1a. SceneCapture2D 1280x720 in 1584x892 followed by Docked 1268x716 main scene -> latest perspective wins.
    vk_scene_note_view_for(1280.0f, 720.0f, 1584, 892, 1);
    vk_scene_note_view_for(1268.0f, 716.0f, 1584, 892, 1);
    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 1);
    assert(near_f(w, 1268.0f) && near_f(h, 716.0f));

    // 1b. SceneCapture2D 1280x720 in 1584x892 followed by full 1584x892 main scene -> must NOT stay stuck at 1280x720.
    vk_scene_frame_end();
    vk_scene_note_view_for(1280.0f, 720.0f, 1584, 892, 1);
    vk_scene_note_view_for(1584.0f, 892.0f, 1584, 892, 1);
    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 1);
    assert(near_f(w, 1584.0f) && near_f(h, 892.0f));

    // 1c. Separate 1280x720 depth buffer capture (e.g. MinigameCount / R_ItemPerformance) must not affect 1584x892.
    vk_scene_frame_end();
    vk_scene_note_view_for(1268.0f, 716.0f, 1584, 892, 1);
    vk_scene_note_view_for(1280.0f, 720.0f, 1280, 720, 1);
    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 1);
    assert(near_f(w, 1268.0f) && near_f(h, 716.0f));
    assert(vk_scene_view_rect_for(1280, 720, &w, &h) == 1);
    assert(near_f(w, 1280.0f) && near_f(h, 720.0f));
    assert(vk_scene_view_rect(&w, &h) == 1);
    assert(near_f(w, 1268.0f) && near_f(h, 716.0f));
}

static void test_dof_ortho_and_preview_isolation(void) {
    float w = 0, h = 0;
    vk_scene_frame_end();

    vk_scene_note_view_for(1268.0f, 716.0f, 1584, 892, 1);
    vk_scene_note_view_for(634.0f, 358.0f, 792, 446, 1);    // half-size DoF pass
    vk_scene_note_view_for(1584.0f, 892.0f, 1584, 892, 0);  // ortho pass must not clobber perspective
    vk_scene_note_view_for(256.0f, 73.0f, 256, 73, 1);      // tiny 32:9 preview RT must be rejected

    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 1);
    assert(near_f(w, 1268.0f) && near_f(h, 716.0f));
    assert(vk_scene_view_rect_for(792, 446, &w, &h) == 1);
    assert(near_f(w, 634.0f) && near_f(h, 358.0f));
    assert(vk_scene_view_rect_for(256, 73, &w, &h) == 0);
}

static void test_pause_dynres_handheld_and_docked(void) {
    float w = 0, h = 0;

    // Handheld gameplay -> Pause 10% dynamic res (85x48 inside 1584x892) -> resume gameplay.
    vk_scene_frame_end();
    vk_scene_note_view_for(852.0f, 480.0f, 1584, 892, 1);
    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 1);
    assert(near_f(w, 852.0f) && near_f(h, 480.0f));

    vk_scene_frame_end();
    vk_scene_note_view_for(85.0f, 48.0f, 1584, 892, 1);
    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 1);
    assert(near_f(w, 85.0f) && near_f(h, 48.0f));   // exact low-res view (NOT stale 852x480)

    vk_scene_frame_end();
    vk_scene_note_view_for(852.0f, 480.0f, 1584, 892, 1);
    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 1);
    assert(near_f(w, 852.0f) && near_f(h, 480.0f));

    // Docked gameplay -> Pause 10% dynamic res (127x72 inside 1584x892) -> resume gameplay.
    vk_scene_frame_end();
    vk_scene_note_view_for(1268.0f, 716.0f, 1584, 892, 1);
    vk_scene_frame_end();
    vk_scene_note_view_for(127.0f, 72.0f, 1584, 892, 1);
    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 1);
    assert(near_f(w, 127.0f) && near_f(h, 72.0f));   // exact low-res view (NOT stale 1268x716)

    vk_scene_frame_end();
    vk_scene_note_view_for(1268.0f, 716.0f, 1584, 892, 1);
    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 1);
    assert(near_f(w, 1268.0f) && near_f(h, 716.0f));
}

static void test_resolution_switch_and_rounding(void) {
    float w = 0, h = 0;

    // Boot 1280x720 -> frame end -> querying 1584x892 must return 0 (never return the 1280x720 view).
    vk_scene_frame_end();
    vk_scene_note_view_for(848.0f, 476.0f, 1280, 720, 1);
    vk_scene_frame_end();
    assert(vk_scene_view_rect_for(1584, 892, &w, &h) == 0);
    assert(vk_scene_view_rect_for(1280, 720, &w, &h) == 1);
    assert(near_f(w, 848.0f) && near_f(h, 476.0f));
    // +/-1 fractional scaling rounding tolerance matches the same buffer bucket.
    assert(vk_scene_view_rect_for(1281, 720, &w, &h) == 1);
    assert(near_f(w, 848.0f) && near_f(h, 476.0f));
}

static void test_gfx_res_handheld_matches_docked(void) {
    g_scene_scale_pct = 100;
    g_from_env_render_scale = 0;
    g_win_mode = WINDOW_MODE_WINDOWED;
    g_vram_budget = 8192ull << 20;

    // 1920x1080 window: Docked and Handheld both keep out == 1.0 and scene == CRAFTED_SCENE_BASE.
    g_client_w = g_cfg_w = 1920;
    g_client_h = g_cfg_h = 1080;
    g_handheld = 0;
    gfx_res_apply();
    assert(near_f(g_last_rs_out, 1.0f));
    assert(near_f(g_last_rs_scene, CRAFTED_SCENE_BASE));
    assert(g_last_dof_scale == 0);

    g_handheld = 1;
    gfx_res_apply();
    assert(near_f(g_last_rs_out, 1.0f));
    assert(near_f(g_last_rs_scene, CRAFTED_SCENE_BASE));

    // 1280x720 window: Docked and Handheld both keep out == 720 / 1080.
    g_client_w = g_cfg_w = 1280;
    g_client_h = g_cfg_h = 720;
    g_handheld = 0;
    gfx_res_apply();
    float docked_out = g_last_rs_out, docked_scene = g_last_rs_scene;
    assert(near_f(docked_out, 720.0f / 1080.0f));
    assert(near_f(docked_scene, CRAFTED_SCENE_BASE));

    g_handheld = 1;
    gfx_res_apply();
    assert(near_f(g_last_rs_out, docked_out));
    assert(near_f(g_last_rs_scene, docked_scene));

    // Borderless 1920x1080 on <=4 GiB VRAM with cfg 1280x720: Docked and Handheld produce identical capped scene scale.
    g_win_mode = WINDOW_MODE_BORDERLESS;
    g_vram_budget = 3584ull << 20;
    g_client_w = 1920;
    g_client_h = 1080;
    g_cfg_w = 1280;
    g_cfg_h = 720;
    g_handheld = 0;
    gfx_res_apply();
    float cap_docked_out = g_last_rs_out, cap_docked_scene = g_last_rs_scene;
    float expect_cap = (720.0f / 1080.0f) * CRAFTED_SCENE_BASE;
    assert(near_f(cap_docked_out, 1.0f));
    assert(near_f(cap_docked_scene, expect_cap));

    g_handheld = 1;
    gfx_res_apply();
    assert(near_f(g_last_rs_out, cap_docked_out));
    assert(near_f(g_last_rs_scene, cap_docked_scene));
    assert(g_rs_calls >= 6);
}

int main(void) {
    reset_scene();
    test_flower_minigame_capture_and_main();
    test_dof_ortho_and_preview_isolation();
    test_pause_dynres_handheld_and_docked();
    test_resolution_switch_and_rounding();
    test_gfx_res_handheld_matches_docked();
    puts("scene_res_test: passed (5 groups)");
    return 0;
}
