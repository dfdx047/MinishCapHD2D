/*
 * port_hd2d.cpp — 5-Pass SDL3 SDL_GPU (Vulkan 1.1 / SPIR-V) HD-2D Remaster Core.
 *
 * Passes:
 *   1. MRT PPU (384x160):      WorldColor, WorldMeta, HudColor (zero CPU readback)
 *   2. Normal Map (384x160):   Procedural 2.5D Scharr normals (BG vs OBJ strength)
 *   3. Lighting + Shadows:     2D dynamic lights (<=64) + 2D raymarched shadows
 *                              over 8x8 OccluderTex with Wall-Face Bias
 *                              (384x160 Low/Med, 768x320 High, RGBA16F)
 *   4. Dual-Kawase Bloom:      Selective emissive/highlight prefilter + 3-4 mip pyramid
 *   5. Final Composite:        Sharp pixel-art upscale + biome grading + pure crisp
 *                              HudColor overlay + 50/50 split-screen + 8 Debug Views
 *
 * Portable across Linux desktop and future Android (arm64-v8a) Vulkan 1.1.
 */

#include "port_hd2d.h"
#include "hd2d_config.h"
#include "hd2d_world.h"

#ifndef TMC_GPU_RENDERER

extern "C" void Port_HD2D_Toggle(void) {}
extern "C" bool Port_HD2D_IsEnabled(void) { return false; }
extern "C" bool Port_HD2D_IsActive(void) { return false; }
extern "C" void Port_HD2D_Shutdown(void) {}

bool Port_HD2D_Present(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swap_tex, int swap_w, int swap_h,
                       SDL_GPUTexture* original_tex, int orig_w, int orig_h) {
    (void)cmd;
    (void)swap_tex;
    (void)swap_w;
    (void)swap_h;
    (void)original_tex;
    (void)orig_w;
    (void)orig_h;
    return false;
}

