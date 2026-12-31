// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

/*
 * port_hd2d.cpp — 6-Pass SDL3 SDL_GPU (Vulkan 1.1 / SPIR-V) HD-2D Remaster
 * Pipeline + Surface Renewal + Living Water/Lava + Cast Shadows + Native HD VFX.
 *
 * Passes:
 *   1. MRT PPU (W x 160):         WorldColor, WorldMeta, HudColor (zero CPU readback)
 *   2. Surface Renewal (W x 160): Hybrid world-space Normal+Roughness, Contact AO,
 *                                 Micro-Albedo, Specular Mask, Semantic Material ID
 *                                 + optional HD Texture/Material Pack override
 *   3. Lighting & Shadows:        2D dynamic lights (<=64), 2D raymarched shadows
 *                                 with Wall-Face Bias, Dynamic Cast Sprite Shadows,
 *                                 PBR-Lite Specular & Foliage SSS (RGBA16F)
 *   4. Water/Ice/Swamp/Lava:      World-space ripples, caustics, shoreline foam,
 *                                 inverted OBJ reflections, incandescent lava (RGBA16F)
 *   5. Dual-Kawase Bloom:         Biome-thresholded selective prefilter + 3-4 mips
 *   6. Final Composite + HD VFX:  Sharp-bilinear upscale, God Rays, Low Fog, optional
 *                                 Tilt-Shift DoF, 5-biome Grading, pure HUD overlay,
 *                                 native-res HD particles (HUD-masked), 50/50 Split,
 *                                 and all 10 live Debug Views
 *
 * Portable across Linux desktop and future Android (arm64-v8a) Vulkan 1.1.
 */

#include "port_hd2d.h"
#include "hd2d_config.h"
#include "hd2d_diorama.h"
#include "hd2d_pack.h"
#include "hd2d_particles.h"
#include "hd2d_world.h"
#ifdef __ANDROID__
#include "../android/hd2d_jni.h"
#endif

#ifndef TMC_GPU_RENDERER

extern "C" void Port_HD2D_Toggle(void) {}
extern "C" bool Port_HD2D_IsEnabled(void) { return false; }
extern "C" bool Port_HD2D_IsActive(void) { return false; }
extern "C" bool Port_HD2D_IsDioramaActive(void) { return false; }
extern "C" bool Port_HD2D_NeedsSourceFramebuffer(void) { return true; }
extern "C" bool Port_HD2D_IsLowEndMobileGpu(void) { return false; }
extern "C" void Port_HD2D_ReloadPacks(void) {}
extern "C" void Port_HD2D_Shutdown(void) {}

bool Port_HD2D_Present(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swap_tex, int swap_w, int swap_h,
                       SDL_GPUTexture* original_tex, int orig_w, int orig_h) {
    (void)cmd; (void)swap_tex; (void)swap_w; (void)swap_h; (void)original_tex; (void)orig_w; (void)orig_h;
    return false;
}

#else /* TMC_GPU_RENDERER */

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif

extern "C" {
#define this this_ptr
#include "global.h"
#include "area.h"
#include "main.h"
#include "map.h"
#include "room.h"
#include "screen.h"
#include "tileMap.h"
#include "tiles.h"
#undef this
extern int Port_Profile_Enabled(void);
#include "cpu/mode1.h"
#include "port_gpu_obj_cull.h"
#include "port_gpu_renderer.h"
#include "port_hdma.h"
#include "port_ppu.h"
#include "port_runtime_config.h"
#include "ppu_memory.h"
#include "virtuappu.h"

extern void Port_DebugMenu_ToastFromExternal(const char* msg);
}

/* Embedded Vulkan 1.1 SPIR-V blobs generated via utils.bin2c in xmake.lua. */
static const unsigned char kHd2dQuadVertSpv[] = {
#include "hd2d_quad.vert.spv.h"
};
static const unsigned char kHd2dPpuMrtFragSpv[] = {
#include "hd2d_ppu_mrt.frag.spv.h"
};
static const unsigned char kHd2dSurfaceFragSpv[] = {
#include "hd2d_surface.frag.spv.h"
};
static const unsigned char kHd2dLightFragSpv[] = {
#include "hd2d_light.frag.spv.h"
};
static const unsigned char kHd2dWaterFragSpv[] = {
#include "hd2d_water.frag.spv.h"
};
static const unsigned char kHd2dBloomPreFragSpv[] = {
#include "hd2d_bloom_prefilter.frag.spv.h"
};
static const unsigned char kHd2dBloomDownFragSpv[] = {
#include "hd2d_bloom_down.frag.spv.h"
};
static const unsigned char kHd2dBloomUpFragSpv[] = {
#include "hd2d_bloom_up.frag.spv.h"
};
static const unsigned char kHd2dCompositeFragSpv[] = {
#include "hd2d_composite.frag.spv.h"
};
static const unsigned char kHd2dParticleVertSpv[] = {
#include "hd2d_particle.vert.spv.h"
};
static const unsigned char kHd2dParticleFragSpv[] = {
#include "hd2d_particle.frag.spv.h"
};
static const unsigned char kHd2dScreenFilterFragSpv[] = {
#include "hd2d_screen_filter.frag.spv.h"
};

/* Live telemetry exposed to hd2d_ui.cpp for the F8 HD-2D Remaster panel. */
struct Hd2dLiveTelemetry {
    bool active = false;
    bool diorama_active = false;
    bool gpu_ready = false;
    bool is_gameplay = false;
    bool hud_isolated = false;
    int biome = 0;
    int area_id = 0;
    int room_id = 0;
    int light_count = 0;
    int particle_count = 0;
    float darkness = 0.0f;
    float effect_weight = 0.0f;
    int logical_w = 0;
    int logical_h = 0;
    int light_w = 0;
    int light_h = 0;
};

static Hd2dLiveTelemetry sTelemetry;

const Hd2dLiveTelemetry& Hd2d_GetLiveTelemetry(void) {
    return sTelemetry;
}

namespace {

enum {
    SSBO_BG_PALETTE = 0,
    SSBO_IO_PER_LINE = 1,
    SSBO_VRAM = 2,
    SSBO_OBJ_PALETTE = 3,
    SSBO_OAM = 4,
    SSBO_AFFINE_REF = 5,
    SSBO_WS_SHADOW = 6,
    SSBO_OBJ_CULL = 7,
    SSBO_SLOT_COUNT = 8
};

constexpr int kMaxBloomLevels = 4;

/* std140 UBO layouts matching the GLSL shaders byte-for-byte. */
struct RasterParamsUbo {
    int32_t geom[4];
    uint32_t misc[4];
    int32_t ws[4];
    int32_t wsmsg[4];
    int32_t wsbase[4];
};

struct MrtParamsUbo {
    uint32_t hudOamMask[4];
    uint32_t emissiveOamMask[4];
    uint32_t decalOamMask[4];
    uint32_t mrtFlags[4];
};

struct SurfaceParamsUbo {
    float texelAndStrength[4];
    float screenAndOccSize[4];
    float worldScrollAndOccOff[4];
    float surfaceFlags[4];
    float packWeights[4];
};

struct LightSceneUbo {
    float screenAndOccSize[4];
    float occOffsetAndTime[4];
    float ambientAndInt[4];
    float sunDirAndDynInt[4];
    float sunRgbAndShadowStr[4];
    float shadowTintAndSteps[4];
    float presetAndFlags[4];
    float featureParams[4];
};

struct LightArrayUbo {
    Hd2dGpuLight lights[HD2D_MAX_LIGHTS];
};

struct WaterParamsUbo {
    float screenAndOccSize[4];
    float worldScrollAndOccOff[4];
    float waterAndTime[4];
    float packAndBiome[4];
};

struct BloomPreUbo {
    float threshKneeTexel[4];
};

struct KawaseUbo {
    float halfPixelAndParam[4];
};

struct CompositeUbo {
    float logicalAndViewport[4];
    float occInfo[4];
    float worldScrollAndTime[4];
    float gradingAndBloom[4];
    float atmoParams[4];
    float fogColorAndDark[4];
    float splitAndDebug[4];
};

struct ParticleParamsUbo {
    float logicalAndViewport[4];
    float splitAndEffect[4];
};

struct Hd2dGpuState {
    bool init_tried = false;
    bool ready = false;
    bool low_end_mobile = false;

    SDL_GPUDevice* dev = nullptr;
    SDL_GPUTextureFormat swap_fmt = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTextureFormat hdr_fmt = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    SDL_GPUTextureFormat bloom_fmt = SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT;

    SDL_GPUShader* vert_quad = nullptr;
    SDL_GPUShader* frag_mrt = nullptr;
    SDL_GPUShader* frag_surface = nullptr;
    SDL_GPUShader* frag_light = nullptr;
    SDL_GPUShader* frag_water = nullptr;
    SDL_GPUShader* frag_bloom_pre = nullptr;
    SDL_GPUShader* frag_bloom_down = nullptr;
    SDL_GPUShader* frag_bloom_up = nullptr;
    SDL_GPUShader* frag_composite = nullptr;
    SDL_GPUShader* vert_particle = nullptr;
    SDL_GPUShader* frag_particle = nullptr;
    SDL_GPUShader* frag_screen_filter = nullptr;

    SDL_GPUGraphicsPipeline* pipe_mrt = nullptr;
    SDL_GPUGraphicsPipeline* pipe_surface = nullptr;
    SDL_GPUGraphicsPipeline* pipe_light = nullptr;
    SDL_GPUGraphicsPipeline* pipe_water = nullptr;
    SDL_GPUGraphicsPipeline* pipe_bloom_pre = nullptr;
    SDL_GPUGraphicsPipeline* pipe_bloom_down = nullptr;
    SDL_GPUGraphicsPipeline* pipe_bloom_up = nullptr;
    SDL_GPUGraphicsPipeline* pipe_composite = nullptr;
    SDL_GPUGraphicsPipeline* pipe_particle = nullptr;
    SDL_GPUGraphicsPipeline* pipe_screen_filter = nullptr;

    /* Lazy-allocated intermediate swapchain target for optional final screen filter pass. */
    int filter_w = 0;
    int filter_h = 0;
    SDL_GPUTexture* filter_src_tex = nullptr;

    SDL_GPUSampler* sampler_nearest = nullptr;
    SDL_GPUSampler* sampler_linear = nullptr;
    SDL_GPUSampler* sampler_repeat = nullptr;

    /* 8 SSBOs + single coalesced upload arena (zero CPU readback). */
    SDL_GPUBuffer* ssbo[SSBO_SLOT_COUNT] = {};
    Uint32 ssbo_cap[SSBO_SLOT_COUNT] = {};
    SDL_GPUTransferBuffer* arena = nullptr;
    Uint32 arena_cap = 0;

    /* 8x8 sub-quadrant OccluderTex (R8) + MaterialMapTex (RGBA8) with dirty-tracking. */
    SDL_GPUTexture* occ_tex = nullptr;
    SDL_GPUTransferBuffer* occ_xfer = nullptr;
    SDL_GPUTexture* mat_tex = nullptr;
    SDL_GPUTransferBuffer* mat_xfer = nullptr;
    bool occ_mat_uploaded = false;
    uint8_t last_occ[HD2D_OCC_W * HD2D_OCC_H] = {};
    uint8_t last_mat[HD2D_OCC_W * HD2D_OCC_H * 4] = {};

    /* Entry-level mobile GPU & Portrait Native Expanded fast CPU-MRT upload buffer. */
    static constexpr int kMaxPortraitH = 544;
    static constexpr size_t kMaxCpuMrtPx =
        ((size_t)MODE1_GBA_WIDTH * MODE1_GBA_HEIGHT > (size_t)(240 * kMaxPortraitH))
            ? (size_t)MODE1_GBA_WIDTH * MODE1_GBA_HEIGHT
            : (size_t)(240 * kMaxPortraitH);
    SDL_GPUTransferBuffer* cpu_mrt_xfer = nullptr;
    uint32_t cpu_world_color[kMaxCpuMrtPx] = {};
    uint32_t cpu_world_meta[kMaxCpuMrtPx] = {};
    uint32_t cpu_hud_color[MODE1_GBA_WIDTH * MODE1_GBA_HEIGHT] = {};

    /* Fixed-capacity dynamic vertex buffer for native-res HD particles. */
    SDL_GPUBuffer* particle_vb = nullptr;
    SDL_GPUTransferBuffer* particle_xfer = nullptr;
    Hd2dParticleVertex particle_cpu[HD2D_MAX_PARTICLE_VERTS];

    bool targets_cleared = false;
    /* Logical-res targets (W x 160). */
    int log_w = 0;
    int log_h = 0;
    SDL_GPUTexture* world_color = nullptr;
    SDL_GPUTexture* world_meta = nullptr;
    SDL_GPUTexture* hud_color = nullptr;
    SDL_GPUTexture* normal_rough = nullptr;
    SDL_GPUTexture* surface_aux = nullptr;
    SDL_GPUTexture* world_styled = nullptr;

    /* Lightmap target (1x on Low/Med, 2x on High). */
    int light_w = 0;
    int light_h = 0;
    SDL_GPUTexture* light_tex = nullptr;

    /* Dual-Kawase bloom pyramid. */
    int bloom_w[kMaxBloomLevels] = {};
    int bloom_h[kMaxBloomLevels] = {};
    SDL_GPUTexture* bloom_down[kMaxBloomLevels] = {};
    SDL_GPUTexture* bloom_up[kMaxBloomLevels - 1] = {};

    /* CPU scratch buffers for MRT PPU prep. */
    uint8_t io_per_line[MODE1_GBA_HEIGHT * MODE1_IO_MEM_SIZE] = {};
    uint16_t dispcnt_per_line[MODE1_GBA_HEIGHT] = {};
    int32_t aff_ref_x[MODE1_GBA_HEIGHT] = {};
    int32_t aff_ref_y[MODE1_GBA_HEIGHT] = {};
    uint16_t ws_shadow[MODE1_GBA_BG_COUNT * MODE1_WS_SHADOW_ROWS * MODE1_WS_SHADOW_COLS] = {};
    std::vector<int32_t> aff_scratch;
    std::vector<uint32_t> cull_scratch;

