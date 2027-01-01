// A temporal upscaler in place of the game's upscale of its 3D picture: AMD FSR 3.1 (CRAFTED_UPSCALER=fsr3) or NVIDIA
// DLSS (dlss). What they need from the game's frame, which has no temporal anti-aliasing of its own; both take the same
// inputs.
//
// The frame, as measured in the field (CRAFTED_PASS_PROBE, 1600x900 docked): a depth pre-pass into the scene depth
// (D32F, the size of the 3D picture), shadow maps (D16, 2:1), a screen-space shadow mask, the forward-lit scene and the
// translucents with the scene depth, a half-size depth of field pass with a half-size depth, then the bloom, the
// tonemap, an FXAA-like pass and one more full-screen pass into the 3D picture, which one bilinear draw scales into the
// window image before the HUD (vk_exec_draw.c upscale_draw). So:
//
// - Jitter: draws with more than four vertices into a pass whose 32-bit depth target has the picture's shape at its
//   size or half of it get their viewport moved by a sub-pixel Halton(2,3) offset (scaled to the target), which shifts
//   what they rasterise as a jittered projection would. Full-screen passes (three or four vertices, which read the
//   depth by position) and the shadow maps stay put. A frame is jittered only when the frame before it was upscaled
//   here, so the jitter never reaches the screen unresolved for more than the one frame the scene stops in.
// - Camera: UE4's View uniform buffer (FViewUniformShaderParameters, 4704 bytes in this build) is bound to the scene's
//   draws; its WorldToClip (offset 64) and ViewToClip (offset 448) are taken at the first draw into the scene depth.
//   Last frame's WorldToClip times the inverse of this frame's takes each pixel back into last frame's window.
// - Motion vectors: a compute pass (shaders/scene_mv.comp) reprojects the scene depth with that matrix. Moving objects
//   carry the camera's motion only.
// - FSR 3.1 (vk_fsr3.cpp) or DLSS (vk_dlss.c) reads the picture, the depth and the motion vectors and writes an RGBA16F
//   image of the draw's viewport size, which a blit puts into the window image in place of the game's draw.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "game_profile.h"
#include "host.h"
#include "platform/platform.h"
#include "scene_mv_spv.h"
#include "vk.h"
#include "vk_dlss.h"
#include "vk_fsr3.h"
#include "vk_rec.h"

// FViewUniformShaderParameters of Yoshi's Crafted World (UE4 4.18.3): 2848 bytes, WorldToClip at float 16,
// ViewToClip at float 96 (ClipToView at 112), ViewSizeAndInvSize at float 472.
#define VIEW_UB_SIZE CRAFTED_VIEW_UB_SIZE
#define VIEW_WORLD_TO_CLIP CRAFTED_VIEW_WORLD_TO_CLIP
#define VIEW_VIEW_TO_CLIP CRAFTED_VIEW_VIEW_TO_CLIP

uint32_t vk_scene_view_ub_size(void) { return CRAFTED_VIEW_UB_SIZE; }
_Static_assert(CRAFTED_VIEW_WORLD_TO_CLIP + 16 <= VK_SCENE_VIEW_UB_FLOATS &&
                 CRAFTED_VIEW_VIEW_TO_CLIP + 16 <= VK_SCENE_VIEW_UB_FLOATS,
                 "the WorldToClip and ViewToClip matrices must fit in the floats vk_scene_view reads");
_Static_assert((CRAFTED_VIEW_WORLD_TO_CLIP + 16) * 4 <= CRAFTED_VIEW_UB_SIZE &&
                 (CRAFTED_VIEW_VIEW_TO_CLIP + 16) * 4 <= CRAFTED_VIEW_UB_SIZE,
                 "the WorldToClip and ViewToClip matrices must lie inside the view uniform buffer");

typedef struct {
    VkImage img;
    VmaAllocation alloc;
    VkImageView view;
    uint32_t w, h;
    uint64_t bytes;
} Img;

typedef struct {   // what an old size's images free once the submission that last used them is done
    Img a, b;
    VkImageView depth_view;
} Old;

#define SCENE_VIEWS 4
typedef struct {
    uint32_t bw, bh;   // depth/scene buffer guest dimensions (0: untagged legacy)
    float vw, vh;      // ViewSizeAndInvSize in guest texels
    int persp;         // 1: perspective ViewToClip, 0: orthographic fallback
} SceneViewEnt;