#else /* TMC_GPU_RENDERER */

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" {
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
static const unsigned char kHd2dNormalFragSpv[] = {
#include "hd2d_normal.frag.spv.h"
};
static const unsigned char kHd2dLightFragSpv[] = {
#include "hd2d_light.frag.spv.h"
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

/* Live telemetry exposed to hd2d_ui.cpp for the F8 HD-2D Remaster panel. */
struct Hd2dLiveTelemetry {
    bool active = false;
    bool gpu_ready = false;
    bool is_gameplay = false;
    bool hud_isolated = false;
    int biome = 0;
    int area_id = 0;
    int room_id = 0;
    int light_count = 0;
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
    uint32_t mrtFlags[4]; /* x=hud_isolated, y=suppress_dark_veil, z=color_correct, w=is_gameplay */
};

struct NormalParamsUbo {
    float texelAndStrength[4];
};

struct LightSceneUbo {
    float screenAndOccSize[4];
    float occOffsetAndTime[4];
    float ambientAndInt[4];
    float sunDirAndDynInt[4];
    float sunRgbAndShadowStr[4];
    float shadowTintAndSteps[4];
    float presetAndFlags[4];
};

struct LightArrayUbo {
    Hd2dGpuLight lights[HD2D_MAX_LIGHTS];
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
    float gradingAndBloom[4];
    float splitAndDebug[4];
};

struct Hd2dGpuState {
    bool init_tried = false;
    bool ready = false;

    SDL_GPUDevice* dev = nullptr;
    SDL_GPUTextureFormat swap_fmt = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTextureFormat hdr_fmt = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;

    SDL_GPUShader* vert_quad = nullptr;
    SDL_GPUShader* frag_mrt = nullptr;
    SDL_GPUShader* frag_normal = nullptr;
    SDL_GPUShader* frag_light = nullptr;
    SDL_GPUShader* frag_bloom_pre = nullptr;
    SDL_GPUShader* frag_bloom_down = nullptr;
    SDL_GPUShader* frag_bloom_up = nullptr;
    SDL_GPUShader* frag_composite = nullptr;

    SDL_GPUGraphicsPipeline* pipe_mrt = nullptr;
    SDL_GPUGraphicsPipeline* pipe_normal = nullptr;
    SDL_GPUGraphicsPipeline* pipe_light = nullptr;
    SDL_GPUGraphicsPipeline* pipe_bloom_pre = nullptr;
    SDL_GPUGraphicsPipeline* pipe_bloom_down = nullptr;
    SDL_GPUGraphicsPipeline* pipe_bloom_up = nullptr;
    SDL_GPUGraphicsPipeline* pipe_composite = nullptr;

    SDL_GPUSampler* sampler_nearest = nullptr;
    SDL_GPUSampler* sampler_linear = nullptr;

    /* 8 SSBOs + single coalesced upload arena (zero CPU readback). */
    SDL_GPUBuffer* ssbo[SSBO_SLOT_COUNT] = {};
    Uint32 ssbo_cap[SSBO_SLOT_COUNT] = {};
    SDL_GPUTransferBuffer* arena = nullptr;
    Uint32 arena_cap = 0;

    /* 8x8 sub-quadrant collision occluder texture (R8_UNORM). */
    SDL_GPUTexture* occ_tex = nullptr;
    SDL_GPUTransferBuffer* occ_xfer = nullptr;

    /* Logical-res targets (W x 160). */
    int log_w = 0;
    int log_h = 0;
    SDL_GPUTexture* world_color = nullptr;
    SDL_GPUTexture* world_meta = nullptr;
    SDL_GPUTexture* hud_color = nullptr;
    SDL_GPUTexture* normal_tex = nullptr;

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

SDL_GPUTexture* CreateTargetTex(SDL_GPUDevice* dev, int w, int h, SDL_GPUTextureFormat fmt, SDL_GPUTextureUsageFlags usage) {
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
    ReleaseTexture(d, sGpu.world_color);
    ReleaseTexture(d, sGpu.world_meta);
    ReleaseTexture(d, sGpu.hud_color);
    ReleaseTexture(d, sGpu.normal_tex);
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
}

bool EnsureSsbo(int slot, Uint32 size) {
    if (size == 0) {
        size = 4;
    }
    if (sGpu.ssbo[slot] && sGpu.ssbo_cap[slot] >= size) {
        return true;
    }
    if (sGpu.ssbo[slot]) {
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
    sGpu.hdr_fmt = SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT, SDL_GPU_TEXTURETYPE_2D,
                                                SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER)
                       ? SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT
                       : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    sGpu.vert_quad = MakeSpirvShader(dev, kHd2dQuadVertSpv, sizeof(kHd2dQuadVertSpv), SDL_GPU_SHADERSTAGE_VERTEX, 0, 0,
                                     0, "hd2d_quad.vert");
    sGpu.frag_mrt = MakeSpirvShader(dev, kHd2dPpuMrtFragSpv, sizeof(kHd2dPpuMrtFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT, 0,
                                    SSBO_SLOT_COUNT, 2, "hd2d_ppu_mrt.frag");
    sGpu.frag_normal = MakeSpirvShader(dev, kHd2dNormalFragSpv, sizeof(kHd2dNormalFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT,
                                       2, 0, 1, "hd2d_normal.frag");
    sGpu.frag_light = MakeSpirvShader(dev, kHd2dLightFragSpv, sizeof(kHd2dLightFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT, 4,
                                      0, 2, "hd2d_light.frag");
    sGpu.frag_bloom_pre = MakeSpirvShader(dev, kHd2dBloomPreFragSpv, sizeof(kHd2dBloomPreFragSpv),
                                          SDL_GPU_SHADERSTAGE_FRAGMENT, 3, 0, 1, "hd2d_bloom_prefilter.frag");
    sGpu.frag_bloom_down = MakeSpirvShader(dev, kHd2dBloomDownFragSpv, sizeof(kHd2dBloomDownFragSpv),
                                           SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0, 1, "hd2d_bloom_down.frag");
    sGpu.frag_bloom_up = MakeSpirvShader(dev, kHd2dBloomUpFragSpv, sizeof(kHd2dBloomUpFragSpv),
                                         SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 0, 1, "hd2d_bloom_up.frag");
    sGpu.frag_composite = MakeSpirvShader(dev, kHd2dCompositeFragSpv, sizeof(kHd2dCompositeFragSpv),
                                          SDL_GPU_SHADERSTAGE_FRAGMENT, 7, 0, 1, "hd2d_composite.frag");

    if (!sGpu.vert_quad || !sGpu.frag_mrt || !sGpu.frag_normal || !sGpu.frag_light || !sGpu.frag_bloom_pre ||
        !sGpu.frag_bloom_down || !sGpu.frag_bloom_up || !sGpu.frag_composite) {
        Port_HD2D_Shutdown();
        sGpu.init_tried = true;
        return false;
    }

    const SDL_GPUTextureFormat mrtFmts[3] = {
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
    };
    const SDL_GPUTextureFormat rgba8 = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

    sGpu.pipe_mrt = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_mrt, mrtFmts, 3, "hd2d_mrt");
    sGpu.pipe_normal = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_normal, &rgba8, 1, "hd2d_normal");
    sGpu.pipe_light = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_light, &sGpu.hdr_fmt, 1, "hd2d_light");
    sGpu.pipe_bloom_pre = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_bloom_pre, &sGpu.hdr_fmt, 1, "hd2d_bloom_pre");
    sGpu.pipe_bloom_down =
        MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_bloom_down, &sGpu.hdr_fmt, 1, "hd2d_bloom_down");
    sGpu.pipe_bloom_up = MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_bloom_up, &sGpu.hdr_fmt, 1, "hd2d_bloom_up");
    sGpu.pipe_composite =
        MakeQuadPipeline(dev, sGpu.vert_quad, sGpu.frag_composite, &sGpu.swap_fmt, 1, "hd2d_composite");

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

    sGpu.occ_tex =
        CreateTargetTex(dev, HD2D_OCC_W, HD2D_OCC_H, SDL_GPU_TEXTUREFORMAT_R8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    {
        SDL_GPUTransferBufferCreateInfo tci;
        SDL_zero(tci);
        tci.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        tci.size = HD2D_OCC_W * HD2D_OCC_H;
        sGpu.occ_xfer = SDL_CreateGPUTransferBuffer(dev, &tci);
    }

    if (!sGpu.pipe_mrt || !sGpu.pipe_normal || !sGpu.pipe_light || !sGpu.pipe_bloom_pre || !sGpu.pipe_bloom_down ||
        !sGpu.pipe_bloom_up || !sGpu.pipe_composite || !sGpu.sampler_nearest || !sGpu.sampler_linear || !sGpu.occ_tex ||
        !sGpu.occ_xfer) {
        Port_HD2D_Shutdown();
        sGpu.init_tried = true;
        return false;
    }

    sGpu.ready = true;
    sTelemetry.gpu_ready = true;
    std::fprintf(stderr, "[hd2d] SDL_GPU 5-pass pipeline ready (SPIR-V Vulkan 1.1, hdr_fmt=%d, swap_fmt=%d)\n",
                 (int)sGpu.hdr_fmt, (int)sGpu.swap_fmt);
    return true;
}