    uint64_t last_tick_ns = 0;
};

Hd2dGpuState sGpu;
Hd2dWorldSnapshot sWorld;

SDL_GPUShader* MakeSpirvShader(SDL_GPUDevice* dev, const unsigned char* code, size_t len, SDL_GPUShaderStage stage,
                               Uint32 numSamplers, Uint32 numStorageBufs, Uint32 numUniformBufs, const char* label) {
    SDL_GPUShaderCreateInfo ci;
    SDL_zero(ci);
    ci.code = code;
    ci.code_size = len;
    ci.entrypoint = "main";
    ci.format = SDL_GPU_SHADERFORMAT_SPIRV;
    ci.stage = stage;
    ci.num_samplers = numSamplers;
    ci.num_storage_buffers = numStorageBufs;
    ci.num_uniform_buffers = numUniformBufs;
    SDL_GPUShader* sh = SDL_CreateGPUShader(dev, &ci);
    if (!sh) {
        std::fprintf(stderr, "[hd2d] CreateGPUShader(%s) failed: %s\n", label, SDL_GetError());
    }
    return sh;
}

SDL_GPUGraphicsPipeline* MakeQuadPipeline(SDL_GPUDevice* dev, SDL_GPUShader* vert, SDL_GPUShader* frag,
                                          const SDL_GPUTextureFormat* formats, Uint32 numTargets, const char* label) {
    SDL_GPUColorTargetDescription desc[4];
    for (Uint32 i = 0; i < numTargets; ++i) {
        SDL_zero(desc[i]);
        desc[i].format = formats[i];
    }
    SDL_GPUGraphicsPipelineCreateInfo pci;
    SDL_zero(pci);
    pci.vertex_shader = vert;
    pci.fragment_shader = frag;
    pci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
    pci.target_info.num_color_targets = numTargets;
    pci.target_info.color_target_descriptions = desc;
    SDL_GPUGraphicsPipeline* p = SDL_CreateGPUGraphicsPipeline(dev, &pci);
    if (!p) {
        std::fprintf(stderr, "[hd2d] CreateGPUGraphicsPipeline(%s) failed: %s\n", label, SDL_GetError());
    }
    return p;
}

SDL_GPUGraphicsPipeline* MakeParticlePipeline(SDL_GPUDevice* dev, SDL_GPUShader* vert, SDL_GPUShader* frag,
                                              SDL_GPUTextureFormat swapFmt) {
    SDL_GPUColorTargetDescription ctd;
    SDL_zero(ctd);
    ctd.format = swapFmt;
    ctd.blend_state.enable_blend = true;
    ctd.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    ctd.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    ctd.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    ctd.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    ctd.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    ctd.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    SDL_GPUVertexBufferDescription vbd;
    SDL_zero(vbd);
    vbd.slot = 0;
    vbd.pitch = sizeof(Hd2dParticleVertex);
    vbd.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vbd.instance_step_rate = 0;

    SDL_GPUVertexAttribute attrs[4];
    SDL_zero(attrs);
    attrs[0].location = 0;
    attrs[0].buffer_slot = 0;
    attrs[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attrs[0].offset = (Uint32)offsetof(Hd2dParticleVertex, ndc_x);

    attrs[1].location = 1;
    attrs[1].buffer_slot = 0;
    attrs[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attrs[1].offset = (Uint32)offsetof(Hd2dParticleVertex, local_u);

    attrs[2].location = 2;
    attrs[2].buffer_slot = 0;
    attrs[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4;
    attrs[2].offset = (Uint32)offsetof(Hd2dParticleVertex, r);

    attrs[3].location = 3;
    attrs[3].buffer_slot = 0;
    attrs[3].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attrs[3].offset = (Uint32)offsetof(Hd2dParticleVertex, shape_type);

    SDL_GPUGraphicsPipelineCreateInfo pci;
    SDL_zero(pci);
    pci.vertex_shader = vert;
    pci.fragment_shader = frag;
    pci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pci.vertex_input_state.vertex_buffer_descriptions = &vbd;
    pci.vertex_input_state.num_vertex_buffers = 1;
    pci.vertex_input_state.vertex_attributes = attrs;
    pci.vertex_input_state.num_vertex_attributes = 4;
    pci.target_info.num_color_targets = 1;
    pci.target_info.color_target_descriptions = &ctd;

    SDL_GPUGraphicsPipeline* p = SDL_CreateGPUGraphicsPipeline(dev, &pci);
    if (!p) {
        std::fprintf(stderr, "[hd2d] CreateGPUGraphicsPipeline(hd2d_particle) failed: %s\n", SDL_GetError());
    }
    return p;
}

SDL_GPUTexture* CreateTargetTex(SDL_GPUDevice* dev, int w, int h, SDL_GPUTextureFormat fmt,
                                SDL_GPUTextureUsageFlags usage) {
    SDL_GPUTextureCreateInfo ti;
    SDL_zero(ti);
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = fmt;
    ti.usage = usage;
    ti.width = (Uint32)w;
    ti.height = (Uint32)h;
    ti.layer_count_or_depth = 1;
    ti.num_levels = 1;
    return SDL_CreateGPUTexture(dev, &ti);
}

void ReleaseTexture(SDL_GPUDevice* dev, SDL_GPUTexture*& tex) {
    if (tex && dev) {
        SDL_ReleaseGPUTexture(dev, tex);
    }
    tex = nullptr;
}

void ReleaseTargets(void) {
    SDL_GPUDevice* d = sGpu.dev;
    if (d && (sGpu.world_color || sGpu.world_meta || sGpu.hud_color || sGpu.normal_rough || sGpu.surface_aux ||
              sGpu.world_styled || sGpu.light_tex || sGpu.bloom_down[0] || sGpu.bloom_up[0])) {
        SDL_WaitForGPUIdle(d);
    }
    ReleaseTexture(d, sGpu.world_color);
    ReleaseTexture(d, sGpu.world_meta);
    ReleaseTexture(d, sGpu.hud_color);
    ReleaseTexture(d, sGpu.normal_rough);
    ReleaseTexture(d, sGpu.surface_aux);
    ReleaseTexture(d, sGpu.world_styled);
    ReleaseTexture(d, sGpu.light_tex);
    for (int i = 0; i < kMaxBloomLevels; ++i) {
        ReleaseTexture(d, sGpu.bloom_down[i]);
        sGpu.bloom_w[i] = 0;
        sGpu.bloom_h[i] = 0;
    }
    for (int i = 0; i < kMaxBloomLevels - 1; ++i) {
        ReleaseTexture(d, sGpu.bloom_up[i]);
    }
    sGpu.log_w = 0;
    sGpu.log_h = 0;
    sGpu.light_w = 0;
    sGpu.light_h = 0;
    sGpu.targets_cleared = false;
    sGpu.occ_mat_uploaded = false;
}

bool EnsureSsbo(int slot, Uint32 size) {
    if (size == 0) size = 4;
    if (sGpu.ssbo[slot] && sGpu.ssbo_cap[slot] >= size) {
        return true;
    }
    if (sGpu.ssbo[slot]) {
        SDL_WaitForGPUIdle(sGpu.dev);
        SDL_ReleaseGPUBuffer(sGpu.dev, sGpu.ssbo[slot]);
        sGpu.ssbo[slot] = nullptr;
    }
    SDL_GPUBufferCreateInfo bci;
    SDL_zero(bci);
    bci.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    bci.size = size;
    sGpu.ssbo[slot] = SDL_CreateGPUBuffer(sGpu.dev, &bci);
    if (!sGpu.ssbo[slot]) {
        std::fprintf(stderr, "[hd2d] ssbo[%d] alloc (%u B) failed: %s\n", slot, size, SDL_GetError());
        return false;
    }
    sGpu.ssbo_cap[slot] = size;
    return true;
}

bool EnsureArena(Uint32 size) {
    if (sGpu.arena && sGpu.arena_cap >= size) {
        return true;
    }
    if (sGpu.arena) {
        SDL_WaitForGPUIdle(sGpu.dev);
        SDL_ReleaseGPUTransferBuffer(sGpu.dev, sGpu.arena);
        sGpu.arena = nullptr;
    }
    SDL_GPUTransferBufferCreateInfo tci;
    SDL_zero(tci);
    tci.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tci.size = size;
    sGpu.arena = SDL_CreateGPUTransferBuffer(sGpu.dev, &tci);
    if (!sGpu.arena) {
        std::fprintf(stderr, "[hd2d] arena alloc (%u B) failed: %s\n", size, SDL_GetError());
        return false;
    }
    sGpu.arena_cap = size;
    return true;
}

bool DetectLowEndMobileGpu(void) {
#ifdef __ANDROID__
    /* Check Qualcomm KGSL GPU model (e.g. "Adreno610v1" on Snapdragon 665 / Mi A3).
     * Entry-level Adreno 600-619 GPUs have only 128 ALUs & 256KB GMEM where 8-SSBO
     * fragment shaders + 64-bit RGBA16F stall ~10-25x slower than CPU MRT + RGBA8! */
    FILE* f = std::fopen("/sys/class/kgsl/kgsl-3d0/gpu_model", "r");
    if (f) {
        char buf[64] = {};
        if (std::fgets(buf, sizeof(buf), f)) {
            const char* p = std::strstr(buf, "Adreno");
            if (p) {
                int num = std::atoi(p + 6);
                if (num >= 400 && num <= 619) {
                    std::fclose(f);
                    return true;
                }
            }
        }
        std::fclose(f);
    }
    char plat[PROP_VALUE_MAX] = {};
    if (__system_property_get("ro.board.platform", plat) > 0) {
        if (std::strcmp(plat, "trinket") == 0 || std::strcmp(plat, "bengal") == 0 ||
            std::strcmp(plat, "sm6125") == 0 || std::strcmp(plat, "sdm660") == 0) {
            return true;
        }
    }
#endif
    return false;
}

bool EnsureInit(void) {
    if (sGpu.ready) {
        return true;
    }
    if (sGpu.init_tried) {
        return false;
    }
    sGpu.init_tried = true;

    SDL_GPUDevice* dev = Port_GPU_GetDevice();
    SDL_GPUShaderFormat fmt = Port_GPU_GetShaderFormat();
    SDL_GPUTextureFormat swapFmt = Port_GPU_GetSwapchainFormat();
    if (!dev || (fmt & SDL_GPU_SHADERFORMAT_SPIRV) == 0 || swapFmt == SDL_GPU_TEXTUREFORMAT_INVALID) {
        std::fprintf(stderr, "[hd2d] SDL_GPU SPIR-V device unavailable; HD-2D disabled.\n");
        return false;
    }

    sGpu.dev = dev;
    sGpu.swap_fmt = swapFmt;
    sGpu.low_end_mobile = DetectLowEndMobileGpu();
    const SDL_GPUTextureUsageFlags hdrUse = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    /* scene_tex.a packs Tilt-Shift CoC and light_tex.a packs shadow visibility, so
     * keep an alpha-bearing format. On entry-level mobile GPUs (Adreno 600-619),
     * use 32-bit RGBA8_UNORM (halves GMEM & bandwidth vs 64-bit RGBA16F!). */
    if (!sGpu.low_end_mobile &&
        SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTURETYPE_2D, hdrUse)) {
        sGpu.hdr_fmt = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
    } else {
        sGpu.hdr_fmt = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    }
    /* RGB-only Bloom pyramid uses compact 32-bit R11G11B10_UFLOAT (half the bandwidth
     * of 64-bit RGBA16F on Arm Mali-G615 & Adreno TBDR!) when supported by the GPU. */
    if (!sGpu.low_end_mobile &&
        SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT, SDL_GPU_TEXTURETYPE_2D, hdrUse)) {
        sGpu.bloom_fmt = SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT;
    } else {
        sGpu.bloom_fmt = sGpu.hdr_fmt;
    }
    const char* gpuDrv = SDL_GetGPUDeviceDriver(dev);
    const char* hdrName = (sGpu.hdr_fmt == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT) ? "RGBA16F" : "RGBA8";
    const char* bloomName = (sGpu.bloom_fmt == SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT) ? "R11G11B10F" : hdrName;
    std::fprintf(stderr, "[hd2d] Vulkan GPU driver=%s hdr_fmt=%s bloom_fmt=%s swap_fmt=%d low_end_mobile=%d\n",
                 gpuDrv ? gpuDrv : "unknown", hdrName, bloomName, (int)swapFmt, sGpu.low_end_mobile ? 1 : 0);

    sGpu.vert_quad = MakeSpirvShader(dev, kHd2dQuadVertSpv, sizeof(kHd2dQuadVertSpv), SDL_GPU_SHADERSTAGE_VERTEX, 0, 0,
                                     0, "hd2d_quad.vert");
    sGpu.frag_mrt = MakeSpirvShader(dev, kHd2dPpuMrtFragSpv, sizeof(kHd2dPpuMrtFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT, 0,
                                    SSBO_SLOT_COUNT, 2, "hd2d_ppu_mrt.frag");
    sGpu.frag_surface = MakeSpirvShader(dev, kHd2dSurfaceFragSpv, sizeof(kHd2dSurfaceFragSpv),
                                        SDL_GPU_SHADERSTAGE_FRAGMENT, 7, 0, 1, "hd2d_surface.frag");
    sGpu.frag_light = MakeSpirvShader(dev, kHd2dLightFragSpv, sizeof(kHd2dLightFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT, 5,
                                      0, 2, "hd2d_light.frag");
    sGpu.frag_water = MakeSpirvShader(dev, kHd2dWaterFragSpv, sizeof(kHd2dWaterFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT, 6,
                                      0, 1, "hd2d_water.frag");
    sGpu.frag_bloom_pre = MakeSpirvShader(dev, kHd2dBloomPreFragSpv, sizeof(kHd2dBloomPreFragSpv),
                                          SDL_GPU_SHADERSTAGE_FRAGMENT, 3, 0, 1, "hd2d_bloom_prefilter.frag");
    sGpu.frag_bloom_down = MakeSpirvShader(dev, kHd2dBloomDownFragSpv, sizeof(kHd2dBloomDownFragSpv),
                                           SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0, 1, "hd2d_bloom_down.frag");
    sGpu.frag_bloom_up = MakeSpirvShader(dev, kHd2dBloomUpFragSpv, sizeof(kHd2dBloomUpFragSpv),
                                         SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 0, 1, "hd2d_bloom_up.frag");
    sGpu.frag_composite = MakeSpirvShader(dev, kHd2dCompositeFragSpv, sizeof(kHd2dCompositeFragSpv),
                                          SDL_GPU_SHADERSTAGE_FRAGMENT, 9, 0, 1, "hd2d_composite.frag");
    sGpu.vert_particle = MakeSpirvShader(dev, kHd2dParticleVertSpv, sizeof(kHd2dParticleVertSpv),
                                         SDL_GPU_SHADERSTAGE_VERTEX, 0, 0, 0, "hd2d_particle.vert");
    sGpu.frag_particle = MakeSpirvShader(dev, kHd2dParticleFragSpv, sizeof(kHd2dParticleFragSpv),
                                         SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0, 1, "hd2d_particle.frag");
    sGpu.frag_screen_filter = MakeSpirvShader(dev, kHd2dScreenFilterFragSpv, sizeof(kHd2dScreenFilterFragSpv),
                                              SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0, 1, "hd2d_screen_filter.frag");

    if (!sGpu.vert_quad || !sGpu.frag_mrt || !sGpu.frag_surface || !sGpu.frag_light || !sGpu.frag_water ||
        !sGpu.frag_bloom_pre || !sGpu.frag_bloom_down || !sGpu.frag_bloom_up || !sGpu.frag_composite ||
        !sGpu.vert_particle || !sGpu.frag_particle || !sGpu.frag_screen_filter) {
        Port_HD2D_Shutdown();
        sGpu.init_tried = true;
        return false;
    }

    const SDL_GPUTextureFormat mrtFmts[3] = {
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
    };
    const SDL_GPUTextureFormat surfFmts[2] = {
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
    };

    sGpu.pipe_mrt = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_mrt, mrtFmts, 3, "hd2d_mrt");
    sGpu.pipe_surface = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_surface, surfFmts, 2, "hd2d_surface");
    sGpu.pipe_light = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_light, &sGpu.hdr_fmt, 1, "hd2d_light");
    sGpu.pipe_water = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_water, &sGpu.hdr_fmt, 1, "hd2d_water");
    sGpu.pipe_bloom_pre = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_bloom_pre, &sGpu.bloom_fmt, 1, "hd2d_bloom_pre");
    sGpu.pipe_bloom_down =
        MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_bloom_down, &sGpu.bloom_fmt, 1, "hd2d_bloom_down");
    sGpu.pipe_bloom_up = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_bloom_up, &sGpu.bloom_fmt, 1, "hd2d_bloom_up");
    sGpu.pipe_composite =
        MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_composite, &sGpu.swap_fmt, 1, "hd2d_composite");
    sGpu.pipe_particle = MakeParticlePipeline(dev, sGpu.vert_particle, sGpu.frag_particle, sGpu.swap_fmt);
    sGpu.pipe_screen_filter =
        MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_screen_filter, &sGpu.swap_fmt, 1, "hd2d_screen_filter");

    SDL_GPUSamplerCreateInfo sci;
    SDL_zero(sci);
    sci.min_filter = SDL_GPU_FILTER_NEAREST;
    sci.mag_filter = SDL_GPU_FILTER_NEAREST;
    sci.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sci.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sci.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sci.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sGpu.sampler_nearest = SDL_CreateGPUSampler(dev, &sci);

    sci.min_filter = SDL_GPU_FILTER_LINEAR;
    sci.mag_filter = SDL_GPU_FILTER_LINEAR;
    sci.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    sGpu.sampler_linear = SDL_CreateGPUSampler(dev, &sci);

    sci.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sci.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    sGpu.sampler_repeat = SDL_CreateGPUSampler(dev, &sci);

    sGpu.occ_tex =
        CreateTargetTex(dev, HD2D_OCC_W, HD2D_OCC_H, SDL_GPU_TEXTUREFORMAT_R8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    sGpu.mat_tex = CreateTargetTex(dev, HD2D_OCC_W, HD2D_OCC_H, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                                   SDL_GPU_TEXTUREUSAGE_SAMPLER);

    {
        SDL_GPUTransferBufferCreateInfo tci;
        SDL_zero(tci);
        tci.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        tci.size = HD2D_OCC_W * HD2D_OCC_H;
        sGpu.occ_xfer = SDL_CreateGPUTransferBuffer(dev, &tci);

        tci.size = HD2D_OCC_W * HD2D_OCC_H * 4;
        sGpu.mat_xfer = SDL_CreateGPUTransferBuffer(dev, &tci);

        const Uint32 pBytes = (Uint32)(HD2D_MAX_PARTICLE_VERTS * sizeof(Hd2dParticleVertex));
        tci.size = pBytes;
        sGpu.particle_xfer = SDL_CreateGPUTransferBuffer(dev, &tci);

        SDL_GPUBufferCreateInfo bci;
        SDL_zero(bci);
        bci.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        bci.size = pBytes;
        sGpu.particle_vb = SDL_CreateGPUBuffer(dev, &bci);

#ifdef __ANDROID__
        {
            const Uint32 mrtBytes = (Uint32)((2u * Hd2dGpuState::kMaxCpuMrtPx +
                                              (size_t)MODE1_GBA_WIDTH * MODE1_GBA_HEIGHT) *
                                             sizeof(uint32_t));
            tci.size = mrtBytes;
            sGpu.cpu_mrt_xfer = SDL_CreateGPUTransferBuffer(dev, &tci);
        }
#else
        if (sGpu.low_end_mobile) {
            tci.size = (Uint32)(3u * (size_t)MODE1_GBA_WIDTH * MODE1_GBA_HEIGHT * sizeof(uint32_t));
            sGpu.cpu_mrt_xfer = SDL_CreateGPUTransferBuffer(dev, &tci);
        }
#endif
    }

    Hd2d_Pack_Init(dev);

    if (!sGpu.pipe_mrt || !sGpu.pipe_surface || !sGpu.pipe_light || !sGpu.pipe_water || !sGpu.pipe_bloom_pre ||
        !sGpu.pipe_bloom_down || !sGpu.pipe_bloom_up || !sGpu.pipe_composite || !sGpu.pipe_particle ||
        !sGpu.sampler_nearest || !sGpu.sampler_linear || !sGpu.sampler_repeat || !sGpu.occ_tex || !sGpu.occ_xfer ||
        !sGpu.mat_tex || !sGpu.mat_xfer || !sGpu.particle_vb || !sGpu.particle_xfer) {
        Port_HD2D_Shutdown();
        sGpu.init_tried = true;
        return false;
    }

    sGpu.ready = true;
    sTelemetry.gpu_ready = true;
    std::fprintf(stderr,
                 "[hd2d] SDL_GPU 6-pass HD-2D Remaster pipeline ready (SPIR-V Vulkan 1.1, hdr_fmt=%d, swap_fmt=%d)\n",
                 (int)sGpu.hdr_fmt, (int)sGpu.swap_fmt);
    return true;
}