static PlatMutex lock = PLAT_MUTEX_INIT;
static struct {
    // The frame being replayed. The replay calls vk_scene_frame_end at each present, in order.
    uint64_t frame;
    int jitter;             // this frame is jittered: the last one was upscaled here
    float jx, jy;           // its jitter, scene pixels (x right, y down)
    uint32_t sw, sh;        // the scene's images (the picture's and the depth's extent, host texels): last upscale's
    SceneViewEnt views[SCENE_VIEWS], last_views[SCENE_VIEWS];   // 3D view size per guest buffer, see vk_scene_note_view_for
    int nviews, nlast_views;
    int upscaled;           // this frame was upscaled here
    int seen;               // the camera and depth of this frame were taken
    VkImage depth;
    VkFormat depth_format;
    uint32_t dw, dh;
    double w2c[16], prev_w2c[16];   // UE4 row-vector matrices (row-major)
    float v2c[16];
    int prev_ok;            // prev_w2c is last frame's (it was upscaled here)
    uint64_t last_ns;
    uint32_t last_w, last_h, last_ow, last_oh;
    int last_engine;        // the engine of the last upscale: another one starts a new history
    uint32_t phase;         // jitter sequence index
    uint64_t done, missed;  // frames upscaled; upscales that found no camera

    // Vulkan objects
    int tried, ok;
    PFN_vkCmdPushDescriptorSetKHR push;
    VkDescriptorSetLayout dsl;
    VkPipelineLayout layout;
    VkPipeline mv;
    VkSampler sampler;
    Img mvimg, out;
    VkImage depth_view_img;
    VkImageView depth_view;
    int logged;
    int fail_logged;
} S;

static volatile int64_t scene_live_bytes, scene_peak_bytes, scene_live_imgs;