bool EnsureTargets(int logW, int logH, int preset) {
    const int wantLightW = (preset >= HD2D_PRESET_HIGH) ? (logW * 2) : logW;
    const int wantLightH = (preset >= HD2D_PRESET_HIGH) ? (logH * 2) : logH;

    if (sGpu.log_w == logW && sGpu.log_h == logH && sGpu.light_w == wantLightW && sGpu.light_h == wantLightH &&
        sGpu.world_color && sGpu.light_tex && sGpu.bloom_down[0]) {
        return true;
    }

    ReleaseTargets();
    const SDL_GPUTextureUsageFlags rtUsage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;

    sGpu.world_color = CreateTargetTex(sGpu.dev, logW, logH, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, rtUsage);
    sGpu.world_meta = CreateTargetTex(sGpu.dev, logW, logH, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, rtUsage);
    sGpu.hud_color = CreateTargetTex(sGpu.dev, logW, logH, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, rtUsage);
    sGpu.normal_tex = CreateTargetTex(sGpu.dev, logW, logH, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, rtUsage);
    sGpu.light_tex = CreateTargetTex(sGpu.dev, wantLightW, wantLightH, sGpu.hdr_fmt, rtUsage);

    int bw = std::max(4, logW / 2);
    int bh = std::max(4, logH / 2);
    for (int i = 0; i < kMaxBloomLevels; ++i) {
        sGpu.bloom_w[i] = bw;
        sGpu.bloom_h[i] = bh;
        sGpu.bloom_down[i] = CreateTargetTex(sGpu.dev, bw, bh, sGpu.hdr_fmt, rtUsage);
        if (i < kMaxBloomLevels - 1) {
            sGpu.bloom_up[i] = CreateTargetTex(sGpu.dev, bw, bh, sGpu.hdr_fmt, rtUsage);
        }
        bw = std::max(4, bw / 2);
        bh = std::max(4, bh / 2);
    }

    if (!sGpu.world_color || !sGpu.world_meta || !sGpu.hud_color || !sGpu.normal_tex || !sGpu.light_tex ||
        !sGpu.bloom_down[0] || !sGpu.bloom_down[kMaxBloomLevels - 1] || !sGpu.bloom_up[0]) {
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
    int aspW = fbW;
    int aspH = fbH;
    switch (Port_Config_AspectMode()) {
        case PORT_ASPECT_WIDESCREEN_16_9:
            aspW = 16;
            aspH = 9;
            break;
        case PORT_ASPECT_ULTRAWIDE_21_9:
            aspW = 21;
            aspH = 9;
            break;
        case PORT_ASPECT_SUPER_ULTRAWIDE_32_9:
            aspW = 32;
            aspH = 9;
            break;
        case PORT_ASPECT_NATIVE_3_2:
        default:
            aspW = swapW;
            aspH = swapH;
            break;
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
}

struct PendingUpload {
    int slot;
    const void* src;
    Uint32 size;
    Uint32 off;
};

bool UploadPpuAndOccluder(SDL_GPUCommandBuffer* cmd, int logW, int logH, RasterParamsUbo& outRasterParams) {
    /* Rewind HDMA, run CPU sequential prepare (identical to port_ppu.cpp),
     * then rewind HDMA again so the next tick sees a clean channel state. */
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

    sGpu.aff_scratch.assign((size_t)logH * 2u, 0);
    if (affine) {
        for (int y = 0; y < logH; ++y) {
            sGpu.aff_scratch[(size_t)y * 2u + 0u] = sGpu.aff_ref_x[y];
            sGpu.aff_scratch[(size_t)y * 2u + 1u] = sGpu.aff_ref_y[y];
        }
    }

    sGpu.cull_scratch.assign((size_t)logH * PORT_GPU_OBJ_CULL_STRIDE, 0);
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

    void* occMapped = SDL_MapGPUTransferBuffer(sGpu.dev, sGpu.occ_xfer, /*cycle=*/true);
    if (occMapped) {
        std::memcpy(occMapped, sWorld.occluder, sizeof(sWorld.occluder));
        SDL_UnmapGPUTransferBuffer(sGpu.dev, sGpu.occ_xfer);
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

} // namespace

extern "C" void Port_HD2D_Toggle(void) {
    Hd2dConfig* cfg = Hd2d_Config_GetMutable();
    cfg->enabled = !cfg->enabled;
    Hd2d_Config_Save();
    if (cfg->enabled) {
        Hd2d_World_ResetSmoothing();
    }
    Port_DebugMenu_ToastFromExternal(cfg->enabled ? "HD-2D Remaster: ON" : "HD-2D Remaster: OFF (Original)");
}

extern "C" bool Port_HD2D_IsEnabled(void) {
    return Hd2d_Config_Get()->enabled;
}

extern "C" bool Port_HD2D_IsActive(void) {
    return sTelemetry.active;
}

extern "C" void Port_HD2D_Shutdown(void) {
    SDL_GPUDevice* d = sGpu.dev;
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
        if (sGpu.occ_xfer) {
            SDL_ReleaseGPUTransferBuffer(d, sGpu.occ_xfer);
            sGpu.occ_xfer = nullptr;
        }
        ReleaseTexture(d, sGpu.occ_tex);
        if (sGpu.sampler_nearest) {
            SDL_ReleaseGPUSampler(d, sGpu.sampler_nearest);
            sGpu.sampler_nearest = nullptr;
        }
        if (sGpu.sampler_linear) {
            SDL_ReleaseGPUSampler(d, sGpu.sampler_linear);
            sGpu.sampler_linear = nullptr;
        }
        auto relPipe = [d](SDL_GPUGraphicsPipeline*& p) {
            if (p) {
                SDL_ReleaseGPUGraphicsPipeline(d, p);
                p = nullptr;
            }
        };
        auto relShader = [d](SDL_GPUShader*& s) {
            if (s) {
                SDL_ReleaseGPUShader(d, s);
                s = nullptr;
            }
        };
        relPipe(sGpu.pipe_mrt);
        relPipe(sGpu.pipe_normal);
        relPipe(sGpu.pipe_light);
        relPipe(sGpu.pipe_bloom_pre);
        relPipe(sGpu.pipe_bloom_down);
        relPipe(sGpu.pipe_bloom_up);
        relPipe(sGpu.pipe_composite);
        relShader(sGpu.vert_quad);
        relShader(sGpu.frag_mrt);
        relShader(sGpu.frag_normal);
        relShader(sGpu.frag_light);
        relShader(sGpu.frag_bloom_pre);
        relShader(sGpu.frag_bloom_down);
        relShader(sGpu.frag_bloom_up);
        relShader(sGpu.frag_composite);
    }
    sGpu.dev = nullptr;
    sGpu.ready = false;
    sGpu.init_tried = false;
    sTelemetry.active = false;
    sTelemetry.gpu_ready = false;
}

bool Port_HD2D_Present(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swap_tex, int swap_w, int swap_h,
                       SDL_GPUTexture* original_tex, int orig_w, int orig_h) {
    const Hd2dConfig* cfg = Hd2d_Config_Get();
    if (!cfg || !cfg->enabled) {
        sTelemetry.active = false;
        return false;
    }
    if (!cmd || !swap_tex || !original_tex || swap_w <= 0 || swap_h <= 0) {
        sTelemetry.active = false;
        return false;
    }
    if (!EnsureInit()) {
        sTelemetry.active = false;
        return false;
    }

    const int logW = std::max(1, virtuappu_mode1_frame_width());
    const int logH = MODE1_GBA_HEIGHT;
    if (!EnsureTargets(logW, logH, cfg->preset)) {
        sTelemetry.active = false;
        return false;
    }

    /* Frame delta time for smooth biome ambient transitions and flicker. */
    const uint64_t nowNs = SDL_GetTicksNS();
    float dtSec = 1.0f / 60.0f;
    if (sGpu.last_tick_ns != 0 && nowNs > sGpu.last_tick_ns) {
        dtSec = (float)(nowNs - sGpu.last_tick_ns) * 1e-9f;
    }
    sGpu.last_tick_ns = nowNs;

    /* Collect read-only C-side world snapshot (biome, lights, occluder, OAM masks). */
    Hd2d_World_Collect(&sWorld, logW, logH, dtSec);

    /* Update live UI telemetry. */
    sTelemetry.active = true;
    sTelemetry.is_gameplay = sWorld.is_gameplay;
    sTelemetry.hud_isolated = sWorld.hud_isolated;
    sTelemetry.biome = sWorld.biome;
    sTelemetry.area_id = sWorld.area_id;
    sTelemetry.room_id = sWorld.room_id;
    sTelemetry.light_count = sWorld.light_count;
    sTelemetry.darkness = sWorld.darkness;
    sTelemetry.effect_weight = sWorld.effect_weight;
    sTelemetry.logical_w = logW;
    sTelemetry.logical_h = logH;
    sTelemetry.light_w = sGpu.light_w;
    sTelemetry.light_h = sGpu.light_h;

    /* Upload PPU SSBOs + 8x8 OccluderTex in one coalesced GPU copy pass. */
    RasterParamsUbo rasterParams;
    if (!UploadPpuAndOccluder(cmd, logW, logH, rasterParams)) {
        sTelemetry.active = false;
        return false;
    }

    /* =========================================================================
     * PASS 1: Zero-Readback MRT PPU (logW x 160 -> WorldColor, WorldMeta, HudColor)
     * ========================================================================= */
    {
        MrtParamsUbo mrtParams;
        std::memcpy(mrtParams.hudOamMask, sWorld.hud_oam_mask, sizeof(mrtParams.hudOamMask));
        std::memcpy(mrtParams.emissiveOamMask, sWorld.emissive_oam_mask, sizeof(mrtParams.emissiveOamMask));
        std::memcpy(mrtParams.decalOamMask, sWorld.decal_oam_mask, sizeof(mrtParams.decalOamMask));
        mrtParams.mrtFlags[0] = sWorld.hud_isolated ? 1u : 0u;
        mrtParams.mrtFlags[1] = sWorld.suppress_dark_veil ? 1u : 0u;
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

    /* =========================================================================
     * PASS 2: Procedural 2.5D Normal Map (logW x 160)
     * ========================================================================= */
    {
        NormalParamsUbo np;
        np.texelAndStrength[0] = 1.0f / (float)logW;
        np.texelAndStrength[1] = 1.0f / (float)logH;
        np.texelAndStrength[2] = cfg->normal_strength_bg;
        np.texelAndStrength[3] = cfg->normal_strength_obj;

        SDL_GPUColorTargetInfo ct;
        SDL_zero(ct);
        ct.texture = sGpu.normal_tex;
        ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
        ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUTextureSamplerBinding binds[2] = {
            { sGpu.world_color, sGpu.sampler_nearest },
            { sGpu.world_meta, sGpu.sampler_nearest },
        };
        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_normal);
        SDL_BindGPUFragmentSamplers(rp, 0, binds, 2);
        SDL_PushGPUFragmentUniformData(cmd, 0, &np, sizeof(np));
        SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
        SDL_EndGPURenderPass(rp);
    }

    /* =========================================================================
     * PASS 3: Dynamic 2D Lighting + 2D Raymarched Shadows (RGBA16F)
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
        ls.sunDirAndDynInt[0] = sWorld.sun_dir[0];
        ls.sunDirAndDynInt[1] = sWorld.sun_dir[1];
        ls.sunDirAndDynInt[2] = sWorld.sun_dir[2];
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

        SDL_GPUTextureSamplerBinding binds[4] = {
            { sGpu.world_color, sGpu.sampler_nearest },
            { sGpu.world_meta, sGpu.sampler_nearest },
            { sGpu.normal_tex, sGpu.sampler_nearest },
            { sGpu.occ_tex, sGpu.sampler_nearest },
        };
        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_light);
        SDL_BindGPUFragmentSamplers(rp, 0, binds, 4);
        SDL_PushGPUFragmentUniformData(cmd, 0, &ls, sizeof(ls));
        SDL_PushGPUFragmentUniformData(cmd, 1, &la, sizeof(la));
        SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
        SDL_EndGPURenderPass(rp);
    }

    /* =========================================================================
     * PASS 4: Selective Dual-Kawase Bloom (3 mips Low/Med, 4 mips High)
     * ========================================================================= */
    const int bloomLevels = (cfg->preset >= HD2D_PRESET_HIGH) ? 4 : 3;
    {
        /* 4a: Prefilter -> bloom_down[0] */
        BloomPreUbo bp;
        bp.threshKneeTexel[0] = 1.05f;
        bp.threshKneeTexel[1] = 0.35f;
        bp.threshKneeTexel[2] = 1.0f / (float)logW;
        bp.threshKneeTexel[3] = 1.0f / (float)logH;

        SDL_GPUColorTargetInfo ct;
        SDL_zero(ct);
        ct.texture = sGpu.bloom_down[0];
        ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
        ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUTextureSamplerBinding binds[3] = {
            { sGpu.world_color, sGpu.sampler_linear },
            { sGpu.world_meta, sGpu.sampler_nearest },
            { sGpu.light_tex, sGpu.sampler_linear },
        };
        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(rp, sGpu.pipe_bloom_pre);
        SDL_BindGPUFragmentSamplers(rp, 0, binds, 3);
        SDL_PushGPUFragmentUniformData(cmd, 0, &bp, sizeof(bp));
        SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
        SDL_EndGPURenderPass(rp);

        /* 4b: Dual-Kawase Downsample chain */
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

        /* 4c: Dual-Kawase Upsample + Combine chain -> bloom_up[0] */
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

    /* =========================================================================
     * PASS 5: Final Composite -> swap_tex (with pure HUD overlay & split-screen)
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

        CompositeUbo cu;
        cu.logicalAndViewport[0] = (float)logW;
        cu.logicalAndViewport[1] = (float)logH;
        cu.logicalAndViewport[2] = (float)frameW;
        cu.logicalAndViewport[3] = (float)frameH;
        cu.occInfo[0] = sWorld.occ_offset_x;
        cu.occInfo[1] = sWorld.occ_offset_y;
        cu.occInfo[2] = (float)HD2D_OCC_W;
        cu.occInfo[3] = (float)HD2D_OCC_H;
        cu.gradingAndBloom[0] = cfg->bloom_intensity;
        cu.gradingAndBloom[1] = cfg->color_grading;
        cu.gradingAndBloom[2] = sWorld.vignette_strength;
        cu.gradingAndBloom[3] = sWorld.effect_weight;
        cu.splitAndDebug[0] = cfg->split_screen ? 1.0f : 0.0f;
        cu.splitAndDebug[1] = cfg->split_pos;
        cu.splitAndDebug[2] = (float)cfg->debug_view;
        cu.splitAndDebug[3] = (float)sWorld.biome;

        SDL_GPUColorTargetInfo ct;
        SDL_zero(ct);
        ct.texture = swap_tex;
        ct.clear_color = clearColor;
        ct.load_op = SDL_GPU_LOADOP_CLEAR;
        ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUTextureSamplerBinding binds[7] = {
            { sGpu.world_color, sGpu.sampler_linear },
            { sGpu.hud_color, sGpu.sampler_linear },
            { sGpu.light_tex, sGpu.sampler_linear },
            { sGpu.bloom_up[0], sGpu.sampler_linear },
            { sGpu.normal_tex, sGpu.sampler_nearest },
            { sGpu.occ_tex, sGpu.sampler_nearest },
            { original_tex, sGpu.sampler_linear },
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
        SDL_BindGPUFragmentSamplers(rp, 0, binds, 7);
        SDL_PushGPUFragmentUniformData(cmd, 0, &cu, sizeof(cu));
        SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
        SDL_EndGPURenderPass(rp);
    }

    return true;
}

#endif /* TMC_GPU_RENDERER */