bool EnsureTargets(int logW, int logH, int preset) {
    const int wantLightW = (preset >= HD2D_PRESET_HIGH) ? (logW * 2) : logW;
    const int wantLightH = (preset >= HD2D_PRESET_HIGH) ? (logH * 2) : logH;

    if (sGpu.log_w == logW && sGpu.log_h == logH && sGpu.light_w == wantLightW && sGpu.light_h == wantLightH &&
        sGpu.world_color && sGpu.normal_rough && sGpu.surface_aux && sGpu.world_styled && sGpu.light_tex &&
        sGpu.bloom_down[0]) {
        return true;
    }

    ReleaseTargets();
    const SDL_GPUTextureUsageFlags rtUsage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;

    sGpu.world_color = CreateTargetTex(sGpu.dev, logW, logH, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, rtUsage);
    sGpu.world_meta = CreateTargetTex(sGpu.dev, logW, logH, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, rtUsage);
    sGpu.hud_color = CreateTargetTex(sGpu.dev, logW, MODE1_GBA_HEIGHT, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, rtUsage);
    sGpu.normal_rough = CreateTargetTex(sGpu.dev, logW, logH, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, rtUsage);
    sGpu.surface_aux = CreateTargetTex(sGpu.dev, logW, logH, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, rtUsage);
    sGpu.world_styled = CreateTargetTex(sGpu.dev, logW, logH, sGpu.hdr_fmt, rtUsage);
    sGpu.light_tex = CreateTargetTex(sGpu.dev, wantLightW, wantLightH, sGpu.hdr_fmt, rtUsage);

    int bw = std::max(4, logW / 2);
    int bh = std::max(4, logH / 2);
    for (int i = 0; i < kMaxBloomLevels; ++i) {
        sGpu.bloom_w[i] = bw;
        sGpu.bloom_h[i] = bh;
        sGpu.bloom_down[i] = CreateTargetTex(sGpu.dev, bw, bh, sGpu.bloom_fmt, rtUsage);
        if (i < kMaxBloomLevels - 1) {
            sGpu.bloom_up[i] = CreateTargetTex(sGpu.dev, bw, bh, sGpu.bloom_fmt, rtUsage);
        }
        bw = std::max(4, bw / 2);
        bh = std::max(4, bh / 2);
    }

    if (!sGpu.world_color || !sGpu.world_meta || !sGpu.hud_color || !sGpu.normal_rough || !sGpu.surface_aux ||
        !sGpu.world_styled || !sGpu.light_tex || !sGpu.bloom_down[0] || !sGpu.bloom_down[kMaxBloomLevels - 1] ||
        !sGpu.bloom_up[0]) {
        ReleaseTargets();
        return false;
    }

    sGpu.log_w = logW;
    sGpu.log_h = logH;
    sGpu.light_w = wantLightW;
    sGpu.light_h = wantLightH;
    return true;
}

void ComputeViewportRect(int swapW, int swapH, int fbW, int fbH, int& outX, int& outY, int& outW, int& outH) {
#ifdef __ANDROID__
    const int safeFbW = std::max(1, fbW);
    const int safeFbH = std::max(1, fbH);
    if (swapH > swapW) {
        /* Portrait mode (menus / small interiors / 2D Flat): crisp 1:1 zero-stretch */
        outW = swapW;
        outH = (swapW * safeFbH) / safeFbW;
        if (outH > swapH) {
            outH = swapH;
            outW = (swapH * safeFbW) / safeFbH;
        }
        outX = (swapW - outW) / 2;
        const Hd2dConfig* hcfg = Hd2d_Config_Get();
        const int topSafe = (int)(swapH * 0.055f);
        if (hcfg && hcfg->portrait_layout_mode == 1) {
            outY = topSafe;
        } else {
            const int upperCenter = (int)((swapH - outH) * 0.30f);
            outY = (upperCenter > topSafe) ? upperCenter : topSafe;
        }
        if (outY + outH > swapH) outY = std::max(0, swapH - outH);
        return;
    }
    const PortAspectMode aMode = Port_Config_AspectMode();
    if (aMode == PORT_ASPECT_SUPER_ULTRAWIDE_32_9) {
        /* Explicit Stretch mode: only stretches when user explicitly selects Stretch. */
        outX = 0; outY = 0; outW = swapW; outH = swapH;
        return;
    }
    /* Zero-stretch stage computation:
     *   - PORT_ASPECT_ULTRAWIDE_21_9: stage = full screen, frame fits fbW:fbH (fills 20:9/21:9
     *     natively in large outdoor rooms, cleanly pillarboxes 240x160 interiors/menus!).
     *   - PORT_ASPECT_WIDESCREEN_16_9: stage capped to 16:9, frame fits fbW:fbH cleanly.
     *   - PORT_ASPECT_NATIVE_3_2: stage capped to 3:2, frame fits fbW:fbH cleanly. */
    int stageW = swapW;
    int stageH = swapH;
    if (aMode == PORT_ASPECT_WIDESCREEN_16_9 || aMode == PORT_ASPECT_NATIVE_3_2) {
        const int aAspW = (aMode == PORT_ASPECT_WIDESCREEN_16_9) ? 16 : 3;
        const int aAspH = (aMode == PORT_ASPECT_WIDESCREEN_16_9) ? 9 : 2;
        if (swapW * aAspH >= swapH * aAspW) {
            stageH = swapH;
            stageW = (swapH * aAspW) / aAspH;
        } else {
            stageW = swapW;
            stageH = (swapW * aAspH) / aAspW;
        }
    }
    const int stageX = (swapW - stageW) / 2;
    const int stageY = (swapH - stageH) / 2;

    if (stageW * safeFbH >= stageH * safeFbW) {
        outH = stageH;
        outW = (stageH * safeFbW) / safeFbH;
    } else {
        outW = stageW;
        outH = (stageW * safeFbH) / safeFbW;
    }
    outX = stageX + (stageW - outW) / 2;
    outY = stageY + (stageH - outH) / 2;
    return;
#else
    int aspW = fbW;
    int aspH = fbH;
    switch (Port_Config_AspectMode()) {
        case PORT_ASPECT_WIDESCREEN_16_9:
            aspW = 16; aspH = 9; break;
        case PORT_ASPECT_ULTRAWIDE_21_9:
            aspW = 21; aspH = 9; break;
        case PORT_ASPECT_SUPER_ULTRAWIDE_32_9:
            aspW = 32; aspH = 9; break;
        case PORT_ASPECT_NATIVE_3_2:
        default:
            aspW = swapW; aspH = swapH; break;
    }
    int stageW = swapW;
    int stageH = swapH;
    if (swapW * aspH >= swapH * aspW) {
        stageH = swapH;
        stageW = (swapH * aspW) / aspH;
    } else {
        stageW = swapW;
        stageH = (swapW * aspH) / aspW;
    }
    const int stageX = (swapW - stageW) / 2;
    const int stageY = (swapH - stageH) / 2;

    if (stageW * fbH >= stageH * fbW) {
        outH = stageH;
        outW = (stageH * fbW) / fbH;
    } else {
        outW = stageW;
        outH = (stageW * fbH) / fbW;
    }
    outX = stageX + (stageW - outW) / 2;
    outY = stageY + (stageH - outH) / 2;
#endif
}

struct PendingUpload {
    int slot;
    const void* src;
    Uint32 size;
    Uint32 off;
};