static void img_added(uint64_t bytes) {
    __atomic_add_fetch(&scene_live_bytes, (int64_t)bytes, __ATOMIC_RELAXED);
    __atomic_add_fetch(&scene_live_imgs, 1, __ATOMIC_RELAXED);
    int64_t v = __atomic_load_n(&scene_live_bytes, __ATOMIC_RELAXED);
    int64_t pk = __atomic_load_n(&scene_peak_bytes, __ATOMIC_RELAXED);
    while (v > pk && !__atomic_compare_exchange_n(&scene_peak_bytes, &pk, v, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}
}

static void img_removed(uint64_t bytes) {
    __atomic_sub_fetch(&scene_live_bytes, (int64_t)bytes, __ATOMIC_RELAXED);
    __atomic_sub_fetch(&scene_live_imgs, 1, __ATOMIC_RELAXED);
}

void vk_scene_mem_stats(uint64_t *bytes, uint64_t *peak, uint64_t *images) {
    int64_t b = __atomic_load_n(&scene_live_bytes, __ATOMIC_RELAXED);
    if (bytes) *bytes = b > 0 ? (uint64_t)b : 0;
    if (peak) *peak = (uint64_t)__atomic_load_n(&scene_peak_bytes, __ATOMIC_RELAXED);
    int64_t n = __atomic_load_n(&scene_live_imgs, __ATOMIC_RELAXED);
    if (images) *images = n > 0 ? (uint64_t)n : 0;
}

enum { ENGINE_NONE, ENGINE_FSR3, ENGINE_DLSS };

// The temporal upscaler the setting picks (read at each upscale: the menu switches it live)
static int engine(void) {
    const char *v = cfg_value("CRAFTED_UPSCALER");
    return !strcmp(v, "fsr3") ? ENGINE_FSR3 : !strcmp(v, "dlss") ? ENGINE_DLSS : ENGINE_NONE;
}

static const char *engine_name(int e) { return e == ENGINE_DLSS ? "DLSS" : "FSR 3.1"; }

static int engine_failed(int e) { return e == ENGINE_DLSS ? dlss_failed() : fsr3_failed(); }

int vk_scene_on(void) {
    int e = engine();
    return e != ENGINE_NONE && !engine_failed(e);
}

int vk_scene_failed(void) {
    int e = engine();
    return e != ENGINE_NONE && engine_failed(e);
}

static float halton(uint32_t i, uint32_t b) {
    float f = 1, r = 0;
    for (; i; i /= b) f /= (float)b, r += f * (float)(i % b);
    return r;
}

int vk_scene_jitter(uint32_t *sw, uint32_t *sh, float *jx, float *jy) {
    if (!__atomic_load_n(&S.jitter, __ATOMIC_ACQUIRE)) return 0;
    *sw = S.sw, *sh = S.sh, *jx = S.jx, *jy = S.jy;
    return 1;
}

// CRAFTED_SCENE_PROBE=1: let the replay hand the view uniform buffer to vk_scene_view on any scene draw (logged
// with CRAFTED_TRACE=gfx), to check the view uniform buffer layout of a build even when the upscaler does not run.
int vk_scene_probe(void) {
    static int on = -1;
    if (on < 0) on = getenv("CRAFTED_SCENE_PROBE") != NULL;
    return on;
}

int vk_scene_wants_view(void) {
    if (__atomic_load_n(&S.seen, __ATOMIC_ACQUIRE)) return 0;
    return vk_scene_probe() || __atomic_load_n(&S.jitter, __ATOMIC_ACQUIRE);
}

int vk_scene_view(const float *ub, VkImage depth, VkFormat format, uint32_t w, uint32_t h) {
    // The scene's camera only: a perspective ViewToClip (column 3 of row 2 set, row 3's last 0). UE4 also draws
    // screen-space quads into the scene depth with an orthographic view of the screen.
    const float *v = ub + VIEW_VIEW_TO_CLIP;
    if (!(v[11] > 0.5f && fabsf(v[15]) < 1e-6f && v[0] > 0 && v[5] > 0)) return 0;
    plat_mutex_lock(&lock);
    if (!S.seen) {
        for (int i = 0; i < 16; i++) S.w2c[i] = ub[VIEW_WORLD_TO_CLIP + i], S.v2c[i] = ub[VIEW_VIEW_TO_CLIP + i];
        S.depth = depth, S.depth_format = format, S.dw = w, S.dh = h;
        __atomic_store_n(&S.seen, 1, __ATOMIC_RELEASE);
        if (rt_trace & RT_TRACE_GFX)
            rt_log("vk_scene: camera found in the %u-byte view uniform buffer: ViewToClip[0][0]=%.4f [1][1]=%.4f "
                   "near=%.4f", (unsigned)VIEW_UB_SIZE, S.v2c[0], S.v2c[5], S.v2c[14]);
    }
    plat_mutex_unlock(&lock);
    return 1;
}

static int buf_match(uint32_t a_w, uint32_t a_h, uint32_t b_w, uint32_t b_h) {
    if (!a_w && !a_h && !b_w && !b_h) return 1;
    if (!a_w || !a_h || !b_w || !b_h) return 0;
    int dw = (int)a_w - (int)b_w, dh = (int)a_h - (int)b_h;
    return dw >= -1 && dw <= 1 && dh >= -1 && dh <= 1;
}

// The 3D view's size in the game's texels, noted by scene_draw (vk_exec_draw.c) from ViewSizeAndInvSize of the view
// uniform buffer, tracked per depth/scene buffer guest size so SceneCapture2D passes, DoF buffers, or orthographic
// quads never overwrite the main 3D view rectangle. Within one buffer bucket, the latest perspective pass wins.
void vk_scene_note_view_for(float w, float h, uint32_t buf_w, uint32_t buf_h, int persp) {
    if (!(w >= 64.0f) || !(h >= 36.0f) || !isfinite(w) || !isfinite(h)) return;
    if (buf_w || buf_h) {
        if (buf_w < 400 || buf_h < 200) return;   // ignore preview / thumbnail render targets
        if (w > (float)buf_w + 1.0f || h > (float)buf_h + 1.0f) return;
    } else {
        if (!(w >= 400.0f) || !(h >= 200.0f)) return;   // untagged legacy callers keep the old floor
    }
    double shape = (double)w / (double)h, g = gfx_game_shape();
    if (!(shape >= g * 0.96 && shape <= g * 1.04) && !(shape >= 1.70 && shape <= 1.86)) return;
    int p = persp ? 1 : 0;
    plat_mutex_lock(&lock);
    for (int i = 0; i < S.nviews; i++) {
        if (!buf_match(S.views[i].bw, S.views[i].bh, buf_w, buf_h)) continue;
        if (S.views[i].persp && !p) {
            plat_mutex_unlock(&lock);
            return;
        }
        S.views[i].vw = w;
        S.views[i].vh = h;
        S.views[i].persp = p;
        plat_mutex_unlock(&lock);
        return;
    }
    SceneViewEnt ent = {.bw = buf_w, .bh = buf_h, .vw = w, .vh = h, .persp = p};
    if (S.nviews < SCENE_VIEWS) {
        S.views[S.nviews++] = ent;
    } else {
        int small = 0;
        uint64_t small_area = (uint64_t)S.views[0].bw * S.views[0].bh;
        for (int i = 1; i < SCENE_VIEWS; i++) {
            uint64_t area = (uint64_t)S.views[i].bw * S.views[i].bh;
            if (area < small_area) small = i, small_area = area;
        }
        if ((uint64_t)buf_w * buf_h > small_area) S.views[small] = ent;
    }
    plat_mutex_unlock(&lock);
}

void vk_scene_note_view(float w, float h) { vk_scene_note_view_for(w, h, 0, 0, 1); }

int vk_scene_view_rect_for(uint32_t buf_w, uint32_t buf_h, float *w, float *h) {
    float a = 0, b = 0;
    plat_mutex_lock(&lock);
    for (int pass = 0; pass < 2 && !(a > 0 && b > 0); pass++) {
        const SceneViewEnt *list = pass ? S.last_views : S.views;
        int n = pass ? S.nlast_views : S.nviews;
        for (int i = 0; i < n; i++) {
            if (buf_match(list[i].bw, list[i].bh, buf_w, buf_h)) {
                a = list[i].vw;
                b = list[i].vh;
                break;
            }
        }
    }
    plat_mutex_unlock(&lock);
    if (!(a > 0) || !(b > 0)) return 0;
    if (w) *w = a;
    if (h) *h = b;
    return 1;
}

int vk_scene_view_rect(float *w, float *h) {
    float a = 0, b = 0;
    plat_mutex_lock(&lock);
    const SceneViewEnt *list = S.nviews > 0 ? S.views : S.last_views;
    int n = S.nviews > 0 ? S.nviews : S.nlast_views;
    int best = -1;
    uint64_t best_area = 0;
    for (int i = 0; i < n; i++) {
        uint64_t area = (uint64_t)list[i].bw * list[i].bh;
        if (best < 0 || area > best_area ||
            (area == best_area && list[i].persp >= list[best].persp)) {
            best = i;
            best_area = area;
        }
    }
    if (best >= 0) a = list[best].vw, b = list[best].vh;
    plat_mutex_unlock(&lock);
    if (!(a > 0) || !(b > 0)) return 0;
    if (w) *w = a;
    if (h) *h = b;
    return 1;
}

void vk_scene_frame_end(void) {
    plat_mutex_lock(&lock);
    if (S.nviews > 0) {
        memcpy(S.last_views, S.views, sizeof(S.views[0]) * (size_t)S.nviews);
        S.nlast_views = S.nviews;
        S.nviews = 0;
    }
    int up = S.upscaled && vk_scene_on();
    if (up) memcpy(S.prev_w2c, S.w2c, sizeof S.w2c);
    S.prev_ok = up;
    S.upscaled = 0, S.seen = 0, S.frame++;
    if (up) {
        // FSR 3.1's phase count: 8 times the square of the scale (ffxFsr3UpscalerGetJitterPhaseCount); DLSS asks
        // for at least as many
        float k = S.last_w ? (float)S.last_ow / (float)S.last_w : 1.0f;
        uint32_t n = (uint32_t)ceilf(8.0f * k * k);
        if (n < 8) n = 8;
        S.phase = S.phase % n + 1;
        S.jx = halton(S.phase, 2) - 0.5f, S.jy = halton(S.phase, 3) - 0.5f;
    }
    __atomic_store_n(&S.jitter, up, __ATOMIC_RELEASE);
    plat_mutex_unlock(&lock);
}

// ---------------------------------------------------------------- Vulkan objects

static int init(VkCtx *c) {
    S.tried = 1;
    S.push = (PFN_vkCmdPushDescriptorSetKHR)vkGetDeviceProcAddr(c->device, "vkCmdPushDescriptorSetKHR");
    VkDescriptorSetLayoutBinding b[2] = {
        {.binding = 0, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .descriptorCount = 1,
         .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT},
        {.binding = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, .descriptorCount = 1,
         .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT}};
    VkDescriptorSetLayoutCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                                           .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR,
                                           .bindingCount = 2, .pBindings = b};
    VkPushConstantRange pr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 96};
    VkPipelineLayoutCreateInfo li = {.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1,
                                     .pSetLayouts = &S.dsl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pr};
    VkSamplerCreateInfo si = {.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_NEAREST,
                              .minFilter = VK_FILTER_NEAREST, .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                              .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                              .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                              .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .maxLod = 0};
    VkShaderModuleCreateInfo mi = {.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof scene_mv_spv,
                                   .pCode = scene_mv_spv};
    VkShaderModule m = VK_NULL_HANDLE;
    if (!S.push || vkCreateDescriptorSetLayout(c->device, &dci, NULL, &S.dsl) != VK_SUCCESS ||
        vkCreatePipelineLayout(c->device, &li, NULL, &S.layout) != VK_SUCCESS ||
        vkCreateSampler(c->device, &si, NULL, &S.sampler) != VK_SUCCESS ||
        vkCreateShaderModule(c->device, &mi, NULL, &m) != VK_SUCCESS) {
        rt_log("vk: the temporal upscaler is off: its motion vector pass could not be created");
        return 0;
    }
    VkComputePipelineCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
                                      .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                                                .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = m, .pName = "main"},
                                      .layout = S.layout};
    VkResult r = vkCreateComputePipelines(c->device, VK_NULL_HANDLE, 1, &ci, NULL, &S.mv);
    vkDestroyShaderModule(c->device, m, NULL);
    if (r != VK_SUCCESS) {
        S.mv = VK_NULL_HANDLE;
        rt_log("vk: the temporal upscaler is off: its motion vector pass could not be created");
        return 0;
    }
    return S.ok = 1;
}