bool UploadFrameGpuData(SDL_GPUCommandBuffer* cmd, int logW, int logH, int particleVertCount,
                        RasterParamsUbo& outRasterParams) {
    port_hdma_vblank_reset();
    uint16_t frame_dispcnt = 0;
    virtuappu_mode1_prepare_frame(&virtuappu_registers, sGpu.io_per_line, sGpu.dispcnt_per_line, sGpu.aff_ref_x,
                                  sGpu.aff_ref_y, &frame_dispcnt);
    port_hdma_vblank_reset();

    VirtuaPPUMode1GbaMemory mem;
    virtuappu_mode1_get_bound_gba_memory(&mem);
    if (!mem.vram || !mem.bg_palette || !mem.obj_palette || !mem.oam_mem) {
        return false;
    }

    const bool affine = (virtuappu_registers.mode == 2);
    const bool io_uniform = (virtuappu_mode1_pre_line_callback == nullptr);

    const size_t affNeed = (size_t)logH * 2u;
    if (sGpu.aff_scratch.size() != affNeed) sGpu.aff_scratch.resize(affNeed);
    if (affine) {
        for (int y = 0; y < logH; ++y) {
            sGpu.aff_scratch[(size_t)y * 2u + 0u] = sGpu.aff_ref_x[y];
            sGpu.aff_scratch[(size_t)y * 2u + 1u] = sGpu.aff_ref_y[y];
        }
    } else {
        std::memset(sGpu.aff_scratch.data(), 0, affNeed * sizeof(int32_t));
    }

    const size_t cullNeed = (size_t)logH * PORT_GPU_OBJ_CULL_STRIDE;
    if (sGpu.cull_scratch.size() != cullNeed) sGpu.cull_scratch.resize(cullNeed);
    std::memset(sGpu.cull_scratch.data(), 0, cullNeed * sizeof(uint32_t));
    Port_GpuObjCull_Build(mem.oam_mem, logW, logH, sGpu.cull_scratch.data());

    bool any_shadow = false;
    for (int b = 0; b < MODE1_GBA_BG_COUNT; ++b) {
        if (virtuappu_mode1_ws_shadow[b] != nullptr) {
            any_shadow = true;
        }
    }
    const int wsCols = MODE1_WS_SHADOW_COLS;
    if (any_shadow) {
        std::memset(sGpu.ws_shadow, 0, sizeof(sGpu.ws_shadow));
        for (int b = 0; b < MODE1_GBA_BG_COUNT; ++b) {
            if (virtuappu_mode1_ws_shadow[b] != nullptr) {
                std::memcpy(&sGpu.ws_shadow[(size_t)b * MODE1_WS_SHADOW_ROWS * wsCols], virtuappu_mode1_ws_shadow[b],
                            (size_t)MODE1_WS_SHADOW_ROWS * wsCols * sizeof(uint16_t));
            }
        }
    }

    static const uint32_t kWsDummy = 0u;
    const Uint32 wsBytes =
        any_shadow ? (Uint32)(MODE1_GBA_BG_COUNT * MODE1_WS_SHADOW_ROWS * wsCols * sizeof(uint16_t)) : 4u;

    PendingUpload up[SSBO_SLOT_COUNT] = {
        { SSBO_BG_PALETTE, mem.bg_palette, 256u * (Uint32)sizeof(uint16_t), 0 },
        { SSBO_IO_PER_LINE, sGpu.io_per_line, (io_uniform ? 1u : (Uint32)logH) * MODE1_IO_MEM_SIZE, 0 },
        { SSBO_VRAM, mem.vram, MODE1_VRAM_SIZE, 0 },
        { SSBO_OBJ_PALETTE, mem.obj_palette, 256u * (Uint32)sizeof(uint16_t), 0 },
        { SSBO_OAM, mem.oam_mem, 512u * (Uint32)sizeof(uint16_t), 0 },
        { SSBO_AFFINE_REF, sGpu.aff_scratch.data(), (Uint32)(sGpu.aff_scratch.size() * sizeof(int32_t)), 0 },
        { SSBO_WS_SHADOW, any_shadow ? (const void*)sGpu.ws_shadow : (const void*)&kWsDummy, wsBytes, 0 },
        { SSBO_OBJ_CULL, sGpu.cull_scratch.data(), (Uint32)(sGpu.cull_scratch.size() * sizeof(uint32_t)), 0 },
    };

    Uint32 totalBytes = 0;
    for (int i = 0; i < SSBO_SLOT_COUNT; ++i) {
        Uint32 sz = up[i].size ? up[i].size : 4u;
        up[i].off = totalBytes;
        totalBytes += (sz + 15u) & ~15u;
        if (!EnsureSsbo(up[i].slot, up[i].size)) {
            return false;
        }
    }
    if (!EnsureArena(totalBytes)) {
        return false;
    }

    uint8_t* arenaBase = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(sGpu.dev, sGpu.arena, /*cycle=*/true));
    if (!arenaBase) {
        return false;
    }
    for (int i = 0; i < SSBO_SLOT_COUNT; ++i) {
        if (up[i].size) {
            std::memcpy(arenaBase + up[i].off, up[i].src, up[i].size);
        }
    }
    SDL_UnmapGPUTransferBuffer(sGpu.dev, sGpu.arena);

    /* Dirty-track OccluderTex & MaterialMapTex (6 KB memcmp saves two GPU texture uploads
     * on static frames and cuts driver synchronization on Adreno/Mali). */
    const bool occDirty = !sGpu.occ_mat_uploaded ||
                          (std::memcmp(sGpu.last_occ, sWorld.occluder, sizeof(sWorld.occluder)) != 0);
    const bool matDirty = !sGpu.occ_mat_uploaded ||
                          (std::memcmp(sGpu.last_mat, sWorld.material_map, sizeof(sWorld.material_map)) != 0);

    void* occMapped = nullptr;
    if (occDirty) {
        occMapped = SDL_MapGPUTransferBuffer(sGpu.dev, sGpu.occ_xfer, /*cycle=*/true);
        if (occMapped) {
            std::memcpy(occMapped, sWorld.occluder, sizeof(sWorld.occluder));
            std::memcpy(sGpu.last_occ, sWorld.occluder, sizeof(sWorld.occluder));
            SDL_UnmapGPUTransferBuffer(sGpu.dev, sGpu.occ_xfer);
        }
    }

    void* matMapped = nullptr;
    if (matDirty) {
        matMapped = SDL_MapGPUTransferBuffer(sGpu.dev, sGpu.mat_xfer, /*cycle=*/true);
        if (matMapped) {
            std::memcpy(matMapped, sWorld.material_map, sizeof(sWorld.material_map));
            std::memcpy(sGpu.last_mat, sWorld.material_map, sizeof(sWorld.material_map));
            SDL_UnmapGPUTransferBuffer(sGpu.dev, sGpu.mat_xfer);
        }
    }
    sGpu.occ_mat_uploaded = true;

    Uint32 partBytes = 0;
    void* partMapped = nullptr;
    if (particleVertCount > 0) {
        partBytes = (Uint32)(particleVertCount * (int)sizeof(Hd2dParticleVertex));
        partMapped = SDL_MapGPUTransferBuffer(sGpu.dev, sGpu.particle_xfer, /*cycle=*/true);
        if (partMapped) {
            std::memcpy(partMapped, sGpu.particle_cpu, partBytes);
            SDL_UnmapGPUTransferBuffer(sGpu.dev, sGpu.particle_xfer);
        }
    }

    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    for (int i = 0; i < SSBO_SLOT_COUNT; ++i) {
        SDL_GPUTransferBufferLocation loc;
        SDL_zero(loc);
        loc.transfer_buffer = sGpu.arena;
        loc.offset = up[i].off;
        SDL_GPUBufferRegion reg;
        SDL_zero(reg);
        reg.buffer = sGpu.ssbo[up[i].slot];
        reg.offset = 0;
        reg.size = up[i].size ? up[i].size : 4u;
        SDL_UploadToGPUBuffer(cp, &loc, &reg, false);
    }
    if (occMapped) {
        SDL_GPUTextureTransferInfo tsrc;
        SDL_zero(tsrc);
        tsrc.transfer_buffer = sGpu.occ_xfer;
        tsrc.pixels_per_row = HD2D_OCC_W;
        tsrc.rows_per_layer = HD2D_OCC_H;
        SDL_GPUTextureRegion tdst;
        SDL_zero(tdst);
        tdst.texture = sGpu.occ_tex;
        tdst.w = HD2D_OCC_W;
        tdst.h = HD2D_OCC_H;
        tdst.d = 1;
        SDL_UploadToGPUTexture(cp, &tsrc, &tdst, false);
    }
    if (matMapped) {
        SDL_GPUTextureTransferInfo tsrc;
        SDL_zero(tsrc);
        tsrc.transfer_buffer = sGpu.mat_xfer;
        tsrc.pixels_per_row = HD2D_OCC_W;
        tsrc.rows_per_layer = HD2D_OCC_H;
        SDL_GPUTextureRegion tdst;
        SDL_zero(tdst);
        tdst.texture = sGpu.mat_tex;
        tdst.w = HD2D_OCC_W;
        tdst.h = HD2D_OCC_H;
        tdst.d = 1;
        SDL_UploadToGPUTexture(cp, &tsrc, &tdst, false);
    }
    if (partMapped && partBytes > 0) {
        SDL_GPUTransferBufferLocation ploc;
        SDL_zero(ploc);
        ploc.transfer_buffer = sGpu.particle_xfer;
        ploc.offset = 0;
        SDL_GPUBufferRegion preg;
        SDL_zero(preg);
        preg.buffer = sGpu.particle_vb;
        preg.offset = 0;
        preg.size = partBytes;
        SDL_UploadToGPUBuffer(cp, &ploc, &preg, false);
    }
    SDL_EndGPUCopyPass(cp);

    SDL_zero(outRasterParams);
    outRasterParams.geom[0] = logW;
    outRasterParams.geom[1] = logH;
    outRasterParams.geom[2] = virtuappu_registers.mode;
    outRasterParams.geom[3] = affine ? 1 : 0;
    outRasterParams.misc[0] = frame_dispcnt;
    outRasterParams.misc[1] = io_uniform ? 1u : 0u;
    outRasterParams.misc[2] = 1u;
    outRasterParams.ws[0] = MODE1_GBA_BG_CLIP_X;
    outRasterParams.ws[1] = MODE1_WS_SHADOW_COLS;
    outRasterParams.ws[2] = virtuappu_mode1_ws_hud_right_anchor;
    outRasterParams.ws[3] = MODE1_WS_HUD_RIGHT_NATIVE_X;
    outRasterParams.wsmsg[0] = virtuappu_mode1_ws_msg_shift;
    outRasterParams.wsmsg[1] = virtuappu_mode1_ws_msg_x0;
    outRasterParams.wsmsg[2] = virtuappu_mode1_ws_msg_x1;
    outRasterParams.wsmsg[3] = (virtuappu_mode1_ws_msg_y0 << 16) | (virtuappu_mode1_ws_msg_y1 & 0xFFFF);
    for (int b = 0; b < MODE1_GBA_BG_COUNT; ++b) {
        outRasterParams.wsbase[b] =
            (virtuappu_mode1_ws_shadow[b] != nullptr) ? virtuappu_mode1_ws_shadow_base_tile[b] : -1;
    }
    return true;
}

/* Entry-level mobile GPU fast CPU-MRT builder (Adreno 600-619, e.g. Xiaomi Mi A3):
 * Generates WorldColor, WorldMeta, and HudColor (logW x 160) on ARM64 CPU in ~1.8 ms
 * using VirtuaPPU's existing scanline helpers and uploads all 3 textures + dirty
 * occ/mat/particles in a single CopyPass — completely eliminating the 8-SSBO GPU
 * fragment shader that stalls Adreno 610 for ~220 ms/frame! */
bool BuildAndUploadCpuMrtFrame(SDL_GPUCommandBuffer* cmd, int logW, int worldH, int bandY0, int scrollX, int camY0,
                               int particleVertCount) {
    if (!sGpu.cpu_mrt_xfer || logW <= 0 || worldH < MODE1_GBA_HEIGHT || logW > MODE1_GBA_WIDTH ||
        worldH > Hd2dGpuState::kMaxPortraitH ||
        (size_t)logW * (size_t)worldH > Hd2dGpuState::kMaxCpuMrtPx) {
        return false;
    }
    const int logH = MODE1_GBA_HEIGHT;
    bandY0 = std::clamp(bandY0, 0, worldH - logH);
    VirtuaPPUMode1GbaMemory mem;
    virtuappu_mode1_get_bound_gba_memory(&mem);
    if (!mem.vram || !mem.bg_palette || !mem.obj_palette || !mem.oam_mem) {
        return false;
    }

    const uint16_t dispcnt = virtuappu_mode1_io_read16(0x00);
    const bool obj_on = (dispcnt & 0x1000u) != 0u;
    const bool obj_1d = (dispcnt & 0x0040u) != 0u;
    const bool isolate_hud = sWorld.hud_isolated;

    bool bg_on[4];
    uint8_t bg_pri[4];
    for (int b = 0; b < 4; ++b) {
        bg_on[b] = ((dispcnt >> (8 + b)) & 1u) != 0u;
        bg_pri[b] = (uint8_t)(virtuappu_mode1_io_read16((uint16_t)(0x08 + b * 2)) & 3u);
    }

    /* Sort BGs by GBA priority (0..3, tie-break by BG index). */
    int bgOrder[4] = { 0, 1, 2, 3 };
    for (int i = 1; i < 4; ++i) {
        int key = bgOrder[i];
        int j = i - 1;
        while (j >= 0 && bg_pri[bgOrder[j]] > bg_pri[key]) {
            bgOrder[j + 1] = bgOrder[j];
            --j;
        }
        bgOrder[j + 1] = key;
    }

    /* Backdrop RGB8888 (same byte layout as virtuappu_mode1_render_text_bg_line: R | G<<8 | B<<16 | 0xFF<<24). */
    const uint16_t bd555 = mem.bg_palette[0];
    const uint32_t backdrop =
        (((uint32_t)(bd555 & 31u) << 3) | (((uint32_t)(bd555 >> 5) & 31u) << 11) |
         (((uint32_t)(bd555 >> 10) & 31u) << 19) | 0xFF000000u);

    /* Backup OAM attr0 so we can split World OBJs vs HUD OBJs cleanly using the stock renderer. */
    uint16_t savedAttr0[128];
    uint16_t* oam = const_cast<uint16_t*>(mem.oam_mem);
    if (obj_on && isolate_hud) {
        for (int i = 0; i < 128; ++i) {
            savedAttr0[i] = oam[i * 4];
        }
    }

    static uint32_t bgLines[4][MODE1_GBA_WIDTH];
    static uint32_t worldObjBuf[MODE1_GBA_HEIGHT * MODE1_GBA_WIDTH];
    static uint8_t worldObjPriBuf[MODE1_GBA_HEIGHT * MODE1_GBA_WIDTH];
    static uint32_t hudObjBuf[MODE1_GBA_HEIGHT * MODE1_GBA_WIDTH];
    static uint8_t hudObjPriBuf[MODE1_GBA_HEIGHT * MODE1_GBA_WIDTH];

    const size_t totalPx = (size_t)logW * (size_t)logH;
    if (obj_on) {
        if (isolate_hud) {
            /* Pass A: Hide HUD OAMs -> render World OBJs across 160 scanlines. */
            for (int i = 0; i < 128; ++i) {
                const bool isHud = ((sWorld.hud_oam_mask[i >> 5] >> (i & 31)) & 1u) != 0u;
                if (isHud) oam[i * 4] = (uint16_t)((savedAttr0[i] & ~0x0300u) | 0x0200u);
            }
            for (int y = 0; y < logH; ++y) {
                uint32_t* row = &worldObjBuf[(size_t)y * (size_t)logW];
                uint8_t* pri = &worldObjPriBuf[(size_t)y * (size_t)logW];
                std::memset(row, 0, (size_t)logW * sizeof(uint32_t));
                std::memset(pri, 0xFF, (size_t)logW);
                virtuappu_mode1_render_obj_line(y, obj_1d, row, pri);
            }
            /* Pass B: Hide non-HUD OAMs -> render HUD OBJs across 160 scanlines. */
            for (int i = 0; i < 128; ++i) {
                const bool isHud = ((sWorld.hud_oam_mask[i >> 5] >> (i & 31)) & 1u) != 0u;
                oam[i * 4] = isHud ? savedAttr0[i] : (uint16_t)((savedAttr0[i] & ~0x0300u) | 0x0200u);
            }
            for (int y = 0; y < logH; ++y) {
                uint32_t* row = &hudObjBuf[(size_t)y * (size_t)logW];
                uint8_t* pri = &hudObjPriBuf[(size_t)y * (size_t)logW];
                std::memset(row, 0, (size_t)logW * sizeof(uint32_t));
                std::memset(pri, 0xFF, (size_t)logW);
                virtuappu_mode1_render_obj_line(y, obj_1d, row, pri);
            }
            /* Restore original OAM attr0 immediately. */
            for (int i = 0; i < 128; ++i) {
                oam[i * 4] = savedAttr0[i];
            }
        } else {
            for (int y = 0; y < logH; ++y) {
                uint32_t* row = &worldObjBuf[(size_t)y * (size_t)logW];
                uint8_t* pri = &worldObjPriBuf[(size_t)y * (size_t)logW];
                std::memset(row, 0, (size_t)logW * sizeof(uint32_t));
                std::memset(pri, 0xFF, (size_t)logW);
                virtuappu_mode1_render_obj_line(y, obj_1d, row, pri);
            }
        }
    }

    const uint16_t bldcnt = virtuappu_mode1_io_read16(0x50);
    const int effect = (bldcnt >> 6) & 3;
    const int eva = std::min<int>(16, virtuappu_mode1_io_read16(0x52) & 0x1F);
    const bool skipBg3Veil = sWorld.suppress_dark_veil && bg_on[3] && (bg_pri[3] == 0) &&
                             (effect == 1) && ((bldcnt & 0x08u) != 0u);
    const bool skipBg3Cloud = sWorld.is_gameplay && bg_on[3] && (bg_pri[3] <= 1) &&
                              (effect == 1) && ((bldcnt & 0x08u) != 0u) && (eva < 14);
    const bool renderBg[4] = {
        bg_on[0] && isolate_hud,
        bg_on[1],
        bg_on[2],
        bg_on[3] && !(skipBg3Veil || skipBg3Cloud),
    };

    for (int y = 0; y < logH; ++y) {
        for (int b = 0; b < 4; ++b) {
            if (renderBg[b]) {
                std::memset(bgLines[b], 0, (size_t)logW * sizeof(uint32_t));
                virtuappu_mode1_render_text_bg_line(b, y, bgLines[b], nullptr);
            }
        }

        uint32_t* dstW = &sGpu.cpu_world_color[(size_t)(bandY0 + y) * (size_t)logW];
        uint32_t* dstM = &sGpu.cpu_world_meta[(size_t)(bandY0 + y) * (size_t)logW];
        uint32_t* dstH = &sGpu.cpu_hud_color[(size_t)y * (size_t)logW];
        const uint32_t* wObjRow = obj_on ? &worldObjBuf[(size_t)y * (size_t)logW] : nullptr;
        const uint8_t* wObjPri = obj_on ? &worldObjPriBuf[(size_t)y * (size_t)logW] : nullptr;
        const uint32_t* hObjRow = (obj_on && isolate_hud) ? &hudObjBuf[(size_t)y * (size_t)logW] : nullptr;

        for (int x = 0; x < logW; ++x) {
            /* Target 2: Isolated HUD (BG0 + HUD OAMs). */
            uint32_t hudPx = 0u;
            if (isolate_hud) {
                if (hObjRow && (hObjRow[x] >> 24) != 0u) {
                    hudPx = hObjRow[x] | 0xFF000000u;
                } else if (renderBg[0] && (bgLines[0][x] >> 24) != 0u) {
                    hudPx = bgLines[0][x] | 0xFF000000u;
                }
            }
            dstH[x] = hudPx;

            /* Target 0 & 1: WorldColor + WorldMeta (respecting GBA priority). */
            uint32_t topCol = backdrop;
            int topLayer = 5;
            const bool hasObj = wObjRow && (wObjRow[x] >> 24) != 0u;
            const uint8_t oPri = hasObj ? wObjPri[x] : 100u;
            bool emitted = false;
            for (int oi = 0; oi < 4; ++oi) {
                const int bg = bgOrder[oi];
                if (hasObj && !emitted && bg_pri[bg] >= oPri) {
                    topCol = wObjRow[x] | 0xFF000000u;
                    topLayer = 4;
                    emitted = true;
                    break;
                }
                if (isolate_hud && bg == 0) continue;
                if (!renderBg[bg]) continue;
                const uint32_t c = bgLines[bg][x];
                if ((c >> 24) != 0u) {
                    topCol = c | 0xFF000000u;
                    topLayer = bg;
                    emitted = true;
                    break;
                }
            }
            if (!emitted && hasObj) {
                topCol = wObjRow[x] | 0xFF000000u;
                topLayer = 4;
            }
            dstW[x] = topCol;

            const uint8_t depthU8 = (topLayer == 4) ? 191u : (topLayer == 1 ? 102u : (topLayer == 3 ? 255u : 0u));
            const uint8_t entU8 = (topLayer == 4) ? 255u : 0u;
            const uint8_t bg1A = (renderBg[1] && (bgLines[1][x] >> 24) != 0u) ? 255u : 0u;
            const uint32_t r = topCol & 0xFFu;
            const uint32_t g = (topCol >> 8) & 0xFFu;
            const uint32_t b = (topCol >> 16) & 0xFFu;
            uint8_t emU8 = 0u;
            if (r > 210u && b < 90u && (r - b) > 130u) emU8 = 160u;
            else if (g > 195u && b > 195u && r < 110u) emU8 = 150u;
            dstM[x] = (uint32_t)depthU8 | ((uint32_t)emU8 << 8) | ((uint32_t)entU8 << 16) | ((uint32_t)bg1A << 24);
        }
    }

    /* Portrait Native Expanded vertical bands (above & below the 160px active PPU strip):
     * Blit true room tiles directly from gMapDataBottomSpecial & gMapDataTopSpecial + VRAM
     * strictly clamped within [0, roomH) so there is ZERO stretching and ZERO tilemap garbage! */
    if (worldH > logH && gMapBottom.bgSettings != nullptr) {
        auto layerCntOf = [](const void* settings) -> uint16_t {
            if (settings == &gScreen.bg1) return virtuappu_mode1_io_read16(0x0A);
            if (settings == &gScreen.bg2) return virtuappu_mode1_io_read16(0x0C);
            return 0u;
        };
        const uint16_t cb = layerCntOf(gMapBottom.bgSettings);
        const uint32_t bChar = ((cb >> 2) & 3u) * 0x4000u;
        const bool b8 = (cb & 0x80u) != 0u;
        const uint16_t ct = layerCntOf(gMapTop.bgSettings);
        const uint32_t tChar = ((ct >> 2) & 3u) * 0x4000u;
        const bool t8 = (ct & 0x80u) != 0u;
        const bool hasTop = (gMapTop.bgSettings != nullptr) &&
                            ((((const void*)gMapTop.bgSettings == (const void*)&gScreen.bg1) && bg_on[1]) ||
                             (((const void*)gMapTop.bgSettings == (const void*)&gScreen.bg2) && bg_on[2]));
        const int roomW = std::max(16, (int)gRoomControls.width);
        const int roomH = std::max(160, (int)gRoomControls.height);

        uint32_t pal32[256];
        for (int i = 0; i < 256; ++i) {
            const uint16_t c = mem.bg_palette[i];
            pal32[i] = (((uint32_t)(c & 31u) << 3) | (((uint32_t)(c >> 5) & 31u) << 11) |
                        (((uint32_t)(c >> 10) & 31u) << 19) | 0xFF000000u);
        }

        /* Fast scanline-cached tile blit for vertical Portrait Expanded strips (<0.3 ms on ARM64). */
        const uint8_t* vram = mem.vram;
        auto sampleRowFast = [&](const u16* mapData, int wy, uint32_t charBase, bool bpp8, uint32_t* outRow,
                                 uint32_t* outMeta, bool isTopLayer) {
            const int ty = wy >> 3;
            if (ty < 0 || ty >= 128) return;
            const u16* mapRow = &mapData[ty * 128];
            const int py = wy & 7;
            int prevTx = -1;
            u16 curE = 0u;
            uint32_t rowAddr = 0u;
            uint32_t palBase = 0u;
            bool hflip = false;
            bool validTile = false;

            for (int x = 0; x < logW; ++x) {
                const int wx = std::clamp(scrollX + x, 0, roomW - 1);
                const int tx = wx >> 3;
                if (tx != prevTx) {
                    prevTx = tx;
                    curE = (tx >= 0 && tx < 128) ? mapRow[tx] : 0u;
                    validTile = !(isTopLayer && curE == 0u);
                    if (validTile) {
                        const int sy = (curE & 0x800u) ? (7 - py) : py;
                        const uint32_t tile = curE & 0x3FFu;
                        hflip = (curE & 0x400u) != 0u;
                        palBase = ((uint32_t)(curE >> 12) << 4);
                        rowAddr = charBase + (bpp8 ? (tile * 64u + (uint32_t)sy * 8u) : (tile * 32u + (uint32_t)sy * 4u));
                        if (rowAddr >= 0x10000u) {
                            validTile = false;
                        }
                    }
                }
                if (!validTile) continue;
                const int sx = hflip ? (7 - (wx & 7)) : (wx & 7);
                uint32_t ci;
                if (bpp8) {
                    ci = vram[rowAddr + (uint32_t)sx];
                } else {
                    const uint8_t b = vram[rowAddr + (uint32_t)(sx >> 1)];
                    ci = (sx & 1) ? (b >> 4) : (b & 15u);
                }
                if (ci != 0u) {
                    const uint32_t idx = bpp8 ? ci : (palBase | ci);
                    outRow[x] = pal32[idx & 255u];
                    if (isTopLayer) {
                        outMeta[x] = 102u | (255u << 24);
                    }
                }
            }
        };

        for (int y = 0; y < worldH; ++y) {
            if (y >= bandY0 && y < bandY0 + logH) continue;
            const int wy = std::clamp(camY0 + y, 0, roomH - 1);
            uint32_t* dstW = &sGpu.cpu_world_color[(size_t)y * (size_t)logW];
            uint32_t* dstM = &sGpu.cpu_world_meta[(size_t)y * (size_t)logW];
            for (int x = 0; x < logW; ++x) {
                dstW[x] = backdrop;
                dstM[x] = 0u;
            }
            sampleRowFast(gMapDataBottomSpecial, wy, bChar, b8, dstW, dstM, false);
            if (hasTop) {
                sampleRowFast(gMapDataTopSpecial, wy, tChar, t8, dstW, dstM, true);
            }
        }
    }

    const size_t worldTotalPx = (size_t)logW * (size_t)worldH;
    const size_t hudTotalPx = (size_t)logW * (size_t)logH;
    if (Port_PPU_ColorCorrectionEnabled()) {
        Port_PPU_ColorCorrectBuffer(sGpu.cpu_world_color, (int)worldTotalPx);
        if (isolate_hud) {
            Port_PPU_ColorCorrectBuffer(sGpu.cpu_hud_color, (int)hudTotalPx);
        }
    }

    const Uint32 worldBytes = (Uint32)(worldTotalPx * sizeof(uint32_t));
    const Uint32 hudBytes = (Uint32)(hudTotalPx * sizeof(uint32_t));
    uint8_t* mrtBase = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(sGpu.dev, sGpu.cpu_mrt_xfer, /*cycle=*/true));
    if (!mrtBase) return false;
    std::memcpy(mrtBase, sGpu.cpu_world_color, worldBytes);
    std::memcpy(mrtBase + worldBytes, sGpu.cpu_world_meta, worldBytes);
    std::memcpy(mrtBase + worldBytes * 2u, sGpu.cpu_hud_color, hudBytes);
    SDL_UnmapGPUTransferBuffer(sGpu.dev, sGpu.cpu_mrt_xfer);

    const bool occDirty = !sGpu.occ_mat_uploaded ||
                          (std::memcmp(sGpu.last_occ, sWorld.occluder, sizeof(sWorld.occluder)) != 0);
    const bool matDirty = !sGpu.occ_mat_uploaded ||
                          (std::memcmp(sGpu.last_mat, sWorld.material_map, sizeof(sWorld.material_map)) != 0);
    void* occMapped = nullptr;
    if (occDirty) {
        occMapped = SDL_MapGPUTransferBuffer(sGpu.dev, sGpu.occ_xfer, true);
        if (occMapped) {
            std::memcpy(occMapped, sWorld.occluder, sizeof(sWorld.occluder));
            std::memcpy(sGpu.last_occ, sWorld.occluder, sizeof(sWorld.occluder));
            SDL_UnmapGPUTransferBuffer(sGpu.dev, sGpu.occ_xfer);
        }
    }
    void* matMapped = nullptr;
    if (matDirty) {
        matMapped = SDL_MapGPUTransferBuffer(sGpu.dev, sGpu.mat_xfer, true);
        if (matMapped) {
            std::memcpy(matMapped, sWorld.material_map, sizeof(sWorld.material_map));
            std::memcpy(sGpu.last_mat, sWorld.material_map, sizeof(sWorld.material_map));
            SDL_UnmapGPUTransferBuffer(sGpu.dev, sGpu.mat_xfer);
        }
    }
    sGpu.occ_mat_uploaded = true;

    Uint32 partBytes = 0;
    void* partMapped = nullptr;
    if (particleVertCount > 0) {
        partBytes = (Uint32)(particleVertCount * (int)sizeof(Hd2dParticleVertex));
        partMapped = SDL_MapGPUTransferBuffer(sGpu.dev, sGpu.particle_xfer, true);
        if (partMapped) {
            std::memcpy(partMapped, sGpu.particle_cpu, partBytes);
            SDL_UnmapGPUTransferBuffer(sGpu.dev, sGpu.particle_xfer);
        }
    }

    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    auto upMrt = [&](SDL_GPUTexture* tex, Uint32 off, int h) {
        SDL_GPUTextureTransferInfo tsrc{};
        tsrc.transfer_buffer = sGpu.cpu_mrt_xfer;
        tsrc.offset = off;
        tsrc.pixels_per_row = (Uint32)logW;
        tsrc.rows_per_layer = (Uint32)h;
        SDL_GPUTextureRegion tdst{};
        tdst.texture = tex;
        tdst.w = (Uint32)logW;
        tdst.h = (Uint32)h;
        tdst.d = 1;
        SDL_UploadToGPUTexture(cp, &tsrc, &tdst, false);
    };
    upMrt(sGpu.world_color, 0u, worldH);
    upMrt(sGpu.world_meta, worldBytes, worldH);
    upMrt(sGpu.hud_color, worldBytes * 2u, logH);
    if (occMapped) {
        SDL_GPUTextureTransferInfo tsrc{};
        tsrc.transfer_buffer = sGpu.occ_xfer;
        tsrc.pixels_per_row = HD2D_OCC_W;
        tsrc.rows_per_layer = HD2D_OCC_H;
        SDL_GPUTextureRegion tdst{};
        tdst.texture = sGpu.occ_tex;
        tdst.w = HD2D_OCC_W;
        tdst.h = HD2D_OCC_H;
        tdst.d = 1;
        SDL_UploadToGPUTexture(cp, &tsrc, &tdst, false);
    }
    if (matMapped) {
        SDL_GPUTextureTransferInfo tsrc{};
        tsrc.transfer_buffer = sGpu.mat_xfer;
        tsrc.pixels_per_row = HD2D_OCC_W;
        tsrc.rows_per_layer = HD2D_OCC_H;
        SDL_GPUTextureRegion tdst{};
        tdst.texture = sGpu.mat_tex;
        tdst.w = HD2D_OCC_W;
        tdst.h = HD2D_OCC_H;
        tdst.d = 1;
        SDL_UploadToGPUTexture(cp, &tsrc, &tdst, false);
    }
    if (partMapped && partBytes > 0) {
        SDL_GPUTransferBufferLocation ploc{};
        ploc.transfer_buffer = sGpu.particle_xfer;
        ploc.offset = 0;
        SDL_GPUBufferRegion preg{};
        preg.buffer = sGpu.particle_vb;
        preg.offset = 0;
        preg.size = partBytes;
        SDL_UploadToGPUBuffer(cp, &ploc, &preg, false);
    }
    SDL_EndGPUCopyPass(cp);
    return true;
}

} // namespace

extern "C" void Port_HD2D_Toggle(void) {
    Hd2dConfig* cfg = Hd2d_Config_GetMutable();
    cfg->enabled = !cfg->enabled;
    if (cfg->enabled && cfg->render_mode == HD2D_MODE_ORIGINAL) {
        cfg->render_mode = HD2D_MODE_MIRAGE;
    }
    Hd2d_Config_Save();
    if (cfg->enabled) {
        Hd2d_World_ResetSmoothing();
        Hd2d_Particles_Reset();
    }
    const char* msg = "HD-2D Remaster: OFF (Original)";
    if (cfg->enabled) {
        if (cfg->render_mode == HD2D_MODE_MIRAGE) msg = "HD-2D: Diorama Mirage ON";
        else if (cfg->render_mode == HD2D_MODE_DIORAMA) msg = "HD-2D: Diorama Extruded ON";
        else msg = "HD-2D: 2D Flat ON";
    }
    Port_DebugMenu_ToastFromExternal(msg);
}

extern "C" bool Port_HD2D_IsEnabled(void) {
    const Hd2dConfig* cfg = Hd2d_Config_Get();
    return cfg && cfg->enabled && cfg->render_mode != HD2D_MODE_ORIGINAL;
}