static void img_free(VkCtx *c, Img *m) {
    if (m->view) vkDestroyImageView(c->device, m->view, NULL);
    if (m->img) vmaDestroyImage(c->vma, m->img, m->alloc);
    if (m->img) img_removed(m->bytes);
    memset(m, 0, sizeof *m);
}

static void old_free(void *arg) {   // completion thread
    Old *o = arg;
    VkCtx *c = vk_ctx();
    img_free(c, &o->a), img_free(c, &o->b);
    if (o->depth_view) vkDestroyImageView(c->device, o->depth_view, NULL);
    free(o);
}

static int retire(Img *a, Img *b, VkImageView dv, uint64_t fence) {
    Old *o = calloc(1, sizeof *o);
    if (!o) return 0;
    if (a) o->a = *a, memset(a, 0, sizeof *a);
    if (b) o->b = *b, memset(b, 0, sizeof *b);
    o->depth_view = dv;
    vk_completion_add(fence, old_free, o);
    return 1;
}

static int img_make(VkCtx *c, Img *m, VkFormat f, uint32_t w, uint32_t h, VkImageUsageFlags usage) {
    uint32_t most = c->props.limits.maxImageDimension2D;
    if (!w || !h || w > most || h > most || f == VK_FORMAT_UNDEFINED) return 0;
    VkImageCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = f,
                            .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
                            .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage,
                            .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED};
    VmaAllocationCreateInfo ai = {.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE};
    if (c->has_memory_priority) ai.priority = 0.9f;
    VkDeviceImageMemoryRequirements q = {.sType = VK_STRUCTURE_TYPE_DEVICE_IMAGE_MEMORY_REQUIREMENTS, .pCreateInfo = &ci};
    VkMemoryDedicatedRequirements dr = {.sType = VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};
    VkMemoryRequirements2 mr = {.sType = VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2, .pNext = &dr};
    vkGetDeviceImageMemoryRequirements(c->device, &q, &mr);
    if (dr.requiresDedicatedAllocation || dr.prefersDedicatedAllocation || mr.memoryRequirements.size >= (16ull << 20))
        ai.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
    if (vmaCreateImage(c->vma, &ci, &ai, &m->img, &m->alloc, NULL) != VK_SUCCESS) {
        memset(m, 0, sizeof *m);
        return 0;
    }
    VmaAllocationInfo ainfo;
    vmaGetAllocationInfo(c->vma, m->alloc, &ainfo);
    m->bytes = ainfo.size;
    img_added(m->bytes);
    VkImageViewCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = m->img,
                                .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = f,
                                .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    if (vkCreateImageView(c->device, &vi, NULL, &m->view) != VK_SUCCESS) {
        m->view = VK_NULL_HANDLE;
        img_free(c, m);
        return 0;
    }
    m->w = w, m->h = h;
    return 1;
}

static int ensure(VkCtx *c, uint32_t cw, uint32_t ch, uint32_t ow, uint32_t oh, uint64_t fence) {
    int changed = 0;
    if (S.mvimg.img && (S.mvimg.w != cw || S.mvimg.h != ch)) {
        if (!retire(&S.mvimg, NULL, VK_NULL_HANDLE, fence)) return 0;
        changed = 1;
    }
    if (S.out.img && (S.out.w != ow || S.out.h != oh)) {
        if (!retire(&S.out, NULL, VK_NULL_HANDLE, fence)) return 0;
        changed = 1;
    }
    if (!S.mvimg.img) {
        if (!img_make(c, &S.mvimg, VK_FORMAT_R16G16_SFLOAT, cw, ch,
                      VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT)) {
            vk_oom_release();
            if (S.fail_logged++ < 4)
                rt_log("vk: upscaler motion vector image %ux%u RG16F could not be allocated (device limit %u)", cw, ch,
                       c->props.limits.maxImageDimension2D);
            return 0;
        }
        changed = 1;
    }
    if (!S.out.img) {
        if (!img_make(c, &S.out, VK_FORMAT_R16G16B16A16_SFLOAT, ow, oh,
                      VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) {
            vk_oom_release();
            if (S.fail_logged++ < 4)
                rt_log("vk: upscaler output image %ux%u RGBA16F could not be allocated (device limit %u)", ow, oh,
                       c->props.limits.maxImageDimension2D);
            return 0;
        }
        changed = 1;
    }
    if (S.depth_view_img != S.depth || !S.depth_view) {
        if (S.depth_view && !retire(NULL, NULL, S.depth_view, fence)) return 0;
        S.depth_view = VK_NULL_HANDLE, S.depth_view_img = VK_NULL_HANDLE;
        VkImageViewCreateInfo vi = {.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = S.depth,
                                    .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = S.depth_format,
                                    .subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1}};
        if (vkCreateImageView(c->device, &vi, NULL, &S.depth_view) != VK_SUCCESS) return S.depth_view = VK_NULL_HANDLE, 0;
        S.depth_view_img = S.depth;
    }
    if (changed)
        rt_log("vk: upscaler targets: motion vectors %ux%u RG16F, output %ux%u RGBA16F, %.1f MiB", cw, ch, ow, oh,
               (double)(S.mvimg.bytes + S.out.bytes) / 1048576.0);
    return 1;
}