extern "C" bool Port_HD2D_IsActive(void) {
    return sTelemetry.active;
}

extern "C" bool Port_HD2D_IsDioramaActive(void) {
    return sTelemetry.diorama_active;
}

extern "C" bool Port_HD2D_IsLowEndMobileGpu(void) {
    if (!sGpu.init_tried) {
        return DetectLowEndMobileGpu();
    }
    return sGpu.low_end_mobile;
}

extern "C" bool Port_HD2D_NeedsSourceFramebuffer(void) {
    const Hd2dConfig* cfg = Hd2d_Config_Get();
    if (!cfg || !cfg->enabled || cfg->render_mode == HD2D_MODE_ORIGINAL) {
        return true;
    }
    if (!sGpu.ready || cfg->split_screen || cfg->debug_view != HD2D_DEBUG_FINAL) {
        return true;
    }
    /* Only skip CPU VirtuaPPU + sSourceTexture upload during active full-effect gameplay
     * (never in menus or fades where original_tex is shown). */
    if (!sTelemetry.active || !sTelemetry.is_gameplay ||
        sTelemetry.effect_weight < 0.98f || !Hd2d_Diorama_IsApplicable()) {
        return true;
    }
    return false;
}

extern "C" void Port_HD2D_ReloadPacks(void) {
    if (sGpu.dev) {
        Hd2d_Pack_Reload(sGpu.dev);
    }
}

extern "C" void Port_HD2D_Shutdown(void) {
    SDL_GPUDevice* d = sGpu.dev;
    Hd2d_Diorama_Shutdown(d);
    Hd2d_Pack_Shutdown(d);
    Hd2d_Particles_Reset();
    ReleaseTargets();
    if (d) {
        for (int i = 0; i < SSBO_SLOT_COUNT; ++i) {
            if (sGpu.ssbo[i]) {
                SDL_ReleaseGPUBuffer(d, sGpu.ssbo[i]);
                sGpu.ssbo[i] = nullptr;
                sGpu.ssbo_cap[i] = 0;
            }
        }
        if (sGpu.arena) {
            SDL_ReleaseGPUTransferBuffer(d, sGpu.arena);
            sGpu.arena = nullptr;
            sGpu.arena_cap = 0;
        }
        if (sGpu.occ_xfer) { SDL_ReleaseGPUTransferBuffer(d, sGpu.occ_xfer); sGpu.occ_xfer = nullptr; }
        if (sGpu.mat_xfer) { SDL_ReleaseGPUTransferBuffer(d, sGpu.mat_xfer); sGpu.mat_xfer = nullptr; }
        if (sGpu.cpu_mrt_xfer) { SDL_ReleaseGPUTransferBuffer(d, sGpu.cpu_mrt_xfer); sGpu.cpu_mrt_xfer = nullptr; }
        if (sGpu.particle_xfer) { SDL_ReleaseGPUTransferBuffer(d, sGpu.particle_xfer); sGpu.particle_xfer = nullptr; }
        if (sGpu.particle_vb) { SDL_ReleaseGPUBuffer(d, sGpu.particle_vb); sGpu.particle_vb = nullptr; }
        sGpu.occ_mat_uploaded = false;
        ReleaseTexture(d, sGpu.occ_tex);
        ReleaseTexture(d, sGpu.mat_tex);
        ReleaseTexture(d, sGpu.filter_src_tex);
        sGpu.filter_w = 0;
        sGpu.filter_h = 0;
        if (sGpu.sampler_nearest) { SDL_ReleaseGPUSampler(d, sGpu.sampler_nearest); sGpu.sampler_nearest = nullptr; }
        if (sGpu.sampler_linear) { SDL_ReleaseGPUSampler(d, sGpu.sampler_linear); sGpu.sampler_linear = nullptr; }
        if (sGpu.sampler_repeat) { SDL_ReleaseGPUSampler(d, sGpu.sampler_repeat); sGpu.sampler_repeat = nullptr; }

        auto relPipe = [d](SDL_GPUGraphicsPipeline*& p) {
            if (p) { SDL_ReleaseGPUGraphicsPipeline(d, p); p = nullptr; }
        };
        auto relShader = [d](SDL_GPUShader*& s) {
            if (s) { SDL_ReleaseGPUShader(d, s); s = nullptr; }
        };
        relPipe(sGpu.pipe_mrt);
        relPipe(sGpu.pipe_surface);
        relPipe(sGpu.pipe_light);
        relPipe(sGpu.pipe_water);
        relPipe(sGpu.pipe_bloom_pre);
        relPipe(sGpu.pipe_bloom_down);
        relPipe(sGpu.pipe_bloom_up);
        relPipe(sGpu.pipe_composite);
        relPipe(sGpu.pipe_particle);
        relPipe(sGpu.pipe_screen_filter);
        relShader(sGpu.vert_quad);
        relShader(sGpu.frag_mrt);
        relShader(sGpu.frag_surface);
        relShader(sGpu.frag_light);
        relShader(sGpu.frag_water);
        relShader(sGpu.frag_bloom_pre);
        relShader(sGpu.frag_screen_filter);
        relShader(sGpu.frag_bloom_down);
        relShader(sGpu.frag_bloom_up);
        relShader(sGpu.frag_composite);
        relShader(sGpu.vert_particle);
        relShader(sGpu.frag_particle);
    }
    sGpu.dev = nullptr;
    sGpu.ready = false;
    sGpu.init_tried = false;
    sTelemetry.active = false;
    sTelemetry.diorama_active = false;
    sTelemetry.gpu_ready = false;
}