static void barrier_all(VkCommandBuffer cb) {
    VkMemoryBarrier2 mb = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                           .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                           .srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT,
                           .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                           .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT};
    VkDependencyInfo d = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &mb};
    vkCmdPipelineBarrier2(cb, &d);
}

static void to_general(VkCommandBuffer cb, VkImage img, VkImageAspectFlags aspect) {   // a new image: UNDEFINED
    VkImageMemoryBarrier2 b = {.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                               .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                               .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                               .dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
                               .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_GENERAL,
                               .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                               .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = img,
                               .subresourceRange = {aspect, 0, 1, 0, 1}};
    VkDependencyInfo d = {.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .imageMemoryBarrierCount = 1,
                          .pImageMemoryBarriers = &b};
    vkCmdPipelineBarrier2(cb, &d);
}

// ---------------------------------------------------------------- the reprojection

static int invert(const double m[16], double o[16]) {   // row-major 4x4, cofactors
    double inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    double det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (!(fabs(det) > 1e-30)) return 0;
    for (int i = 0; i < 16; i++) o[i] = inv[i] / det;
    return 1;
}

// UE4 multiplies row vectors: clip = world * W2C. Last frame's clip of this frame's clip c is c * inv(W2C) * prevW2C;
// as a column-vector matrix (GLSL's reproj * v) that is its transpose, which column-major storage of the row-major
// product gives as is.
static void reprojection(float out[16]) {
    double inv[16], r[16];
    if (!S.prev_ok || !invert(S.w2c, inv)) {
        for (int i = 0; i < 16; i++) out[i] = i % 5 ? 0.0f : 1.0f;
        return;
    }
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            double s = 0;
            for (int k = 0; k < 4; k++) s += inv[i * 4 + k] * S.prev_w2c[k * 4 + j];
            r[i * 4 + j] = s;
        }
    for (int i = 0; i < 16; i++) out[i] = (float)r[i];
}

int vk_scene_upscale(VkCommandBuffer cb, uint64_t fence, VkImage src, VkImageView src_view, VkFormat src_format,
                     uint32_t sw, uint32_t sh, const float rect[4], VkImage dst, const int out[4]) {
    if (!vk_scene_on() || !rect || out[0] < 0 || out[1] < 0 || out[2] < 1 || out[3] < 1) return 0;
    uint32_t ow = (uint32_t)out[2], oh = (uint32_t)out[3], w = (uint32_t)lroundf(rect[2]), h = (uint32_t)lroundf(rect[3]);
    if (rect[0] != 0 || rect[1] != 0 || !w || !h || w > ow || h > oh) return 0;
    VkCtx *c = vk_ctx();
    int eng = engine();
    const char *name = engine_name(eng);
    // No temporal pass without a real spatial upscale. At scene scale 100% or above the 3D picture already fills the
    // output (1913x1080 in 1920x1080 at 16:9, 2552x1080 in 2560x1080 at 21:9; 150% is larger still), so there is nothing
    // to upscale, while the motion vectors carry the camera's motion only (top of this file): the history then smears
    // everything that moves on its own (eggs, Yoshi, enemies) while the faster it moves the further the ghost trails.
    // Leave that frame to the game's own bilinear upscale (or the SMAA blit in upscale_draw), as at supersampling.
    const float min_up = 1.05f;
    if ((float)ow < (float)w * min_up || (float)oh < (float)h * min_up) {
        static volatile int32_t logged;
        if (!__atomic_exchange_n(&logged, 1, __ATOMIC_RELAXED))
            rt_log("vk: %s bypassed: the 3D picture %ux%u is not meaningfully smaller than the %ux%u output "
                   "(near-native or supersampled); no temporal pass", name, w, h, ow, oh);
        return 0;
    }
    plat_mutex_lock(&lock);
    if (!S.tried) init(c);
    // The first frame (or one after the scene changed size) is not jittered and has no camera: it is upscaled without
    // history, and the next one is jittered
    int have = S.seen && S.depth && S.dw == sw && S.dh == sh;
    int size_changed = S.sw != sw || S.sh != sh;
    S.sw = sw, S.sh = sh;
    if (!have) S.missed++;
    if (!S.ok || !have) {
        // Jitter from the next frame on, when the scene is found then; a jittered frame without it stops the jitter
        S.upscaled = S.ok && !size_changed && !S.jitter;
        if (S.ok && !have && !size_changed && S.logged < 4)
            S.logged++, rt_log("vk: %s: no scene depth and camera this frame (%ux%u picture); the game's upscale "
                               "draws it", name, sw, sh);
        plat_mutex_unlock(&lock);
        return 0;
    }
    if (!ensure(c, w, h, ow, oh, fence)) {
        plat_mutex_unlock(&lock);
        return 0;
    }
    // The scene's depth and picture written before; last frame's reads of our images done. Both images are rewritten
    // whole each frame, so they come from UNDEFINED.
    barrier_all(cb);
    to_general(cb, S.mvimg.img, VK_IMAGE_ASPECT_COLOR_BIT);
    to_general(cb, S.out.img, VK_IMAGE_ASPECT_COLOR_BIT);
    // Motion vectors
    struct {
        float reproj[16];
        float size[4];
        float z[4];
    } pc;
    reprojection(pc.reproj);
    pc.size[0] = (float)w, pc.size[1] = (float)h, pc.size[2] = S.jx, pc.size[3] = S.jy;
    pc.z[0] = 1.0f, pc.z[1] = 0.0f, pc.z[2] = pc.z[3] = 0.0f;
    VkDescriptorImageInfo di = {S.sampler, S.depth_view, VK_IMAGE_LAYOUT_GENERAL},
                          mi = {VK_NULL_HANDLE, S.mvimg.view, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet wr[2] = {
        {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 0, .descriptorCount = 1,
         .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &di},
        {.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 1, .descriptorCount = 1,
         .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, .pImageInfo = &mi}};
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, S.mv);
    rec_push(S.push, cb, VK_PIPELINE_BIND_POINT_COMPUTE, S.layout, 0, 2, wr);
    vkCmdPushConstants(cb, S.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
    vkCmdDispatch(cb, (w + 7) / 8, (h + 7) / 8, 1);
    barrier_all(cb);
    // FSR 3.1 or DLSS
    uint64_t now = kern_now_ns();
    // (the scene's size follows the game's dynamic resolution, which FSR 3.1 takes frame by frame)
    int reset = !S.prev_ok || S.last_ow != ow || S.last_oh != oh || S.last_engine != eng;
    // The camera: ViewToClip of UE4's reversed infinite perspective holds 1/tan(fov/2) on its diagonal and the near
    // plane in row 3, column 2
    float near_z = S.v2c[14] > 0 ? S.v2c[14] : 10.0f, fov = S.v2c[5] > 0 ? 2.0f * atanf(1.0f / S.v2c[5]) : 1.0f;
    int sharp = cfg_int("CRAFTED_FSR_SHARPNESS");
    sharp = sharp < 0 ? 0 : sharp > 100 ? 100 : sharp;
    Fsr3Frame f = {.color = src, .color_format = src_format, .cw = sw, .ch = sh, .depth = S.depth,
                   .depth_format = S.depth_format, .dw = S.dw, .dh = S.dh, .mv = S.mvimg.img, .out = S.out.img,
                   .w = w, .h = h, .ow = ow, .oh = oh, .jx = S.jx, .jy = S.jy, .near_z = near_z, .far_z = 1e8f,
                   .fov_y = fov, .dt_ms = S.last_ns && now > S.last_ns ? (float)((now - S.last_ns) / 1e6) : 33.3f,
                   .reset = reset, .sharpness = (float)sharp / 100.0f, .fence = fence, .color_view = src_view,
                   .depth_view = S.depth_view, .mv_view = S.mvimg.view, .out_view = S.out.view};
    if (reset || S.logged < 8) {
        if (S.logged < 8) S.logged++;
        rt_log("vk: %s upscales the 3D picture %ux%u to %ux%u%s (frame %llu, near %g, fov %.1f deg, jitter %.3f "
               "%.3f)", name, w, h, ow, oh, reset ? ", history reset" : "", (unsigned long long)S.frame, near_z,
               fov * 57.29578f, S.jx, S.jy);
    }
    if (!(eng == ENGINE_DLSS ? dlss_dispatch(cb, &f) : fsr3_dispatch(cb, &f))) {
        plat_mutex_unlock(&lock);
        return 0;
    }
    barrier_all(cb);
    VkImageBlit region = {.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                          .srcOffsets = {{0, 0, 0}, {(int)ow, (int)oh, 1}},
                          .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                          .dstOffsets = {{out[0], out[1], 0}, {out[0] + (int)ow, out[1] + (int)oh, 1}}};
    vkCmdBlitImage(cb, S.out.img, VK_IMAGE_LAYOUT_GENERAL, dst, VK_IMAGE_LAYOUT_GENERAL, 1, &region, VK_FILTER_NEAREST);
    barrier_all(cb);
    S.last_ns = now, S.last_engine = eng, S.last_w = w, S.last_h = h, S.last_ow = ow, S.last_oh = oh;
    S.upscaled = 1;
    // Every 600 upscaled frames (20 s at 30 fps): how it went
    if (++S.done % 600 == 0)
        rt_log("vk: %s: %llu frames upscaled, %llu without the scene's camera; now %ux%u -> %ux%u, near %g, fov "
               "%.1f deg", name, (unsigned long long)S.done, (unsigned long long)S.missed, w, h, ow, oh, near_z, fov * 57.29578f);
    plat_mutex_unlock(&lock);
    return 1;
}

void vk_scene_release(void) {
    VkCtx *c = vk_ctx();
    if (!c || !S.tried) return;
    fsr3_release();
    dlss_release();
    img_free(c, &S.mvimg), img_free(c, &S.out);
    if (S.depth_view) vkDestroyImageView(c->device, S.depth_view, NULL);
    if (S.mv) vkDestroyPipeline(c->device, S.mv, NULL);
    if (S.sampler) vkDestroySampler(c->device, S.sampler, NULL);
    if (S.layout) vkDestroyPipelineLayout(c->device, S.layout, NULL);
    if (S.dsl) vkDestroyDescriptorSetLayout(c->device, S.dsl, NULL);
    memset(&S, 0, sizeof S);
}