void Port_HD2D_PrepareTargetsBeforeCmd(int swap_w, int swap_h) {
    const Hd2dConfig* cfg = Hd2d_Config_Get();
    if (!cfg || !cfg->enabled || cfg->render_mode == HD2D_MODE_ORIGINAL) {
        return;
    }
    if (swap_w <= 0 || swap_h <= 0) {
        return;
    }
    if (!EnsureInit()) {
        return;
    }

    const int logW = std::max(1, virtuappu_mode1_frame_width());
    int logH = MODE1_GBA_HEIGHT;
#ifdef __ANDROID__
    if (swap_h > swap_w && cfg->portrait_layout_mode == 0 && cfg->render_mode == HD2D_MODE_MIRAGE &&
        cfg->debug_view == HD2D_DEBUG_FINAL && !cfg->split_screen && Hd2d_Diorama_IsApplicable() &&
        gRoomControls.height > MODE1_GBA_HEIGHT && sGpu.cpu_mrt_xfer != nullptr) {
        const int wantH = (int)((float)logW * (float)swap_h / (float)std::max(1, swap_w) + 0.5f);
        const int maxH = std::min(Hd2dGpuState::kMaxPortraitH, (int)gRoomControls.height);
        logH = std::clamp(wantH, (int)MODE1_GBA_HEIGHT, maxH) & ~1;
    }
#endif
    EnsureTargets(logW, logH, cfg->preset);

    const bool useScreenFilter = cfg->screen_filter_enabled && cfg->screen_filter_preset > 0 &&
                                 cfg->screen_filter_intensity > 0.005f && sGpu.pipe_screen_filter != nullptr;
    if (useScreenFilter) {
        if (!sGpu.filter_src_tex || sGpu.filter_w != swap_w || sGpu.filter_h != swap_h) {
            if (sGpu.filter_src_tex) {
                SDL_WaitForGPUIdle(sGpu.dev);
                ReleaseTexture(sGpu.dev, sGpu.filter_src_tex);
            }
            sGpu.filter_src_tex = CreateTargetTex(sGpu.dev, swap_w, swap_h, sGpu.swap_fmt,
                                                  SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
            sGpu.filter_w = sGpu.filter_src_tex ? swap_w : 0;
            sGpu.filter_h = sGpu.filter_src_tex ? swap_h : 0;
        }
    }

    if ((cfg->render_mode == HD2D_MODE_MIRAGE || cfg->render_mode == HD2D_MODE_DIORAMA) &&
        cfg->debug_view == HD2D_DEBUG_FINAL && Hd2d_Diorama_IsApplicable()) {
        Hd2dDioramaSharedGpu shared{};
        shared.dev = sGpu.dev;
        shared.swap_fmt = sGpu.swap_fmt;
        shared.hdr_fmt = sGpu.hdr_fmt;
        shared.bloom_fmt = sGpu.bloom_fmt;
        shared.vert_quad = sGpu.vert_quad;
        shared.pipe_bloom_down = sGpu.pipe_bloom_down;
        shared.pipe_bloom_up = sGpu.pipe_bloom_up;
        shared.pipe_particle = sGpu.pipe_particle;
        shared.sampler_nearest = sGpu.sampler_nearest;
        shared.sampler_linear = sGpu.sampler_linear;
        shared.low_end_mobile = sGpu.low_end_mobile;
        Hd2d_Diorama_PrepareTargetsBeforeCmd(shared, swap_w, swap_h, cfg->preset);
    }
}

bool Port_HD2D_Present(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swap_tex, int swap_w, int swap_h,
                       SDL_GPUTexture* original_tex, int orig_w, int orig_h) {
#ifdef __ANDROID__
    Port_Android_SetPortraitViewport(swap_h > swap_w);
#endif
    const Hd2dConfig* cfg = Hd2d_Config_Get();
    if (!cfg || !cfg->enabled || cfg->render_mode == HD2D_MODE_ORIGINAL) {
        sTelemetry.active = false;
        sTelemetry.diorama_active = false;
        return false;
    }
    if (!cmd || !swap_tex || !original_tex || swap_w <= 0 || swap_h <= 0) {
        sTelemetry.active = false;
        sTelemetry.diorama_active = false;
        return false;
    }
    if (!sGpu.ready && !EnsureInit()) {
        sTelemetry.active = false;
        sTelemetry.diorama_active = false;
        return false;
    }

    const int wantLogW = std::max(1, virtuappu_mode1_frame_width());
    int wantLogH = MODE1_GBA_HEIGHT;
    int portraitCamY0 = -1;
    int portraitBandY0 = 0;
    const int roomScrollX = std::max(0, (int)(gRoomControls.scroll_x - gRoomControls.origin_x));
    const int roomScrollY = std::max(0, (int)(gRoomControls.scroll_y - gRoomControls.origin_y));
#ifdef __ANDROID__
    if (swap_h > swap_w && cfg->portrait_layout_mode == 0 && cfg->render_mode == HD2D_MODE_MIRAGE &&
        cfg->debug_view == HD2D_DEBUG_FINAL && !cfg->split_screen && Hd2d_Diorama_IsApplicable() &&
        gRoomControls.height > MODE1_GBA_HEIGHT && sGpu.cpu_mrt_xfer != nullptr) {
        const int wantH = (int)((float)wantLogW * (float)swap_h / (float)std::max(1, swap_w) + 0.5f);
        const int maxH = std::min(Hd2dGpuState::kMaxPortraitH, (int)gRoomControls.height);
        wantLogH = std::clamp(wantH, (int)MODE1_GBA_HEIGHT, maxH) & ~1;
        if (wantLogH > (int)MODE1_GBA_HEIGHT) {
            portraitCamY0 =
                std::clamp(roomScrollY - (wantLogH - (int)MODE1_GBA_HEIGHT) / 2, 0,
                           std::max(0, (int)gRoomControls.height - wantLogH));
            portraitBandY0 = std::clamp(roomScrollY - portraitCamY0, 0, wantLogH - (int)MODE1_GBA_HEIGHT);
        }
    }
#endif
    /* NEVER release/recreate Vulkan textures inside an open command buffer (causes
     * Arm Mali-G615 freeze!). PrepareTargetsBeforeCmd() handles all resizes safely
     * before SDL_AcquireGPUCommandBuffer(); here we only bootstrap if targets are null,
     * otherwise render with the active targets for this one transition frame. */
    if (!sGpu.world_color || !sGpu.light_tex || !sGpu.bloom_down[0]) {
        if (!EnsureTargets(wantLogW, wantLogH, cfg->preset)) {
            sTelemetry.active = false;
            return false;
        }
    }
    const int logW = sGpu.log_w;
    const int logH = sGpu.log_h;
    if (logH <= (int)MODE1_GBA_HEIGHT) {
        portraitCamY0 = -1;
        portraitBandY0 = 0;
    } else if (logH != wantLogH) {
        portraitCamY0 = std::clamp(roomScrollY - (logH - (int)MODE1_GBA_HEIGHT) / 2, 0,
                                   std::max(0, (int)gRoomControls.height - logH));
        portraitBandY0 = std::clamp(roomScrollY - portraitCamY0, 0, logH - (int)MODE1_GBA_HEIGHT);
    }

    const uint64_t nowNs = SDL_GetTicksNS();
    float dtSec = 1.0f / 60.0f;
    if (sGpu.last_tick_ns != 0 && nowNs > sGpu.last_tick_ns) {
        dtSec = (float)(nowNs - sGpu.last_tick_ns) * 1e-9f;
    }
    sGpu.last_tick_ns = nowNs;
#ifdef __ANDROID__
    {
        static float sSmoothFtMs = 16.6f;
        const float instMs = std::clamp(dtSec * 1000.0f, 0.5f, 200.0f);
        sSmoothFtMs = sSmoothFtMs * 0.88f + instMs * 0.12f;
        const float smoothFps = 1000.0f / std::max(sSmoothFtMs, 0.4f);
        const char* hdrName = (sGpu.hdr_fmt == SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT) ? "RGBA16F"
                            : (sGpu.hdr_fmt == SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT)   ? "R11G11B10F"
                                                                                         : "RGBA8";
        const char* gpuDrv = SDL_GetGPUDeviceDriver(sGpu.dev);
        Port_Android_UpdateTelemetry(smoothFps, sSmoothFtMs, sWorld.biome, cfg->render_mode,
                                     gpuDrv ? gpuDrv : "Vulkan 1.1", hdrName);
    }
#endif

    /* Optional final Screen Filter pass (CRT / LCD Grid / Handheld / Scanlines / Vignette):
     * 100% real GPU bypass when disabled or preset == 0 (zero extra texture, zero extra pass!). */
    const bool useScreenFilter = cfg->screen_filter_enabled && cfg->screen_filter_preset > 0 &&
                                 cfg->screen_filter_intensity > 0.005f && sGpu.pipe_screen_filter != nullptr;
    SDL_GPUTexture* finalTarget = swap_tex;
    if (useScreenFilter && sGpu.filter_src_tex && sGpu.filter_w == swap_w && sGpu.filter_h == swap_h) {
        finalTarget = sGpu.filter_src_tex;
    }

    auto finishWithOptionalFilter = [&](bool renderedOk) -> bool {
        if (!renderedOk) {
            return false;
        }
        if (useScreenFilter && finalTarget == sGpu.filter_src_tex && sGpu.filter_src_tex) {
            struct ScreenFilterUbo {
                float sizeAndLogical[4];
                float filterCore[4];
                float filterDetail[4];
            } fu{};
            fu.sizeAndLogical[0] = (float)swap_w;
            fu.sizeAndLogical[1] = (float)swap_h;
            fu.sizeAndLogical[2] = (float)logW;
            fu.sizeAndLogical[3] = (float)logH;
            fu.filterCore[0] = (float)cfg->screen_filter_preset;
            fu.filterCore[1] = cfg->screen_filter_intensity;
            fu.filterCore[2] = cfg->screen_filter_scanlines;
            fu.filterCore[3] = cfg->screen_filter_curvature;
            fu.filterDetail[0] = cfg->screen_filter_lcd_grid;
            fu.filterDetail[1] = cfg->screen_filter_sharpness;

            SDL_GPUColorTargetInfo fct;
            SDL_zero(fct);
            fct.texture = swap_tex;
            fct.load_op = SDL_GPU_LOADOP_DONT_CARE;
            fct.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPUTextureSamplerBinding fbind = { sGpu.filter_src_tex, sGpu.sampler_linear };
            SDL_GPURenderPass* frp = SDL_BeginGPURenderPass(cmd, &fct, 1, nullptr);
            SDL_GPUViewport fvp = { 0.0f, 0.0f, (float)swap_w, (float)swap_h, 0.0f, 1.0f };
            SDL_SetGPUViewport(frp, &fvp);
            SDL_BindGPUGraphicsPipeline(frp, sGpu.pipe_screen_filter);
            SDL_BindGPUFragmentSamplers(frp, 0, &fbind, 1);
            SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof(fu));
            SDL_DrawGPUPrimitives(frp, 4, 1, 0, 0);
            SDL_EndGPURenderPass(frp);
        }
        return true;
    };

    /* Collect read-only C-side world snapshot + simulate native HD particles. */
    Hd2d_World_Collect(&sWorld, logW, MODE1_GBA_HEIGHT, dtSec);
    int activeParticles = 0;
    const int particleVerts =
        Hd2d_Particles_UpdateAndBuild(&sWorld, cfg, logW, MODE1_GBA_HEIGHT, dtSec, sGpu.particle_cpu, &activeParticles);

    /* Resolve optional external HD Texture/Material pack overrides. */
    const Hd2dPackGpuBindings pack = Hd2d_Pack_Resolve(sGpu.dev, cmd, sWorld.area_id, sWorld.tileset_id);

    /* Update live UI telemetry. */
    sTelemetry.active = true;
    sTelemetry.is_gameplay = sWorld.is_gameplay;
    sTelemetry.hud_isolated = sWorld.hud_isolated;
    sTelemetry.biome = sWorld.biome;
    sTelemetry.area_id = sWorld.area_id;
    sTelemetry.room_id = sWorld.room_id;
    sTelemetry.light_count = sWorld.light_count;
    sTelemetry.particle_count = activeParticles;
    sTelemetry.darkness = sWorld.darkness;
    sTelemetry.effect_weight = sWorld.effect_weight;
    sTelemetry.logical_w = logW;
    sTelemetry.logical_h = logH;
    sTelemetry.light_w = sGpu.light_w;
    sTelemetry.light_h = sGpu.light_h;

    /* Fast menu/title/file-select bypass: when outside gameplay (effect_weight == 0),
     * skip MRT + Diorama passes completely (60 FPS in menus on all GPUs!). */
    const bool menuFastPath =
        (!sWorld.is_gameplay && sWorld.effect_weight <= 0.001f) &&
        cfg->debug_view == HD2D_DEBUG_FINAL;

    if (!sGpu.targets_cleared) {
        auto clearTex = [&](SDL_GPUTexture* tex) {
            if (!tex) return;
            SDL_GPUColorTargetInfo cti{};
            cti.texture = tex;
            cti.clear_color = { 0.0f, 0.0f, 0.0f, 0.0f };
            cti.load_op = SDL_GPU_LOADOP_CLEAR;
            cti.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* r = SDL_BeginGPURenderPass(cmd, &cti, 1, nullptr);
            if (r) SDL_EndGPURenderPass(r);
        };
        clearTex(sGpu.world_color);
        clearTex(sGpu.world_meta);
        clearTex(sGpu.hud_color);
        clearTex(sGpu.normal_rough);
        clearTex(sGpu.surface_aux);
        clearTex(sGpu.world_styled);
        clearTex(sGpu.light_tex);
        clearTex(sGpu.bloom_up[0]);
        sGpu.targets_cleared = true;
    }

    if (!menuFastPath) {
        const uint64_t tProf0 = SDL_GetTicksNS();
        /* Use fast CPU-MRT builder on entry-level mobile GPUs (Adreno 600-619 / Mi A3)
         * AND whenever Native Expanded Portrait (logH > 160) renders full vertical room strips! */
        const bool wantCpuMrt = (sGpu.low_end_mobile || logH > MODE1_GBA_HEIGHT);
        const bool usedCpuMrt =
            (wantCpuMrt && sGpu.cpu_mrt_xfer != nullptr &&
             BuildAndUploadCpuMrtFrame(cmd, logW, logH, portraitBandY0, roomScrollX,
                                       portraitCamY0 >= 0 ? portraitCamY0 : roomScrollY, particleVerts));
        const uint64_t tProf1 = SDL_GetTicksNS();
        if (!usedCpuMrt) {
            /* Upload PPU SSBOs + OccluderTex + MaterialMapTex + Particle VB in one copy pass. */
            RasterParamsUbo rasterParams;
            if (!UploadFrameGpuData(cmd, logW, logH, particleVerts, rasterParams)) {
                sTelemetry.active = false;
                return false;
            }

            /* =========================================================================
             * PASS 1: Zero-Readback MRT PPU (W x 160 -> WorldColor, WorldMeta, HudColor)
             * ========================================================================= */
            {
                MrtParamsUbo mrtParams;
                std::memcpy(mrtParams.hudOamMask, sWorld.hud_oam_mask, sizeof(mrtParams.hudOamMask));
                std::memcpy(mrtParams.emissiveOamMask, sWorld.emissive_oam_mask, sizeof(mrtParams.emissiveOamMask));
                std::memcpy(mrtParams.decalOamMask, sWorld.decal_oam_mask, sizeof(mrtParams.decalOamMask));
                mrtParams.mrtFlags[0] = sWorld.hud_isolated ? 1u : 0u;
                /* Preserve Capcom's native GBA clouds in Hyrule Field/Town pre-HUD! */
                mrtParams.mrtFlags[1] = (sWorld.suppress_dark_veil ? 1u : 0u);
                mrtParams.mrtFlags[2] = Port_PPU_ColorCorrectionEnabled() ? 1u : 0u;
                mrtParams.mrtFlags[3] = sWorld.is_gameplay ? 1u : 0u;

                SDL_GPUColorTargetInfo targets[3];
                SDL_zero(targets);
                targets[0].texture = sGpu.world_color;
                targets[0].load_op = SDL_GPU_LOADOP_DONT_CARE;
                targets[0].store_op = SDL_GPU_STOREOP_STORE;
                targets[1].texture = sGpu.world_meta;
                targets[1].load_op = SDL_GPU_LOADOP_DONT_CARE;
                targets[1].store_op = SDL_GPU_STOREOP_STORE;
                targets[2].texture = sGpu.hud_color;
                targets[2].load_op = SDL_GPU_LOADOP_DONT_CARE;
                targets[2].store_op = SDL_GPU_STOREOP_STORE;

                SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, targets, 3, nullptr);
                SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_mrt);
                SDL_PushGPUFragmentUniformData(cmd, 0, &rasterParams, sizeof(rasterParams));
                SDL_PushGPUFragmentUniformData(cmd, 1, &mrtParams, sizeof(mrtParams));
                SDL_BindGPUFragmentStorageBuffers(rp, 0, sGpu.ssbo, SSBO_SLOT_COUNT);
                SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
                SDL_EndGPURenderPass(rp);
            }
        }

        /* =========================================================================
         * 2.5D DIORAMA MIRAGE (Pokemon Style) & EXTRUDED MODE
         * ========================================================================= */
        if ((cfg->render_mode == HD2D_MODE_MIRAGE || cfg->render_mode == HD2D_MODE_DIORAMA) &&
            cfg->debug_view == HD2D_DEBUG_FINAL && Hd2d_Diorama_IsApplicable()) {
            Hd2dDioramaSharedGpu shared{};
            shared.dev = sGpu.dev;
            shared.swap_fmt = sGpu.swap_fmt;
            shared.hdr_fmt = sGpu.hdr_fmt;
            shared.bloom_fmt = sGpu.bloom_fmt;
            shared.vert_quad = sGpu.vert_quad;
            shared.pipe_bloom_down = sGpu.pipe_bloom_down;
            shared.pipe_bloom_up = sGpu.pipe_bloom_up;
            shared.pipe_particle = sGpu.pipe_particle;
            shared.sampler_nearest = sGpu.sampler_nearest;
            shared.sampler_linear = sGpu.sampler_linear;
            shared.low_end_mobile = sGpu.low_end_mobile;

            if (Hd2d_Diorama_Render(cmd, shared, finalTarget, swap_w, swap_h, original_tex, sGpu.world_color,
                                    sGpu.world_meta, sGpu.mat_tex, sGpu.hud_color, sGpu.occ_tex, sGpu.particle_vb,
                                    particleVerts, logW, logH, portraitCamY0, &sWorld, cfg)) {
                const uint64_t tProf2 = SDL_GetTicksNS();
                static uint64_t sLastProfLogNs = 0;
                if (Port_Profile_Enabled() && tProf2 - sLastProfLogNs > 2000000000ull) {
                    sLastProfLogNs = tProf2;
                    std::fprintf(stderr, "[hd2d-prof] cpuMrt=%.2fms dioramaRecord=%.2fms frameDt=%.1fms cpuMrtUsed=%d lowEnd=%d preset=%d\n",
                                 (tProf1 - tProf0) * 1e-6, (tProf2 - tProf1) * 1e-6, dtSec * 1000.0f,
                                 usedCpuMrt ? 1 : 0, sGpu.low_end_mobile ? 1 : 0, cfg->preset);
                }
                sTelemetry.diorama_active = true;
                return finishWithOptionalFilter(true);
            }
        }
        sTelemetry.diorama_active = false;

        /* =========================================================================
         * PASS 2: Surface Renewal, Hybrid World-Space Normals & Contact AO (W x 160)
         * ========================================================================= */
        {
            SurfaceParamsUbo sp;
            sp.texelAndStrength[0] = 1.0f / (float)logW;
            sp.texelAndStrength[1] = 1.0f / (float)logH;
            sp.texelAndStrength[2] = cfg->normal_strength_bg;
            sp.texelAndStrength[3] = cfg->normal_strength_obj;
            sp.screenAndOccSize[0] = (float)logW;
            sp.screenAndOccSize[1] = (float)logH;
            sp.screenAndOccSize[2] = (float)HD2D_OCC_W;
            sp.screenAndOccSize[3] = (float)HD2D_OCC_H;
            sp.worldScrollAndOccOff[0] = sWorld.world_scroll_x;
            sp.worldScrollAndOccOff[1] = sWorld.world_scroll_y;
            sp.worldScrollAndOccOff[2] = sWorld.occ_offset_x;
            sp.worldScrollAndOccOff[3] = sWorld.occ_offset_y;
            sp.surfaceFlags[0] = sWorld.micro_tex_amp * cfg->micro_texture_strength;
            sp.surfaceFlags[1] = sWorld.contact_ao_amp * cfg->contact_ao_strength;
            sp.surfaceFlags[2] = cfg->surface_renewal_enabled ? 1.0f : 0.0f;
            sp.surfaceFlags[3] = (float)cfg->preset;
            sp.packWeights[0] = pack.albedo_weight;
            sp.packWeights[1] = pack.normal_weight;
            sp.packWeights[2] = pack.rough_em_weight;
            sp.packWeights[3] = pack.tile_scale;

            SDL_GPUColorTargetInfo targets[2];
            SDL_zero(targets);
            targets[0].texture = sGpu.normal_rough;
            targets[0].load_op = SDL_GPU_LOADOP_DONT_CARE;
            targets[0].store_op = SDL_GPU_STOREOP_STORE;
            targets[1].texture = sGpu.surface_aux;
            targets[1].load_op = SDL_GPU_LOADOP_DONT_CARE;
            targets[1].store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPUTextureSamplerBinding binds[7] = {
                { sGpu.world_color, sGpu.sampler_nearest },
                { sGpu.world_meta, sGpu.sampler_nearest },
                { sGpu.occ_tex, sGpu.sampler_linear },
                { sGpu.mat_tex, sGpu.sampler_nearest },
                { pack.albedo_tex, sGpu.sampler_repeat },
                { pack.normal_tex, sGpu.sampler_repeat },
                { pack.rough_em_tex, sGpu.sampler_repeat },
            };
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, targets, 2, nullptr);
            SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_surface);
            SDL_BindGPUFragmentSamplers(rp, 0, binds, 7);
            SDL_PushGPUFragmentUniformData(cmd, 0, &sp, sizeof(sp));
            SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
            SDL_EndGPURenderPass(rp);
        }

        /* =========================================================================
         * PASS 3: Dynamic 2D Lighting + Raymarched Shadows + Cast Sprite Shadows
         * ========================================================================= */
        {
            const int shadowSteps = (cfg->preset == HD2D_PRESET_LOW) ? 16 : (cfg->preset == HD2D_PRESET_MEDIUM ? 28 : 44);
            LightSceneUbo ls;
            ls.screenAndOccSize[0] = (float)logW;
            ls.screenAndOccSize[1] = (float)logH;
            ls.screenAndOccSize[2] = (float)HD2D_OCC_W;
            ls.screenAndOccSize[3] = (float)HD2D_OCC_H;
            ls.occOffsetAndTime[0] = sWorld.occ_offset_x;
            ls.occOffsetAndTime[1] = sWorld.occ_offset_y;
            ls.occOffsetAndTime[2] = sWorld.time_sec;
            ls.occOffsetAndTime[3] = (float)sWorld.light_count;
            ls.ambientAndInt[0] = sWorld.ambient_rgb[0];
            ls.ambientAndInt[1] = sWorld.ambient_rgb[1];
            ls.ambientAndInt[2] = sWorld.ambient_rgb[2];
            ls.ambientAndInt[3] = cfg->ambient_intensity;
            const float flatAzRad =
                (sWorld.day_night_active ? (sWorld.day_sun_azimuth_deg + (cfg->diorama_sun_azimuth - 33.0f))
                                         : cfg->diorama_sun_azimuth) *
                (3.14159265f / 180.0f);
            const float flatElRad =
                std::clamp(sWorld.day_night_active ? (sWorld.day_sun_elevation_deg + (cfg->diorama_sun_elevation - 42.0f))
                                                   : cfg->diorama_sun_elevation,
                           18.0f, 75.0f) *
                (3.14159265f / 180.0f);
            ls.sunDirAndDynInt[0] = std::cos(flatElRad) * std::cos(flatAzRad);
            ls.sunDirAndDynInt[1] = std::cos(flatElRad) * std::sin(flatAzRad);
            ls.sunDirAndDynInt[2] = std::sin(flatElRad);
            ls.sunDirAndDynInt[3] = cfg->dynamic_light_intensity;
            ls.sunRgbAndShadowStr[0] = sWorld.sun_rgb[0];
            ls.sunRgbAndShadowStr[1] = sWorld.sun_rgb[1];
            ls.sunRgbAndShadowStr[2] = sWorld.sun_rgb[2];
            ls.sunRgbAndShadowStr[3] = cfg->shadow_strength;
            ls.shadowTintAndSteps[0] = sWorld.shadow_tint[0];
            ls.shadowTintAndSteps[1] = sWorld.shadow_tint[1];
            ls.shadowTintAndSteps[2] = sWorld.shadow_tint[2];
            ls.shadowTintAndSteps[3] = (float)shadowSteps;
            ls.presetAndFlags[0] = (float)cfg->preset;
            ls.presetAndFlags[1] = sWorld.darkness;
            ls.presetAndFlags[2] = (float)sWorld.biome;
            ls.presetAndFlags[3] = sWorld.effect_weight;
            ls.featureParams[0] = cfg->lighting_enabled ? 1.0f : 0.0f;
            ls.featureParams[1] = (cfg->cast_sprite_shadows_enabled && cfg->shadow_strength > 0.005f)
                                      ? (sWorld.cast_shadow_opacity * cfg->cast_sprite_shadow_strength *
                                         std::clamp(cfg->shadow_strength / 0.82f, 0.0f, 1.5f))
                                      : 0.0f;
            ls.featureParams[2] = cfg->surface_renewal_enabled ? cfg->specular_strength : 0.0f;
            ls.featureParams[3] = cfg->surface_renewal_enabled ? 1.0f : 0.0f;

            LightArrayUbo la;
            std::memset(&la, 0, sizeof(la));
            if (sWorld.light_count > 0) {
                std::memcpy(la.lights, sWorld.lights, (size_t)sWorld.light_count * sizeof(Hd2dGpuLight));
            }

            SDL_GPUColorTargetInfo ct;
            SDL_zero(ct);
            ct.texture = sGpu.light_tex;
            ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
            ct.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPUTextureSamplerBinding binds[5] = {
                { sGpu.world_color, sGpu.sampler_nearest },
                { sGpu.world_meta, sGpu.sampler_nearest },
                { sGpu.normal_rough, sGpu.sampler_nearest },
                { sGpu.occ_tex, sGpu.sampler_nearest },
                { sGpu.surface_aux, sGpu.sampler_nearest },
            };
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_light);
            SDL_BindGPUFragmentSamplers(rp, 0, binds, 5);
            SDL_PushGPUFragmentUniformData(cmd, 0, &ls, sizeof(ls));
            SDL_PushGPUFragmentUniformData(cmd, 1, &la, sizeof(la));
            SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
            SDL_EndGPURenderPass(rp);
        }

        /* =========================================================================
         * PASS 4: Living Water, Ice, Swamp & Lava + Micro-Albedo Renewal (W x 160)
         * ========================================================================= */
        {
            WaterParamsUbo wp;
            wp.screenAndOccSize[0] = (float)logW;
            wp.screenAndOccSize[1] = (float)logH;
            wp.screenAndOccSize[2] = (float)HD2D_OCC_W;
            wp.screenAndOccSize[3] = (float)HD2D_OCC_H;
            wp.worldScrollAndOccOff[0] = sWorld.world_scroll_x;
            wp.worldScrollAndOccOff[1] = sWorld.world_scroll_y;
            wp.worldScrollAndOccOff[2] = sWorld.occ_offset_x;
            wp.worldScrollAndOccOff[3] = sWorld.occ_offset_y;
            wp.waterAndTime[0] = cfg->water_shader_enabled ? 1.0f : 0.0f;
            wp.waterAndTime[1] = cfg->water_intensity;
            wp.waterAndTime[2] = (cfg->preset == HD2D_PRESET_LOW) ? (cfg->water_reflection_strength * 0.45f)
                                                                  : cfg->water_reflection_strength;
            wp.waterAndTime[3] = sWorld.time_sec;
            wp.packAndBiome[0] = pack.albedo_weight;
            wp.packAndBiome[1] = pack.tile_scale;
            wp.packAndBiome[2] = (float)sWorld.biome;
            wp.packAndBiome[3] = cfg->surface_renewal_enabled ? 1.0f : 0.0f;

            SDL_GPUColorTargetInfo ct;
            SDL_zero(ct);
            ct.texture = sGpu.world_styled;
            ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
            ct.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPUTextureSamplerBinding binds[6] = {
                { sGpu.world_color, sGpu.sampler_nearest },
                { sGpu.world_meta, sGpu.sampler_nearest },
                { sGpu.surface_aux, sGpu.sampler_nearest },
                { sGpu.mat_tex, sGpu.sampler_nearest },
                { sGpu.light_tex, sGpu.sampler_linear },
                { pack.albedo_tex, sGpu.sampler_repeat },
            };
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_water);
            SDL_BindGPUFragmentSamplers(rp, 0, binds, 6);
            SDL_PushGPUFragmentUniformData(cmd, 0, &wp, sizeof(wp));
            SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
            SDL_EndGPURenderPass(rp);
        }

        /* =========================================================================
         * PASS 5: Selective Dual-Kawase Bloom (3 mips Low/Med, 4 mips High)
         * ========================================================================= */
        const int bloomLevels = (cfg->preset >= HD2D_PRESET_HIGH) ? 4 : 3;
        {
            BloomPreUbo bp;
            bp.threshKneeTexel[0] = sWorld.bloom_threshold;
            bp.threshKneeTexel[1] = sWorld.bloom_knee;
            bp.threshKneeTexel[2] = 1.0f / (float)logW;
            bp.threshKneeTexel[3] = 1.0f / (float)logH;

            SDL_GPUColorTargetInfo ct;
            SDL_zero(ct);
            ct.texture = sGpu.bloom_down[0];
            ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
            ct.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPUTextureSamplerBinding binds[3] = {
                { sGpu.world_styled, sGpu.sampler_linear },
                { sGpu.world_meta, sGpu.sampler_nearest },
                { sGpu.light_tex, sGpu.sampler_linear },
            };
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_bloom_pre);
            SDL_BindGPUFragmentSamplers(rp, 0, binds, 3);
            SDL_PushGPUFragmentUniformData(cmd, 0, &bp, sizeof(bp));
            SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
            SDL_EndGPURenderPass(rp);

            for (int i = 1; i < bloomLevels; ++i) {
                KawaseUbo ku;
                ku.halfPixelAndParam[0] = 0.5f / (float)sGpu.bloom_w[i - 1];
                ku.halfPixelAndParam[1] = 0.5f / (float)sGpu.bloom_h[i - 1];
                ku.halfPixelAndParam[2] = 1.25f;
                ku.halfPixelAndParam[3] = 0.0f;

                ct.texture = sGpu.bloom_down[i];
                SDL_GPUTextureSamplerBinding db = { sGpu.bloom_down[i - 1], sGpu.sampler_linear };
                rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
                SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_bloom_down);
                SDL_BindGPUFragmentSamplers(rp, 0, &db, 1);
                SDL_PushGPUFragmentUniformData(cmd, 0, &ku, sizeof(ku));
                SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
                SDL_EndGPURenderPass(rp);
            }

            for (int i = bloomLevels - 2; i >= 0; --i) {
                SDL_GPUTexture* lowerTex = (i == bloomLevels - 2) ? sGpu.bloom_down[i + 1] : sGpu.bloom_up[i + 1];
                KawaseUbo ku;
                ku.halfPixelAndParam[0] = 0.5f / (float)sGpu.bloom_w[i + 1];
                ku.halfPixelAndParam[1] = 0.5f / (float)sGpu.bloom_h[i + 1];
                ku.halfPixelAndParam[2] = 1.15f;
                ku.halfPixelAndParam[3] = 0.65f;

                ct.texture = sGpu.bloom_up[i];
                SDL_GPUTextureSamplerBinding ub[2] = {
                    { lowerTex, sGpu.sampler_linear },
                    { sGpu.bloom_down[i], sGpu.sampler_linear },
                };
                rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
                SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_bloom_up);
                SDL_BindGPUFragmentSamplers(rp, 0, ub, 2);
                SDL_PushGPUFragmentUniformData(cmd, 0, &ku, sizeof(ku));
                SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
                SDL_EndGPURenderPass(rp);
            }
        }
    } else {
        sTelemetry.diorama_active = false;
    }

    /* =========================================================================
     * PASS 6: Final Composite + Native-Res HD Particles -> swap_tex
     * ========================================================================= */
    {
        SDL_FColor clearColor{ 0.0f, 0.0f, 0.0f, 1.0f };
        if (Port_Config_BgFill() == PORT_BG_FILL_SOLID_COLOR) {
            uint8_t r8 = 0, g8 = 0, b8 = 0;
            Port_Config_BgFillColor(&r8, &g8, &b8);
            clearColor = SDL_FColor{ r8 / 255.0f, g8 / 255.0f, b8 / 255.0f, 1.0f };
        }

        int frameX = 0, frameY = 0, frameW = swap_w, frameH = swap_h;
        ComputeViewportRect(swap_w, swap_h, orig_w > 0 ? orig_w : logW, orig_h > 0 ? orig_h : logH, frameX, frameY,
                            frameW, frameH);

#ifdef __ANDROID__
        /* Hardware-blit fast path for menus, title, file-select & clean house interiors:
         * avoids running the 9-sampler 313-line composite ubershader on entry-level mobile GPUs
         * (Adreno 610 jumps from 18 FPS -> 60 FPS with razor-sharp pixel art!). */
        if (menuFastPath) {
            SDL_GPUBlitInfo blit{};
            blit.source.texture = original_tex;
            blit.source.x = 0;
            blit.source.y = 0;
            blit.source.w = (Uint32)(orig_w > 0 ? orig_w : logW);
            blit.source.h = (Uint32)(orig_h > 0 ? orig_h : logH);
            blit.destination.texture = finalTarget;
            blit.destination.x = (Uint32)std::max(0, frameX);
            blit.destination.y = (Uint32)std::max(0, frameY);
            blit.destination.w = (Uint32)std::max(1, frameW);
            blit.destination.h = (Uint32)std::max(1, frameH);
            blit.load_op = SDL_GPU_LOADOP_CLEAR;
            blit.clear_color = clearColor;
            blit.filter = SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(cmd, &blit);
            return finishWithOptionalFilter(true);
        }
#endif

        CompositeUbo cu;
        cu.logicalAndViewport[0] = (float)logW;
        cu.logicalAndViewport[1] = (float)logH;
        cu.logicalAndViewport[2] = (float)frameW;
        cu.logicalAndViewport[3] = (float)frameH;
        cu.occInfo[0] = sWorld.occ_offset_x;
        cu.occInfo[1] = sWorld.occ_offset_y;
        cu.occInfo[2] = (float)HD2D_OCC_W;
        cu.occInfo[3] = (float)HD2D_OCC_H;
        cu.worldScrollAndTime[0] = sWorld.world_scroll_x;
        cu.worldScrollAndTime[1] = sWorld.world_scroll_y;
        cu.worldScrollAndTime[2] = sWorld.time_sec;
        cu.worldScrollAndTime[3] = cfg->tilt_shift_enabled ? cfg->tilt_shift_strength : 0.0f;
        cu.gradingAndBloom[0] = cfg->bloom_enabled ? cfg->bloom_intensity : 0.0f;
        cu.gradingAndBloom[1] = cfg->color_grading;
        cu.gradingAndBloom[2] = sWorld.vignette_strength * cfg->vignette_intensity;
        cu.gradingAndBloom[3] = sWorld.is_clean_interior ? 0.0f : sWorld.effect_weight;
        cu.atmoParams[0] = (cfg->atmosphere_enabled && cfg->preset >= HD2D_PRESET_MEDIUM)
                               ? (sWorld.god_rays_opacity * cfg->god_rays_intensity)
                               : (cfg->atmosphere_enabled ? sWorld.god_rays_opacity * cfg->god_rays_intensity * 0.55f
                                                          : 0.0f);
        cu.atmoParams[1] = cfg->atmosphere_enabled ? (sWorld.fog_opacity * cfg->fog_intensity) : 0.0f;
        cu.atmoParams[2] = cfg->atmosphere_enabled ? 1.0f : 0.0f;
        cu.atmoParams[3] = (float)sWorld.biome;
        cu.fogColorAndDark[0] = sWorld.fog_rgb[0];
        cu.fogColorAndDark[1] = sWorld.fog_rgb[1];
        cu.fogColorAndDark[2] = sWorld.fog_rgb[2];
        cu.fogColorAndDark[3] = sWorld.darkness;
        cu.splitAndDebug[0] = cfg->split_screen ? 1.0f : 0.0f;
        cu.splitAndDebug[1] = cfg->split_pos;
        cu.splitAndDebug[2] = (float)cfg->debug_view;
        cu.splitAndDebug[3] = (float)cfg->preset;

        SDL_GPUColorTargetInfo ct;
        SDL_zero(ct);
        ct.texture = finalTarget;
        ct.clear_color = clearColor;
        ct.load_op = SDL_GPU_LOADOP_CLEAR;
        ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUTextureSamplerBinding binds[9] = {
            { sGpu.world_styled, sGpu.sampler_linear },
            { sGpu.hud_color, sGpu.sampler_linear },
            { sGpu.light_tex, sGpu.sampler_linear },
            { sGpu.bloom_up[0], sGpu.sampler_linear },
            { sGpu.normal_rough, sGpu.sampler_nearest },
            { sGpu.occ_tex, sGpu.sampler_nearest },
            { original_tex, sGpu.sampler_linear },
            { sGpu.surface_aux, sGpu.sampler_nearest },
            { sGpu.mat_tex, sGpu.sampler_nearest },
        };

        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        SDL_GPUViewport vp;
        vp.x = (float)frameX;
        vp.y = (float)frameY;
        vp.w = (float)frameW;
        vp.h = (float)frameH;
        vp.min_depth = 0.0f;
        vp.max_depth = 1.0f;
        SDL_SetGPUViewport(rp, &vp);

        SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_composite);
        SDL_BindGPUFragmentSamplers(rp, 0, binds, 9);
        SDL_PushGPUFragmentUniformData(cmd, 0, &cu, sizeof(cu));
        SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);

        /* Pass 6b: Native-resolution HD 2D Particles (strictly HUD-masked & split-clipped,
         * drawn only in Final view while gameplay is active and not a clean interior). */
        if (particleVerts > 0 && cfg->debug_view == HD2D_DEBUG_FINAL && !sWorld.is_clean_interior &&
            sWorld.effect_weight > 0.01f) {
            ParticleParamsUbo pu;
            pu.logicalAndViewport[0] = (float)logW;
            pu.logicalAndViewport[1] = (float)logH;
            pu.logicalAndViewport[2] = (float)frameW;
            pu.logicalAndViewport[3] = (float)frameH;
            pu.splitAndEffect[0] = cfg->split_screen ? 1.0f : 0.0f;
            pu.splitAndEffect[1] = cfg->split_pos;
            pu.splitAndEffect[2] = sWorld.effect_weight;
            pu.splitAndEffect[3] = 0.0f;

            SDL_GPUBufferBinding vbb;
            SDL_zero(vbb);
            vbb.buffer = sGpu.particle_vb;
            vbb.offset = 0;

            SDL_GPUTextureSamplerBinding pbind = { sGpu.hud_color, sGpu.sampler_linear };
            SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_particle);
            SDL_BindGPUVertexBuffers(rp, 0, &vbb, 1);
            SDL_BindGPUFragmentSamplers(rp, 0, &pbind, 1);
            SDL_PushGPUFragmentUniformData(cmd, 0, &pu, sizeof(pu));
            SDL_DrawGPUPrimitives(rp, (Uint32)particleVerts, 1, 0, 0);
        }

        SDL_EndGPURenderPass(rp);
    }

    return finishWithOptionalFilter(true);
}

#endif /* TMC_GPU_RENDERER */
