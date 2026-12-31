// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

/*
 * hd2d_diorama.cpp — 5-Pass 2.5D Diorama SDL_GPU (Vulkan 1.1 / SPIR-V) Pipeline.
 *
 * Passes:
 *   A. Shadow Map 3D (1024/2048 depth-only, texel-snapped ortho, alpha-cutout)
 *   B. 3D Diorama Lit Scene (RGBA16F + Depth, live VRAM/Maps/Pal decoding, PCF 3x3,
 *      warm sunlit highlights + cool slate-blue shadows, Contact AO, <=64 3D point
 *      lights, Living Water/Ice/Swamp/Lava, Wall-Fade dither, Tilt-Shift CoC in .a)
 *   C. Dual-Kawase Sun Bloom (3-4 mips)
 *   D. 2-Pass Separable Tilt-Shift Bokeh DoF (half-res Low/Med, 0.75x High)
 *   E. Final Composite + 50/50 Split-Screen + 100% Pure 2D HudColor + HD Particles
 */

#include "hd2d_diorama.h"

#ifdef TMC_GPU_RENDERER

#include "hd2d_config.h"
#include "hd2d_particles.h"
#include "hd2d_world.h"
#include "../port_runtime_config.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

extern "C" {
#define this this_ptr
#include "global.h"
#include "area.h"
#include "entity.h"
#include "game.h"
#include "main.h"
#include "map.h"
#include "player.h"
#include "room.h"
#include "screen.h"
#include "tiles.h"
#undef this
#include "cpu/mode1.h"
#include "port_gba_mem.h"
#include "port_ppu.h"
#include "port_runtime_config.h"
#include "port_voxel.h"
#include "port_widescreen.h"
extern u16 gMapDataBottomSpecial[0x4000];
extern u16 gMapDataTopSpecial[0x4000];
}

static const unsigned char kDioramaShadowVertSpv[] = {
#include "hd2d_diorama_shadow.vert.spv.h"
};
static const unsigned char kDioramaShadowFragSpv[] = {
#include "hd2d_diorama_shadow.frag.spv.h"
};
static const unsigned char kDioramaSceneVertSpv[] = {
#include "hd2d_diorama_scene.vert.spv.h"
};
static const unsigned char kDioramaSceneFragSpv[] = {
#include "hd2d_diorama_scene.frag.spv.h"
};
static const unsigned char kMirageSceneVertSpv[] = {
#include "hd2d_mirage_scene.vert.spv.h"
};
static const unsigned char kMirageSceneFragSpv[] = {
#include "hd2d_mirage_scene.frag.spv.h"
};
static const unsigned char kMirageMobileFragSpv[] = {
#include "hd2d_mirage_mobile.frag.spv.h"
};
static const unsigned char kDioramaBloomPreFragSpv[] = {
#include "hd2d_diorama_bloom_pre.frag.spv.h"
};
static const unsigned char kDioramaDofFragSpv[] = {
#include "hd2d_diorama_dof.frag.spv.h"
};
static const unsigned char kDioramaCompFragSpv[] = {
#include "hd2d_diorama_composite.frag.spv.h"
};
static const unsigned char kDioramaCompMobileFragSpv[] = {
#include "hd2d_diorama_comp_mobile.frag.spv.h"
};

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kBaseTopLayerLift = 16.0f;
constexpr int kDefaultWallTiles = 2;
constexpr int kMaxProps = 256;
constexpr int kMaxBloomLevels = 4;

constexpr Uint32 kVramBytes = 0x18000;
constexpr Uint32 kMapBytes = 0x8000;
constexpr Uint32 kPalBytes = 512 * 4;
constexpr Uint32 kBgAuxBytes = MODE1_GBA_WIDTH * 480 * 4;

/* 48-byte 3D vertex matching hd2d_diorama_{shadow,scene}.vert */
struct DioramaVert {
    float pos[3];
    float norm[3];
    float uv[2];
    Uint32 p[4];
};
static_assert(sizeof(DioramaVert) == 48, "DioramaVert layout mismatch");

/* Room mesh capacity: closed boxes (front/back/top/sides) + outdoor edge margin. */
constexpr int kMaxMapVerts = (64 * 64 * 10 + 112 * 112 * 2) * 6;
constexpr int kMaxDynVerts = 6 * 512;

struct Mat4 {
    float m[16];
};

Mat4 Mul(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int c = 0; c < 4; ++c)
        for (int rr = 0; rr < 4; ++rr) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k)
                s += a.m[k * 4 + rr] * b.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
    return r;
}

Mat4 LookAt(const float eye[3], const float at[3], const float upHint[3]) {
    float f[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
    float fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (fl < 1e-5f) fl = 1.0f;
    for (float& v : f) v /= fl;

    float s[3] = {
        f[1] * upHint[2] - f[2] * upHint[1],
        f[2] * upHint[0] - f[0] * upHint[2],
        f[0] * upHint[1] - f[1] * upHint[0],
    };
    float sl = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    if (sl < 1e-5f) {
        s[0] = 1.0f; s[1] = 0.0f; s[2] = 0.0f;
    } else {
        for (float& v : s) v /= sl;
    }

    float u[3] = {
        s[1] * f[2] - s[2] * f[1],
        s[2] * f[0] - s[0] * f[2],
        s[0] * f[1] - s[1] * f[0],
    };

    Mat4 r{};
    r.m[0] = s[0]; r.m[4] = s[1]; r.m[8] = s[2];
    r.m[1] = u[0]; r.m[5] = u[1]; r.m[9] = u[2];
    r.m[2] = -f[0]; r.m[6] = -f[1]; r.m[10] = -f[2];
    r.m[12] = -(s[0] * eye[0] + s[1] * eye[1] + s[2] * eye[2]);
    r.m[13] = -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]);
    r.m[14] = (f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]);
    r.m[15] = 1.0f;
    return r;
}

/* Right-handed perspective, depth [0..1] (SDL_GPU Vulkan clip space). */
Mat4 Perspective(float fovY, float aspect, float zn, float zf) {
    const float t = 1.0f / std::tan(fovY * 0.5f);
    Mat4 r{};
    r.m[0] = t / aspect;
    r.m[5] = t;
    r.m[10] = zf / (zn - zf);
    r.m[11] = -1.0f;
    r.m[14] = zn * zf / (zn - zf);
    return r;
}

/* Right-handed orthographic, depth [0..1] (SDL_GPU Vulkan clip space). */
Mat4 OrthoLight(float l, float r, float b, float t, float zn, float zf) {
    Mat4 m{};
    m.m[0] = 2.0f / (r - l);
    m.m[5] = 2.0f / (t - b);
    m.m[10] = 1.0f / (zn - zf);
    m.m[12] = -(r + l) / (r - l);
    m.m[13] = -(t + b) / (t - b);
    m.m[14] = zn / (zn - zf);
    m.m[15] = 1.0f;
    return m;
}

Mat4 OrthoScreen(float w, float h) {
    Mat4 r{};
    r.m[0] = 2.0f / w;
    r.m[5] = -2.0f / h;
    r.m[12] = -1.0f;
    r.m[13] = 1.0f;
    r.m[15] = 1.0f;
    return r;
}

/* Uniform buffer layouts matching our GLSL std140 blocks byte-for-byte. */
struct ShadowCamUbo {
    float lightMvp[16];
};

struct DioramaCamUbo {
    float camMvp[16];
    float lightMvp[16];
};

struct MirageCamUbo {
    float camMvp[16];
};

struct MirageSceneUbo {
    float lightMvp[16];
    float sunDirAndShadow[4];
    float sunColorAndSoft[4];
    float ambientAndBiome[4];
    float shadowTintAndAO[4];
    float focusAndDof[4];
    float scrollAndTime[4];
    float roomAndMaxH[4];
    float occInfoAndWater[4];
    float screenAndScene[4];
    float extraFlags[4];
    float cloudAndRays[4];       /* x = cloudStr, y = cloudScale, z = cloudDriftPhase, w = sunRaysStr */
    float worldOrigin[4];        /* xy = room origin_x/y, zw = playerRoomPx (for mist clearing) */
    float fogColorAndDensity[4]; /* rgb = low volumetric mist tint, w = mist density */
    float reliefAndWind[4];      /* x = normalStrengthBg, y = microTexStrength, z = windPhase, w = unused */
};

struct DioramaSceneUbo {
    float camAndFade[4];
    float fadeParams[4];
    float sunDirAndElev[4];
    float sunColorAndShadow[4];
    float ambientAndBiome[4];
    float shadowTintAndAO[4];
    float focusAndDof[4];
    float scrollAndTime[4];
    float occInfoAndWater[4];
    float extraFlags[4];
    float actors[16][4];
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

struct DofParamsUbo {
    float dirAndRadius[4];
};

struct DioramaCompUbo {
    float hudRect[4];
    float logicalAndSwap[4];
    float postParams[4];
    float splitAndState[4];
};

struct ParticleParamsUbo {
    float logicalAndViewport[4];
    float splitAndEffect[4];
};

/* Read-only voxel_shapes.json loader (portable via SDL_IOFromFile for Android assets/). */
struct AreaShapes {
    int wall = kDefaultWallTiles;
    std::map<int, int> tiles;
};

struct DioramaState {
    bool init_tried = false;
    bool ready = false;
    SDL_GPUDevice* dev = nullptr;
    SDL_GPUTextureFormat depth_fmt = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    SDL_GPUTextureFormat shadow_fmt = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

    SDL_GPUShader* vs_shadow = nullptr;
    SDL_GPUShader* fs_shadow = nullptr;
    SDL_GPUShader* vs_scene = nullptr;
    SDL_GPUShader* fs_scene = nullptr;
    SDL_GPUShader* vs_mirage = nullptr;
    SDL_GPUShader* fs_mirage = nullptr;
    SDL_GPUShader* fs_mirage_mobile = nullptr;
    SDL_GPUShader* fs_bloom_pre = nullptr;
    SDL_GPUShader* fs_dof = nullptr;
    SDL_GPUShader* fs_comp = nullptr;
    SDL_GPUShader* fs_comp_mobile = nullptr;

    SDL_GPUGraphicsPipeline* pipe_shadow = nullptr;
    SDL_GPUGraphicsPipeline* pipe_scene = nullptr;
    SDL_GPUGraphicsPipeline* pipe_sprite = nullptr;
    SDL_GPUGraphicsPipeline* pipe_mirage = nullptr;
    SDL_GPUGraphicsPipeline* pipe_mirage_mobile = nullptr;
    SDL_GPUGraphicsPipeline* pipe_bloom_pre = nullptr;
    SDL_GPUGraphicsPipeline* pipe_dof = nullptr;
    SDL_GPUGraphicsPipeline* pipe_comp = nullptr;
    SDL_GPUGraphicsPipeline* pipe_comp_mobile = nullptr;

    SDL_GPUSampler* sampler_shadow = nullptr;

    /* Live GBA GPU decode textures (VRAM, bottom+top maps, 512 palette, BG3/fg, prop masks, virtual height). */
    SDL_GPUTexture* vram_tex = nullptr;
    SDL_GPUTexture* map_tex = nullptr;
    SDL_GPUTexture* pal_tex = nullptr;
    SDL_GPUTexture* bgaux_tex = nullptr;
    SDL_GPUTexture* mask_tex = nullptr;
    SDL_GPUTexture* height_tex = nullptr;

    SDL_GPUBuffer* vert_buf = nullptr;
    SDL_GPUTransferBuffer* xfer_dyn = nullptr;
    SDL_GPUTransferBuffer* xfer_map = nullptr;

    /* Sized targets (recreated on resize / preset change). */
    bool targets_cleared = false;
    bool static_tex_cleared = false;
    int shadow_size = 0;
    SDL_GPUTexture* shadow_tex = nullptr;

    int scene_w = 0, scene_h = 0;
    SDL_GPUTexture* scene_tex = nullptr;
    SDL_GPUTexture* depth_tex = nullptr;

    int dof_w = 0, dof_h = 0;
    SDL_GPUTexture* dof_tmp = nullptr;
    SDL_GPUTexture* dof_out = nullptr;

    int bloom_w[kMaxBloomLevels] = {};
    int bloom_h[kMaxBloomLevels] = {};
    SDL_GPUTexture* bloom_down[kMaxBloomLevels] = {};
    SDL_GPUTexture* bloom_up[kMaxBloomLevels - 1] = {};

    /* CPU geometry scratch (static lifetime, zero per-frame heap alloc). */
    DioramaVert map_verts[kMaxMapVerts];
    int map_vert_count = 0;
    Uint64 map_key = 0;
    float last_height_scale = -1.0f;
    float last_z_scale = -1.0f;
    float last_pitch_rad = -1.0f;
    bool last_mirage_mode = false;
    int settle_frames = 0;
    Uint8 mask_pixels[256 * 256];
    Uint8 height_pixels[256 * 256];
    float max_virtual_height = 48.0f;
    int prop_count = 0;
    DioramaVert dyn_verts[kMaxDynVerts];
    uint32_t bgaux_pixels[MODE1_GBA_WIDTH * 480];

    std::map<int, AreaShapes> shapes;
    bool shapes_loaded = false;
};

DioramaState sD;

/* ---- GBA room & map helpers (mirrors port_voxel.cpp cleanly) ---- */

int LayerBg(const void* s) {
    return s == (const void*)&gScreen.bg1 ? 1 : s == (const void*)&gScreen.bg2 ? 2 : -1;
}

u16 LayerCnt(const BgSettings* s) {
    const int bg = LayerBg(s);
    return bg < 0 ? (s ? s->control : 0) : (u16)(gIoMem[8 + bg * 2] | (gIoMem[9 + bg * 2] << 8));
}

int MapShownPct(const MapLayer& layer, const u16* map) {
    const int bg = LayerBg(layer.bgSettings);
    if (bg < 0 || !(gIoMem[1] & (1 << bg))) return 0;
    const u16 cnt = LayerCnt(layer.bgSettings);
    const u16* sb = reinterpret_cast<const u16*>(&gVram[((cnt >> 8) & 31) * 0x800]);
    const int size = cnt >> 14;
    const int hofs = gIoMem[0x10 + bg * 4] | (gIoMem[0x11 + bg * 4] << 8);
    const int vofs = gIoMem[0x12 + bg * 4] | (gIoMem[0x13 + bg * 4] << 8);
    int best = 0;
    for (int oy = -8; oy <= 8; oy += 8) {
        for (int ox = -8; ox <= 8; ox += 8) {
            const int rx0 = gRoomControls.scroll_x - gRoomControls.origin_x + ox;
            const int ry0 = gRoomControls.scroll_y - gRoomControls.origin_y + oy;
            int match = 0, total = 0;
            for (int sy = 4; sy < 160; sy += 8) {
                for (int sx = 4; sx < 240; sx += 8) {
                    const int rx = rx0 + sx, ry = ry0 + sy;
                    if (rx < 0 || ry < 0 || rx >= 1024 || ry >= 1024) continue;
                    const int tx = ((sx + hofs) >> 3) & (size & 1 ? 63 : 31);
                    const int ty = ((sy + vofs) >> 3) & (size & 2 ? 63 : 31);
                    const int block = (tx >> 5) + (ty >> 5) * (size & 1 ? 2 : 1);
                    const u16 e = sb[(block * 1024 + (ty & 31) * 32 + (tx & 31)) & 0x3FFF];
                    match += (e == map[(ry >> 3) * 128 + (rx >> 3)]);
                    ++total;
                }
            }
            if (total) best = std::max(best, match * 100 / total);
        }
    }
    return best;
}

bool BottomMapShown(void) {
    return MapShownPct(gMapBottom, gMapDataBottomSpecial) >= 50;
}

bool TopMapShown(void) {
    return gMapTop.bgSettings != nullptr && MapShownPct(gMapTop, gMapDataTopSpecial) >= 50;
}

void LoadShapesPortable(void) {
    sD.shapes_loaded = true;
    SDL_IOStream* io = SDL_IOFromFile("voxel_shapes.json", "rb");
    if (!io) return;
    Sint64 sz = SDL_GetIOSize(io);
    if (sz <= 0 || sz > 2 * 1024 * 1024) {
        SDL_CloseIO(io);
        return;
    }
    std::string text((size_t)sz, '\0');
    SDL_ReadIO(io, text.data(), (size_t)sz);
    SDL_CloseIO(io);
    try {
        nlohmann::json j = nlohmann::json::parse(text);
        for (auto& [areaKey, a] : j.items()) {
            AreaShapes& s = sD.shapes[std::stoi(areaKey)];
            s.wall = std::clamp(a.value("wall", kDefaultWallTiles), 1, 4);
            if (a.contains("tiles")) {
                for (auto& [typeKey, shape] : a["tiles"].items()) {
                    const std::string v = shape.get<std::string>();
                    s.tiles[std::stoi(typeKey)] = v == "floor"  ? PORT_VOXEL_SHAPE_FLOOR
                                                  : v == "prop" ? PORT_VOXEL_SHAPE_PROP
                                                                : PORT_VOXEL_SHAPE_BLOCK;
                }
            }
        }
    } catch (...) {
        sD.shapes.clear();
    }
}

const AreaShapes* CurrentShapes(void) {
    if (!sD.shapes_loaded) LoadShapesPortable();
    auto it = sD.shapes.find(gRoomControls.area);
    return it == sD.shapes.end() ? nullptr : &it->second;
}

int BottomTileType(int t) {
    const u16 idx = gMapBottom.mapData[t];
    return idx < TILESET_SIZE ? gMapBottom.tileTypes[idx] : -1;
}

int MapIndex(const u16* map, int x, int y, int px, int py, Uint32 charBase, bool bpp8) {
    const u16 e = map[(y * 2 + (py >> 3)) * 128 + x * 2 + (px >> 3)];
    int sx = px & 7, sy = py & 7;
    if (e & 0x400) sx = 7 - sx;
    if (e & 0x800) sy = 7 - sy;
    const u32 tile = e & 0x3FF;
    u32 ci, idx;
    if (bpp8) {
        ci = gVram[(charBase + tile * 64 + sy * 8 + sx) % 0x18000];
        idx = ci;
    } else {
        const u8 b = gVram[(charBase + tile * 32 + sy * 4 + (sx >> 1)) % 0x18000];
        ci = (sx & 1) ? (b >> 4) : (b & 15);
        idx = (e >> 12) * 16 + ci;
    }
    return ci == 0 ? -1 : (int)idx;
}

bool Dark555(int c) {
    return std::max(c & 31, std::max((c >> 5) & 31, (c >> 10) & 31)) < 9;
}

template <typename Pix>
bool BuildMask(Pix pix, int slot, int minCount = 24) {
    bool outline[256], reached[256] = {};
    for (int i = 0; i < 256; ++i) {
        const int c = pix(i & 15, i >> 4);
        const int r = c < 0 ? 31 : c & 31, g = c < 0 ? 31 : (c >> 5) & 31, b = c < 0 ? 31 : (c >> 10) & 31;
        outline[i] = std::max(r, std::max(g, b)) < 9;
    }
    int stack[256], sp = 0;
    for (int i = 0; i < 16; ++i)
        for (int e : { i, 240 + i, i * 16, i * 16 + 15 })
            if (!outline[e] && !reached[e]) {
                reached[e] = true;
                stack[sp++] = e;
            }
    while (sp) {
        const int i = stack[--sp], px = i & 15, py = i >> 4;
        const int nb[4] = { px > 0 ? i - 1 : -1, px < 15 ? i + 1 : -1, py > 0 ? i - 16 : -1, py < 15 ? i + 16 : -1 };
        for (int j : nb)
            if (j >= 0 && !outline[j] && !reached[j]) {
                reached[j] = true;
                stack[sp++] = j;
            }
    }
    int count = 0;
    for (int i = 0; i < 256; ++i) count += !reached[i];
    if (count < minCount || count > 246) return false;
    const int ox = (slot % 16) * 16, oy = (slot / 16) * 16;
    for (int i = 0; i < 256; ++i)
        sD.mask_pixels[(oy + (i >> 4)) * 256 + ox + (i & 15)] = reached[i] ? 0 : 255;
    return true;
}

/* Corner-grass background flood-fill cutout for outdoor bushes, flowers & signs
 * whose bottom edge is medium brown/olive instead of pitch-black < 9. */
template <typename Pix>
bool BuildCornerMask(Pix pix, int slot) {
    int cols[256];
    for (int i = 0; i < 256; ++i) cols[i] = pix(i & 15, i >> 4);
    const int cIdx[4] = { 0, 15, 240, 255 };
    int bg[4], bgN = 0;
    for (int k : cIdx) {
        if (cols[k] >= 0 && !Dark555(cols[k])) bg[bgN++] = cols[k];
    }
    if (bgN < 1) return false;
    auto isBg = [&](int c) -> bool {
        if (c < 0) return true;
        const int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
        for (int k = 0; k < bgN; ++k) {
            const int br = bg[k] & 31, bgc = (bg[k] >> 5) & 31, bb = (bg[k] >> 10) & 31;
            if (std::abs(r - br) + std::abs(g - bgc) + std::abs(b - bb) <= 2) return true;
        }
        return false;
    };
    bool reached[256] = {};
    int stack[256], sp = 0;
    for (int i = 0; i < 16; ++i) {
        for (int e : { i, 240 + i, i * 16, i * 16 + 15 }) {
            if (!reached[e] && isBg(cols[e])) {
                reached[e] = true;
                stack[sp++] = e;
            }
        }
    }
    while (sp) {
        const int i = stack[--sp], px = i & 15, py = i >> 4;
        const int nb[4] = { px > 0 ? i - 1 : -1, px < 15 ? i + 1 : -1, py > 0 ? i - 16 : -1, py < 15 ? i + 16 : -1 };
        for (int j : nb) {
            if (j >= 0 && !reached[j] && isBg(cols[j])) {
                reached[j] = true;
                stack[sp++] = j;
            }
        }
    }
    int count = 0;
    for (int i = 0; i < 256; ++i) count += !reached[i];
    if (count < 40 || count > 252) return false;
    const int ox = (slot % 16) * 16, oy = (slot / 16) * 16;
    for (int i = 0; i < 256; ++i)
        sD.mask_pixels[(oy + (i >> 4)) * 256 + ox + (i & 15)] = reached[i] ? 0 : 255;
    return true;
}

/* Fallback rounded bush cutout (clips 4 outer 2px corners) so bushes NEVER revert to cubes. */
Uint32 BuildRoundedBushMask(int slot) {
    const int ox = (slot % 16) * 16, oy = (slot / 16) * 16;
    for (int py = 0; py < 16; ++py) {
        for (int px = 0; px < 16; ++px) {
            const int dx = std::min(px, 15 - px);
            const int dy = std::min(py, 15 - py);
            const bool clip = (dx + dy <= 2);
            sD.mask_pixels[(oy + py) * 256 + ox + px] = clip ? 0 : 255;
        }
    }
    return (Uint32)(slot + 1);
}

bool TopTileEmpty(int x, int y) {
    const u16* s = &gMapDataTopSpecial[y * 2 * 128 + x * 2];
    return (s[0] | s[1] | s[128] | s[129]) == 0;
}

Uint32 TileMatFlags(int t) {
    const uint8_t act = gMapBottom.actTiles[t];
    Uint32 f = 0u;
    if (act >= ACT_TILE_14 && act <= ACT_TILE_17) f |= 1u;  /* Water */
    else if (act == ACT_TILE_90) f |= (2u | 16u);           /* Lava + Emissive */
    else if (act == ACT_TILE_18) f |= 4u;                   /* Ice */
    else if (act == ACT_TILE_19) f |= 8u;                   /* Swamp */
    else if (act == ACT_TILE_61) f |= 16u;                  /* Minish Portal Emissive */
    const u16 md = gMapBottom.mapData[t];
    if (md == SPECIAL_TILE_97) f |= 16u;
    else if (md < TILESET_SIZE) {
        const u16 tt = gMapBottom.tileTypes[md];
        if (tt == TILE_TYPE_118 || tt == TILE_TYPE_119) f |= 16u;
    }
    return f;
}

void EmitQuadUv(DioramaVert* out, int cap, int& n, const float c[4][3], const float norm[3], const float uv[4][2],
                Uint32 p0, Uint32 p1, Uint32 p2, Uint32 p3) {
    if (n + 6 > cap) return;
    static const int kIdx[6] = { 0, 2, 1, 1, 2, 3 };
    for (int k : kIdx) {
        DioramaVert& v = out[n++];
        std::memcpy(v.pos, c[k], sizeof(v.pos));
        std::memcpy(v.norm, norm, sizeof(v.norm));
        v.uv[0] = uv[k][0];
        v.uv[1] = uv[k][1];
        v.p[0] = p0;
        v.p[1] = p1;
        v.p[2] = p2;
        v.p[3] = p3;
    }
}

void EmitQuad(DioramaVert* out, int cap, int& n, const float c[4][3], const float norm[3], float u0, float v0, float u1,
              float v1, Uint32 p0, Uint32 p1, Uint32 p2, Uint32 p3) {
    /* 0.22-texel inset on map quads guarantees floor(vUv) stays strictly inside
     * the 16x16 tile and eliminates 1px hairline seams on roofs, trees & walls. */
    if ((p0 & 15u) == 0u) {
        constexpr float kInset = 0.22f;
        if (std::fabs(u1 - u0) > 1.0f) {
            if (u1 > u0) { u0 += kInset; u1 -= kInset; }
            else         { u0 -= kInset; u1 += kInset; }
        }
        if (std::fabs(v1 - v0) > 1.0f) {
            if (v1 > v0) { v0 += kInset; v1 -= kInset; }
            else         { v0 -= kInset; v1 += kInset; }
        }
    }
    const float uv[4][2] = { { u0, v0 }, { u1, v0 }, { u0, v1 }, { u1, v1 } };
    EmitQuadUv(out, cap, n, c, norm, uv, p0, p1, p2, p3);
}

Uint64 ComputeMapKey(void) {
    Uint64 h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t len) {
        const auto* b = static_cast<const Uint8*>(p);
        for (size_t i = 0; i < len; ++i) h = (h ^ b[i]) * 1099511628211ull;
    };
    mix(gMapBottom.collisionData, sizeof(gMapBottom.collisionData));
    mix(gMapBottom.actTiles, sizeof(gMapBottom.actTiles));
    mix(gMapDataTopSpecial, sizeof(u16) * 0x4000);
    mix(gMapDataBottomSpecial, sizeof(u16) * 0x4000);
    mix(&gRoomControls.width, sizeof(gRoomControls.width));
    mix(&gRoomControls.height, sizeof(gRoomControls.height));
    const u16 cb = LayerCnt(gMapBottom.bgSettings), ct = LayerCnt(gMapTop.bgSettings);
    const bool topShown = TopMapShown();
    mix(&cb, sizeof(cb));
    mix(&ct, sizeof(ct));
    mix(&topShown, sizeof(topShown));
    mix(gMapBottom.mapData, sizeof(gMapBottom.mapData));
    mix(&gRoomControls.area, sizeof(gRoomControls.area));
    return h;
}

/* Build Telephoto Pop-Up 2.5D Diorama geometry:
 * - Z-aspect compensated ground (zScale = 1/sin(pitch)) so 16x16 tiles stay 100% square
 * - Erect Pop-Up Cards (~56 deg upright, 1:1 Capcom height) for trees, bushes & signs
 *   casting real directional 3D shadows onto seamless walkable grass (zero black holes!)
 * - Clean solid-fill architectural side walls (matFlags & 256u -> zero stretched stripes!)
 * - Flush Lake Hylia island shoreline banks above sunken sapphire water (-6px)
 * - Watertight north back walls for clean directional shadows from upper-right sun */
void BuildDioramaMap(float heightScale, float zScale, float pitchRad, bool mirageMode) {
    int n = 0;
    const AreaShapes* shapes = CurrentShapes();
    const int wallTiles = shapes ? shapes->wall : kDefaultWallTiles;
    sD.prop_count = 0;
    std::memset(sD.mask_pixels, 0, sizeof(sD.mask_pixels));

    /* Compute 1:1 height-compensated Pop-Up Card rise vector (popDy, popDz) per GBA pixel. */
    const float camUpY = std::cos(pitchRad);
    const float camUpZ = -std::sin(pitchRad);
    const float cardTilt = std::clamp(pitchRad * 0.86f, 44.0f * kPi / 180.0f, 64.0f * kPi / 180.0f);
    const float popDirY = std::sin(cardTilt);
    const float popDirZ = -std::cos(cardTilt);
    const float popProj = std::max(0.45f, popDirY * camUpY + popDirZ * camUpZ);
    const float popStep = 1.0f / popProj;
    const float popDy = popDirY * popStep;
    const float popDz = popDirZ * popStep;

    const int W = gRoomControls.width / 16, H = gRoomControls.height / 16;
    const u16 cb = LayerCnt(gMapBottom.bgSettings);
    const Uint32 bChar = ((cb >> 2) & 3u) * 0x4000u, b8 = (cb & 0x80) ? 1u : 0u;
    const u16 ct = LayerCnt(gMapTop.bgSettings);
    const bool topBelow = TopMapShown() && (ct & 3) > (cb & 3);
    const bool hasTop = TopMapShown() && !topBelow;
    const Uint32 tChar = ((ct >> 2) & 3u) * 0x4000u, t8 = (ct & 0x80) ? 1u : 0u;
    const bool outdoors = ((gArea.areaMetadata & AR_IS_OVERWORLD) != 0) ||
                          (gRoomControls.area == AREA_MINISH_VILLAGE) ||
                          (gRoomControls.area == AREA_CASTLE_GARDEN) ||
                          (gRoomControls.area == AREA_DEEPWOOD_SHRINE_ENTRY);

    /* In Mirage mode outdoors, disable 100% of tile-based box shadow casters and
     * tile-grid VirtualHeightTex / Contact AO so ZERO hard 90-deg dark rectangles
     * ever appear on trees, bushes, tall grass (ACT_TILE_47), flowers, mushrooms,
     * stumps, yards, or islands! Outdoor depth is carried organically by silky
     * world-space cloud/canopy shadows, Capcom's hand-painted pixel-art shadows,
     * and soft grounded character shadows (Link / Zelda / NPCs). */
    if (mirageMode && outdoors) {
        std::memset(sD.height_pixels, 0, sizeof(sD.height_pixels));
        sD.max_virtual_height = std::max(40.0f, 44.0f * heightScale);
        sD.map_vert_count = 0;
        return;
    }
    const float topLift = kBaseTopLayerLift * heightScale;

    auto inRoom = [&](int x, int y) { return x >= 0 && y >= 0 && x < W && y < H; };
    auto tileOverride = [&](int t) -> int {
        if (!shapes) return PORT_VOXEL_SHAPE_AUTO;
        auto it = shapes->tiles.find(BottomTileType(t));
        return it == shapes->tiles.end() ? PORT_VOXEL_SHAPE_AUTO : it->second;
    };
    auto solidTile = [&](int x, int y) -> bool {
        const int t = y * 64 + x;
        const int ov = tileOverride(t);
        if (ov != PORT_VOXEL_SHAPE_AUTO) return ov != PORT_VOXEL_SHAPE_FLOOR;
        const uint8_t act = gMapBottom.actTiles[t];
        /* Cuttable outdoor bushes & destructible props (ACT_TILE_20/21) often carry
         * special collision bytes (0x26/0x27) instead of 0x0F — include them so EVERY
         * bush, signpost & yard shrub casts crisp Pokemon-style shadows onto the grass! */
        if (outdoors && (act == ACT_TILE_20 || act == ACT_TILE_21)) return true;
        if (gMapBottom.collisionData[t] != 0x0F) return false;
        switch (act) {
            case 0x0E: case 0x0F: case 0x10: case 0x11: case 0x12: case 0x13:
            case 0x19: case 0x5A: case 0xF0:
                return false;
            default:
                return true;
        }
    };
    auto sinkDepth = [&](int x, int y) -> float {
        switch (gMapBottom.actTiles[y * 64 + x]) {
            case 0x10: case 0x11: return -6.0f; /* crisp sunken Lake Hylia / river shoreline bank */
            case 0x5A: return -4.0f;            /* sunken lava basin */
            case 0x19: case 0xF0: return -8.0f;
            default: return 0.0f;
        }
    };
    auto isWaterOrPit = [&](int x, int y) -> bool {
        if (!inRoom(x, y)) return false;
        const uint8_t act = gMapBottom.actTiles[y * 64 + x];
        return (act >= 0x0E && act <= 0x13) || act == 0x19 || act == 0x5A || act == 0xF0;
    };
    auto isWalkableLand = [&](int x, int y) -> bool {
        if (!inRoom(x, y)) return false;
        const int t = y * 64 + x;
        return gMapBottom.collisionData[t] == 0x00 && !isWaterOrPit(x, y);
    };
    auto touchesWater = [&](int x, int y) -> bool {
        return isWaterOrPit(x - 1, y) || isWaterOrPit(x + 1, y) || isWaterOrPit(x, y - 1) || isWaterOrPit(x, y + 1);
    };
    auto touchesWalkableLand = [&](int x, int y) -> bool {
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                if ((dx || dy) && isWalkableLand(x + dx, y + dy)) return true;
        return false;
    };
    auto isLowTileType = [&](int x, int y) -> bool {
        const int tt = BottomTileType(y * 64 + x);
        return tt == TILE_TYPE_28 || tt == TILE_TYPE_29 || tt == TILE_TYPE_30 || tt == TILE_TYPE_85 ||
               tt == TILE_TYPE_115 || tt == TILE_TYPE_116;
    };
    auto botIdx = [&](int x, int y, int px, int py) {
        return MapIndex(gMapDataBottomSpecial, x, y, px, py, bChar, b8 != 0);
    };
    auto topIdx = [&](int x, int y, int px, int py) {
        return MapIndex(gMapDataTopSpecial, x, y, px, py, tChar, t8 != 0);
    };
    auto botPix = [&](int x, int y, int px, int py) {
        const int i = botIdx(x, y, px, py);
        return i < 0 ? -1 : (int)gBgPltt[i];
    };

    /* Keep island / water-edge cliff borders level with their walkable interior
     * grass (no hollow shoebox walls sticking up above islands in Lake Hylia!). */
    static Uint8 cover[64 * 64], solid[64 * 64], geom[64 * 64];
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const int t = y * 64 + x;
            int op = 0;
            if (hasTop && !TopTileEmpty(x, y)) {
                for (int i = 0; i < 256; i += 3) op += (topIdx(x, y, i & 15, i >> 4) >= 0);
            }
            cover[t] = op >= 70 ? 2 : (op > 0 ? 1 : 0);
            bool isSol = solidTile(x, y);
            if (isSol && outdoors && cover[t] == 0 && !isLowTileType(x, y) && touchesWater(x, y) &&
                touchesWalkableLand(x, y)) {
                /* Terrain shoreline bank: stays flush at Y=0 above sunken water (-6px). */
                isSol = false;
            }
            solid[t] = isSol ? 1 : 0;
            geom[t] = solid[t];
        }
    }
    /* Second pass for 2-tile-thick south island cliffs (e.g. cave wall right above water). */
    if (outdoors) {
        static Uint8 bankFlush[64 * 64];
        std::memset(bankFlush, 0, sizeof(bankFlush));
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const int t = y * 64 + x;
                if (!solid[t] || cover[t] != 0 || isLowTileType(x, y)) continue;
                /* If south neighbor is water OR already a flushed shoreline bank, and north
                 * neighbor is walkable grass (island interior), keep this cliff face flush! */
                const bool waterSouth = isWaterOrPit(x, y + 1) ||
                                        (inRoom(x, y + 1) && gMapBottom.collisionData[(y + 1) * 64 + x] == 0x0F &&
                                         !solid[(y + 1) * 64 + x]);
                const bool landNorth = isWalkableLand(x, y - 1) || isWalkableLand(x, y - 2);
                if (waterSouth && landNorth) {
                    bankFlush[t] = 1;
                }
            }
        }
        for (int i = 0; i < 64 * 64; ++i) {
            if (bankFlush[i]) {
                solid[i] = 0;
                geom[i] = 0;
            }
        }
    }
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const int t = y * 64 + x;
                if (geom[t] || !cover[t] || sinkDepth(x, y) != 0.0f) continue;
                static const int kNb[4][2] = { { 0, 1 }, { 0, -1 }, { -1, 0 }, { 1, 0 } };
                for (const auto& d : kNb) {
                    const int nx = x + d[0], ny = y + d[1];
                    if (inRoom(nx, ny) && geom[ny * 64 + nx] && cover[ny * 64 + nx]) {
                        geom[t] = 2;
                        break;
                    }
                }
            }
        }
    }

    auto Geom = [&](int x, int y) { return inRoom(x, y) && geom[y * 64 + x] != 0; };
    auto Cover = [&](int x, int y) { return inRoom(x, y) ? cover[y * 64 + x] : 0; };
    auto VisPixel = [&](int x, int y, int px, int py) -> int {
        if (Cover(x, y)) {
            const int i = topIdx(x, y, px, py);
            if (i >= 0) return gBgPltt[i];
            if (Cover(x, y) == 2) return -1;
        }
        return botPix(x, y, px, py);
    };
    auto Foliage = [&](int x, int y) -> bool {
        std::map<int, int> counts;
        int best = -1, bestN = 0;
        for (int i = 0; i < 256; i += 2) {
            const int c = VisPixel(x, y, i & 15, i >> 4);
            if (c >= 0 && !Dark555(c) && ++counts[c] > bestN) { bestN = counts[c]; best = c; }
        }
        if (best < 0) return false;
        const int r = best & 31, g = (best >> 5) & 31, b = (best >> 10) & 31;
        if (g > r) return true;
        /* Minish Village giant purple/magenta blossoms atop clover canopies belong to
         * the exact same foliage canopy height (prevents slicing flowers in half in 2.5D!). */
        if (gRoomControls.area == AREA_MINISH_VILLAGE && r > g && b > g) return true;
        return false;
    };
    auto DarkTile = [&](int x, int y) -> bool {
        int dark = 0;
        for (int i = 0; i < 256; i += 2) {
            const int c = VisPixel(x, y, i & 15, i >> 4);
            dark += (c >= 0 && std::max(c & 31, std::max((c >> 5) & 31, (c >> 10) & 31)) < 12);
        }
        return dark * 5 >= 128 * 2;
    };

    std::map<Uint64, Uint32> maskCache;
    auto silhouette = [&](int x, int y, int minPx = 72) -> Uint32 {
        const u16* ts = &gMapDataTopSpecial[y * 2 * 128 + x * 2];
        const Uint64 key = ((((Uint64)gMapBottom.mapData[y * 64 + x] << 48) | ((Uint64)ts[0] << 32) |
                             ((Uint64)ts[1] << 16) | ts[128]) ^
                            ((Uint64)ts[129] << 8) ^ ((Uint64)minPx << 56));
        auto it = maskCache.find(key);
        if (it != maskCache.end()) return it->second;
        Uint32 m = 0;
        if (sD.prop_count < kMaxProps &&
            BuildMask([&](int px, int py) { return VisPixel(x, y, px, py); }, sD.prop_count, minPx)) {
            m = (Uint32)++sD.prop_count;
        }
        maskCache[key] = m;
        return m;
    };
    std::map<Uint32, Uint32> bushMaskCache;
    auto bushSilhouette = [&](int x, int y) -> Uint32 {
        const Uint32 key = gMapBottom.mapData[y * 64 + x];
        auto it = bushMaskCache.find(key);
        if (it != bushMaskCache.end()) return it->second;
        Uint32 m = 0;
        if (sD.prop_count < kMaxProps &&
            BuildCornerMask([&](int px, int py) { return botPix(x, y, px, py); }, sD.prop_count)) {
            m = (Uint32)++sD.prop_count;
        }
        bushMaskCache[key] = m;
        return m;
    };

    int groundX = -1, groundY = -1;
    {
        std::map<int, int> freq;
        int bestN = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (!Geom(x, y) && Cover(x, y) < 2 && sinkDepth(x, y) == 0.0f) {
                    const int k = gMapBottom.mapData[y * 64 + x];
                    if (++freq[k] > bestN) { bestN = freq[k]; groundX = x; groundY = y; }
                }
    }
    auto groundFor = [&](int x, int y, int& ux, int& uy) -> bool {
        static const int kNb[4][2] = { { 0, 1 }, { -1, 0 }, { 1, 0 }, { 0, -1 } };
        for (const auto& d : kNb) {
            const int nx = x + d[0], ny = y + d[1];
            if (inRoom(nx, ny) && !Geom(nx, ny) && Cover(nx, ny) < 2 && sinkDepth(nx, ny) == 0.0f) {
                ux = nx; uy = ny; return true;
            }
        }
        ux = groundX; uy = groundY;
        return groundX >= 0;
    };

    static const float kNormUp[3]    = {  0.0f,  1.0f,  0.0f };
    static const float kNormSouth[3] = {  0.0f,  0.25f, 0.968f };
    static const float kNormNorth[3] = {  0.0f,  0.0f, -1.0f };
    static const float kNormEast[3]  = {  1.0f,  0.0f,  0.0f };
    static const float kNormWest[3]  = { -1.0f,  0.0f,  0.0f };
    static const float kNormPopUp[3] = {  0.22f, 0.89f, 0.40f };

    auto baseParams = [&](Uint32 mask, Uint32 fill) {
        return b8 | (mask << 8) | (fill ? 2u | ((fill - 1) << 20) : 0u);
    };

    auto flatL = [&](bool top, int x, int ux, int uy, float h, float z0, float z1, Uint32 mask, Uint32 mflags) {
        const float x0 = x * 16.0f, x1 = x0 + 16.0f;
        const float c[4][3] = { { x0, h, z0 }, { x1, h, z0 }, { x0, h, z1 }, { x1, h, z1 } };
        EmitQuad(sD.map_verts, kMaxMapVerts, n, c, kNormUp, ux * 16.0f, uy * 16.0f, ux * 16.0f + 16.0f,
                 uy * 16.0f + 16.0f, (mflags << 4), top ? 128u : 0u, top ? tChar : bChar,
                 (top ? t8 : b8) | (mask << 8));
    };

    auto flatV = [&](int x, int y, float h, float z0, float z1, Uint32 mask, Uint32 fill = 0, Uint32 mflags = 0) {
        if (Cover(x, y) == 2) {
            /* Fully opaque top layer (e.g. thatched roofs, ice caps): draw ONLY top
             * layer at exact h so gMapBottom never peeks through as a 1px slit seam! */
            flatL(true, x, x, y, h, z0, z1, mask, mflags);
            return;
        }
        const float x0 = x * 16.0f, x1 = x0 + 16.0f;
        const float c[4][3] = { { x0, h, z0 }, { x1, h, z0 }, { x0, h, z1 }, { x1, h, z1 } };
        EmitQuad(sD.map_verts, kMaxMapVerts, n, c, kNormUp, x0, y * 16.0f, x1, y * 16.0f + 16.0f, (mflags << 4), 0u,
                 bChar, baseParams(mask, fill));
        if (Cover(x, y) == 1) flatL(true, x, x, y, h + 0.04f, z0, z1, mask, mflags);
    };

    static float casterTopY[64 * 64];
    std::memset(casterTopY, 0, sizeof(casterTopY));

    /* Erect Pop-Up Card helper: stands crisp 1:1 Capcom pixel art upright at ~56 deg
     * from zAnchor (h0..h1 in GBA pixels along popDy/popDz) PLUS an invisible
     * perpendicular north-south shadow cross-fin (matFlags |= 512u) so trees & bushes
     * cast full volumetric shadows from ANY sun azimuth (including near East/West)! */
    auto popUpCard = [&](int x, int y, bool topLayer, float zAnchor, float hBot, float hTop, Uint32 mask,
                         Uint32 mflags) {
        const float x0 = x * 16.0f, x1 = x0 + 16.0f;
        const float yBot = hBot * popDy + 0.25f, zBot = zAnchor + hBot * popDz;
        const float yTop = hTop * popDy + 0.25f, zTop = zAnchor + hTop * popDz;
        if (inRoom(x, y)) {
            casterTopY[y * 64 + x] = std::max(casterTopY[y * 64 + x], yTop);
        }
        const float c[4][3] = { { x0, yTop, zTop }, { x1, yTop, zTop }, { x0, yBot, zBot }, { x1, yBot, zBot } };
        EmitQuad(sD.map_verts, kMaxMapVerts, n, c, kNormPopUp, x0, y * 16.0f, x1, y * 16.0f + 16.0f,
                 ((mflags | 128u) << 4), topLayer ? 128u : 0u, topLayer ? tChar : bChar,
                 (topLayer ? t8 : b8) | (mask << 8));

        /* Shadow-only perpendicular cross-fin (compact core prevents straight spike shadows). */
        const float xc = x0 + 8.0f;
        const float zMid = 0.5f * (zBot + zTop);
        const float finHalfZ = 6.0f * zScale;
        const float cf[4][3] = { { xc, yTop, zMid - finHalfZ }, { xc, yTop, zMid + finHalfZ },
                                 { xc, yBot, zMid - finHalfZ }, { xc, yBot, zMid + finHalfZ } };
        EmitQuad(sD.map_verts, kMaxMapVerts, n, cf, kNormEast, x0, y * 16.0f, x1, y * 16.0f + 16.0f,
                 ((mflags | 128u | 512u) << 4), topLayer ? 128u : 0u, topLayer ? tChar : bChar,
                 (topLayer ? t8 : b8) | (mask << 8));
    };

    /* Watertight solid 3D shadow-only box (top + 4 vertical faces, matFlags = 256u|512u).
     * Eliminates ALL window-blind / cross-fin gaps at ANY sun angle (0..360) or elevation! */
    auto emitSolidShadowBox = [&](float x0, float x1, float y0, float y1, float z0, float z1) {
        const Uint32 shFlags = ((256u | 512u) << 4);
        /* Top lid */
        const float cTop[4][3] = { { x0, y1, z0 }, { x1, y1, z0 }, { x0, y1, z1 }, { x1, y1, z1 } };
        EmitQuad(sD.map_verts, kMaxMapVerts, n, cTop, kNormUp, 0, 0, 16, 16, shFlags, 0u, bChar, b8);
        /* South wall */
        const float cS[4][3] = { { x0, y1, z1 }, { x1, y1, z1 }, { x0, y0, z1 }, { x1, y0, z1 } };
        EmitQuad(sD.map_verts, kMaxMapVerts, n, cS, kNormSouth, 0, 0, 16, 16, shFlags, 0u, bChar, b8);
        /* North wall */
        const float cN[4][3] = { { x0, y1, z0 }, { x1, y1, z0 }, { x0, y0, z0 }, { x1, y0, z0 } };
        EmitQuad(sD.map_verts, kMaxMapVerts, n, cN, kNormNorth, 0, 0, 16, 16, shFlags, 0u, bChar, b8);
        /* West wall */
        const float cW[4][3] = { { x0, y1, z0 }, { x0, y1, z1 }, { x0, y0, z0 }, { x0, y0, z1 } };
        EmitQuad(sD.map_verts, kMaxMapVerts, n, cW, kNormWest, 0, 0, 16, 16, shFlags, 0u, bChar, b8);
        /* East wall */
        const float cE[4][3] = { { x1, y1, z0 }, { x1, y1, z1 }, { x1, y0, z0 }, { x1, y0, z1 } };
        EmitQuad(sD.map_verts, kMaxMapVerts, n, cE, kNormEast, 0, 0, 16, 16, shFlags, 0u, bChar, b8);
    };

    /* Grounded watertight shadow mini-box for outdoor bushes/fences/props:
     * Solid silhouette at ANY sun angle, zero gaps, zero height-map cutouts! */
    auto bushShadowCore = [&](int x, int y, float coreH, float yBase = 1.5f, float inset = 2.5f) {
        const float x0 = x * 16.0f + inset, x1 = (x + 1) * 16.0f - inset;
        const float z0 = (y * 16.0f + inset) * zScale, z1 = ((y + 1) * 16.0f - inset) * zScale;
        emitSolidShadowBox(x0, x1, yBase, coreH, z0, z1);
    };

    /* Mirage watertight domed canopy block for big trees:
     * Interior tiles merge seamlessly (0 inset, full 24px height -> ZERO slits at any sun angle!),
     * while outer corner tiles of 3x3 pine/broadleaf trees bevel inward (4.5px) and step down
     * (16px) to form an organic rounded canopy dome silhouette instead of sharp 90-deg brick corners! */
    auto mirageTreeShadow = [&](int x, int y, float topY, const Uint8* tileKind) {
        if (inRoom(x, y)) {
            casterTopY[y * 64 + x] = std::max(casterTopY[y * 64 + x], topY + 3.0f);
        }
        const bool nL = inRoom(x - 1, y) && tileKind[y * 64 + (x - 1)] == 5;
        const bool nR = inRoom(x + 1, y) && tileKind[y * 64 + (x + 1)] == 5;
        const bool nU = inRoom(x, y - 1) && tileKind[(y - 1) * 64 + x] == 5;
        const bool nD = inRoom(x, y + 1) && tileKind[(y + 1) * 64 + x] == 5;
        const int nbCount = (int)nL + (int)nR + (int)nU + (int)nD;
        const bool isCorner = (nbCount <= 2) && !((nL && nR) || (nU && nD));
        const float outerInset = isCorner ? 4.6f : 2.2f;
        const float tileTopY = isCorner ? (topY * 0.66f) : (nbCount == 3 ? topY * 0.92f : topY);
        const float x0 = x * 16.0f + (nL ? 0.0f : outerInset);
        const float x1 = (x + 1) * 16.0f - (nR ? 0.0f : outerInset);
        const float z0 = (y * 16.0f + (nU ? 0.0f : outerInset)) * zScale;
        const float z1 = ((y + 1) * 16.0f - (nD ? 0.0f : outerInset)) * zScale;
        emitSolidShadowBox(x0, x1, 1.5f, tileTopY, z0, z1);
    };

    auto wallV = [&](int x, int y, float zFace, float h0, float hh, Uint32 mask, Uint32 fill,
                     const float* norm, Uint32 mflags = 64u) {
        const float x0 = x * 16.0f, x1 = x0 + 16.0f;
        const float c[4][3] = { { x0, h0 + hh, zFace }, { x1, h0 + hh, zFace }, { x0, h0, zFace }, { x1, h0, zFace } };
        if (Cover(x, y) == 2 && !(mflags & 256u)) {
            EmitQuad(sD.map_verts, kMaxMapVerts, n, c, norm, x0, y * 16.0f, x1, y * 16.0f + 16.0f, (mflags << 4),
                     128u, tChar, t8 | (mask << 8));
            return;
        }
        EmitQuad(sD.map_verts, kMaxMapVerts, n, c, norm, x0, y * 16.0f, x1, y * 16.0f + 16.0f, (mflags << 4), 0u,
                 bChar, baseParams(mask, fill));
        if (Cover(x, y) == 1 && !(mflags & 256u)) {
            float c2[4][3];
            std::memcpy(c2, c, sizeof(c2));
            const float zOff = (norm == kNormNorth) ? -0.04f : 0.04f;
            for (auto& v : c2) v[2] += zOff;
            EmitQuad(sD.map_verts, kMaxMapVerts, n, c2, norm, x0, y * 16.0f, x1, y * 16.0f + 16.0f, (mflags << 4),
                     128u, tChar, t8 | (mask << 8));
        }
    };

    /* Architectural side wall: matFlags |= 256u renders clean dominant solid wall color
     * + subtle horizontal brick/wood course shading — ZERO vertically stretched stripes! */
    auto sideV = [&](int x, int y, bool east, float z0, float z1, float h, Uint32 fill, Uint32 mask) {
        const float xs = east ? x * 16.0f + 16.0f : x * 16.0f;
        const float c[4][3] = { { xs, h, z0 }, { xs, h, z1 }, { xs, 0.0f, z0 }, { xs, 0.0f, z1 } };
        const float u0 = x * 16.0f, v0 = y * 16.0f;
        const bool top = Cover(x, y) != 0;
        EmitQuad(sD.map_verts, kMaxMapVerts, n, c, east ? kNormEast : kNormWest, east ? u0 : u0 + 16.0f, v0,
                 east ? u0 + 16.0f : u0, v0 + 16.0f, ((64u | 256u) << 4), top ? 128u : 0u, top ? tChar : bChar,
                 (top ? t8 : b8) | 2u | (fill << 20) | (mask << 8));
    };

    auto lip = [&](int x, int y, int edge, float d) {
        const float x0 = x * 16.0f, x1 = x0 + 16.0f;
        const float z0 = y * 16.0f * zScale, z1 = (y + 1) * 16.0f * zScale;
        const float vTile0 = y * 16.0f, vTile1 = vTile0 + 16.0f;
        float c[4][3];
        float u0, v0, u1, v1;
        const float* norm = kNormSouth;
        if (edge < 2) {
            const float z = (edge == 0) ? z0 : z1;
            const float v = (edge == 0) ? vTile0 + 0.5f : vTile1 - 0.5f;
            const float d2[4][3] = { { x0, 0, z }, { x1, 0, z }, { x0, d, z }, { x1, d, z } };
            std::memcpy(c, d2, sizeof(c));
            u0 = x0; u1 = x1; v0 = v1 = v;
            norm = (edge == 0) ? kNormSouth : kNormNorth;
        } else {
            const float xs = (edge == 2) ? x0 : x1, u = (edge == 2) ? x0 + 0.5f : x1 - 0.5f;
            const float d2[4][3] = { { xs, 0, z0 }, { xs, 0, z1 }, { xs, d, z0 }, { xs, d, z1 } };
            std::memcpy(c, d2, sizeof(c));
            u0 = u1 = u; v0 = vTile0; v1 = vTile1;
            norm = (edge == 2) ? kNormEast : kNormWest;
        }
        EmitQuad(sD.map_verts, kMaxMapVerts, n, c, norm, u0, v0, u1, v1, 0u, 0u, bChar, b8);
    };

    auto underlay = [&](int x, int y) {
        int ux, uy;
        if (groundFor(x, y, ux, uy)) {
            flatL(false, x, ux, uy, 0.0f, y * 16.0f * zScale, (y + 1) * 16.0f * zScale, 0, 0u);
        }
    };

    auto isProp = [&](int x, int y) -> bool {
        const int ov = tileOverride(y * 64 + x);
        if (ov == PORT_VOXEL_SHAPE_FLOOR || ov == PORT_VOXEL_SHAPE_BLOCK || sD.prop_count >= kMaxProps || Cover(x, y))
            return false;
        if (ov != PORT_VOXEL_SHAPE_PROP && (Geom(x, y - 1) || Geom(x, y + 1) || Geom(x - 1, y) || Geom(x + 1, y)))
            return false;
        if (!BuildMask([&](int px, int py) { return botPix(x, y, px, py); }, sD.prop_count))
            return false;
        ++sD.prop_count;
        return true;
    };

    struct Run {
        int x, yt, yb, face, foot;
        float faceH, topH;
        bool ledge;
        bool lowBlock;
        bool foliageCanopy;
    };
    std::vector<Run> runs;
    static Uint8 kind[64 * 64]; /* 0 floor, 1 prop, 2 box, 3 dark trunk, 4 low obstacle, 5 tree canopy, 6 pop-up bush */
    static Uint32 propSlot[64 * 64];
    static float hmap[64 * 64];
    std::memset(kind, 0, sizeof(kind));
    std::memset(hmap, 0, sizeof(hmap));

    auto isPopUpBush = [&](int x, int y) -> bool {
        if (!outdoors) return false;
        if (touchesWater(x, y) && !touchesWalkableLand(x, y)) return false;
        const int t = y * 64 + x;
        const uint8_t act = gMapBottom.actTiles[t];
        const int tt = BottomTileType(t);
        if (act == ACT_TILE_20 || act == ACT_TILE_21) return true;
        if (tt >= TILE_TYPE_63 && tt <= TILE_TYPE_96) return true;
        if (tt == TILE_TYPE_28 || tt == TILE_TYPE_29 || tt == TILE_TYPE_30) return true;
        if (tileOverride(t) == PORT_VOXEL_SHAPE_PROP) return true;
        return Cover(x, y) == 0 && Foliage(x, y) && !touchesWater(x, y);
    };
    auto isLowObstacle = [&](int x, int y) -> bool {
        if (isLowTileType(x, y)) return true;
        /* Isolated rocks/boulders sitting in water */
        if (outdoors && Cover(x, y) == 0 && touchesWater(x, y) && !touchesWalkableLand(x, y)) return true;
        return false;
    };

    for (int x = 0; x < W; ++x) {
        int y = H - 1;
        while (y >= 0) {
            if (!Geom(x, y)) { --y; continue; }
            if (isPopUpBush(x, y)) {
                kind[y * 64 + x] = 6;
                --y;
                continue;
            }
            if (isProp(x, y)) {
                kind[y * 64 + x] = 1;
                propSlot[y * 64 + x] = (Uint32)sD.prop_count;
                --y;
                continue;
            }
            /* Low architectural obstacles (water rocks, indoor pots/statues):
             * compact low blocks with solid-fill sides (never stacked!). */
            if (isLowObstacle(x, y)) {
                Run rn{};
                rn.x = x; rn.yt = y; rn.yb = y;
                rn.face = 1;
                rn.faceH = 9.0f * heightScale;
                rn.topH = rn.faceH;
                rn.foot = y;
                rn.ledge = true;
                rn.lowBlock = true;
                kind[y * 64 + x] = 4;
                hmap[y * 64 + x] = rn.topH;
                runs.push_back(rn);
                --y;
                continue;
            }
            int yb = y;
            while (y >= 0 && Geom(x, y) && !isPopUpBush(x, y) && !isLowObstacle(x, y)) --y;
            const int yt = y + 1;
            while (outdoors && yb > yt && DarkTile(x, yb) && Foliage(x, yb - 1)) {
                kind[yb * 64 + x] = 3;
                --yb;
            }

            /* Detect outdoor tree / forest runs (Minish Woods & Hyrule trees):
             * stand as ERECT Pop-Up Tree Cards with 1:1 silhouette & real 3D shadows! */
            int folCount = 0, covCount = 0;
            const int len = yb - yt + 1;
            for (int r = yt; r <= yb; ++r) {
                if (Cover(x, r) > 0) covCount++;
                if (Foliage(x, r)) folCount++;
            }
            const bool isTreeCanopy = outdoors && (covCount > 0) && (folCount * 2 >= len);

            Run rn{};
            rn.x = x; rn.yt = yt; rn.yb = yb;
            rn.foliageCanopy = isTreeCanopy;
            if (isTreeCanopy) {
                rn.face = 1;
                rn.faceH = 16.0f * heightScale;
                rn.topH = rn.faceH;
                rn.foot = yt;
                for (int r = yt; r <= yb; ++r) kind[r * 64 + x] = 5;
                runs.push_back(rn);
                continue;
            }

            /* Small indoor pillars/pots/woodpiles/narrow lava ledges & outdoor fences:
             * keep compact (~9px) with solid-fill sides so nothing stretches vertically. */
            const bool nearBorder = (x <= 1 || x >= W - 2 || yt <= 1 || yb >= H - 2);
            const bool smallObstacle = (!outdoors && len <= 2 && !nearBorder && Cover(x, yb) == 0);
            rn.ledge = smallObstacle || ((len == 1) && (Geom(x - 1, yb) || Geom(x + 1, yb)) && !Cover(x, yb));
            rn.lowBlock = smallObstacle || (len == 1 && !Cover(x, yb));

            if (rn.lowBlock) {
                rn.face = 1;
                rn.faceH = 9.0f * heightScale;
                rn.topH = rn.faceH;
                rn.foot = yt;
            } else {
                rn.face = std::min(len, std::min(wallTiles, 2));
                rn.faceH = (rn.face >= 2 ? 14.5f : 15.0f) * heightScale;
                rn.topH = rn.face * rn.faceH;
                rn.foot = (len > rn.face) ? (yt == 0 ? 0 : yt + rn.face) : yb;
            }
            for (int r = yt; r <= yb; ++r) {
                kind[r * 64 + x] = 2;
                hmap[r * 64 + x] = rn.topH;
                casterTopY[r * 64 + x] = std::max(casterTopY[r * 64 + x], rn.topH);
            }
            runs.push_back(rn);
        }
    }
    auto hAt = [&](int x, int b) { return inRoom(x, b) ? hmap[b * 64 + x] : 0.0f; };

    /* Shared fallback rounded cutout slot (allocated lazily once per room). */
    Uint32 roundedBushFallbackSlot = 0u;

    /* Pass 2: Seamless Ground Floor, Pop-Up Bushes/Props, Clean Underlay Under Trunks */
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const int t = y * 64 + x;
            const Uint32 mf = TileMatFlags(t);
            const float z0 = y * 16.0f * zScale;
            const float z1 = (y + 1) * 16.0f * zScale;
            if (kind[t] == 6) {
                /* Outdoor Pop-Up Bush / Sign / Prop: in Mirage mode, cast a clean grounded
                 * shadow core WITHOUT lifting VirtualHeightTex (zero bright square cutouts
                 * when bushes/stumps sit inside a big tree shadow!). */
                if (mirageMode) {
                    const bool isFlatStump = DarkTile(x, y) && !Foliage(x, y);
                    if (!isFlatStump) {
                        bushShadowCore(x, y, 10.5f * heightScale, 1.5f, 2.6f);
                    }
                } else {
                    underlay(x, y);
                    const float zAnc = z1 - 1.5f * zScale;
                    if (Cover(x, y) == 2) {
                        popUpCard(x, y, true, zAnc, 0.0f, 15.5f * heightScale, 0u, mf);
                    } else {
                        Uint32 bm = bushSilhouette(x, y);
                        if (bm == 0u) bm = silhouette(x, y, 28);
                        if (bm == 0u) {
                            if (roundedBushFallbackSlot == 0u && sD.prop_count < kMaxProps) {
                                roundedBushFallbackSlot = BuildRoundedBushMask(sD.prop_count++);
                            }
                            bm = roundedBushFallbackSlot;
                        }
                        popUpCard(x, y, false, zAnc, 0.0f, 15.5f * heightScale, bm, mf);
                        if (Cover(x, y) == 1) {
                            popUpCard(x, y, true, zAnc + 0.04f, 0.0f, 15.5f * heightScale, 0u, mf);
                        }
                    }
                    bushShadowCore(x, y, 13.5f * heightScale);
                }
            } else if (kind[t] == 1) {
                if (mirageMode) {
                    const bool isFlatStump = DarkTile(x, y) && !Foliage(x, y);
                    if (!isFlatStump) {
                        bushShadowCore(x, y, 10.5f * heightScale, 1.5f, 2.6f);
                    }
                } else {
                    underlay(x, y);
                    popUpCard(x, y, false, z1 - 2.0f * zScale, 0.0f, 15.0f * heightScale, propSlot[t], mf);
                    bushShadowCore(x, y, 13.5f * heightScale);
                }
            } else if (kind[t] == 3) {
                /* Dark GBA trunk-shadow tile under pine trees: draw ONLY seamless grass!
                 * Real 3D Shadow Map casts the true soft diagonal tree shadow here! */
                underlay(x, y);
            } else if (kind[t] == 0) {
                const float d = sinkDepth(x, y);
                flatL(false, x, x, y, d, z0, z1, 0, mf);
                if (d < 0.0f) {
                    static const int kEdge[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
                    for (int e = 0; e < 4; ++e) {
                        const int nx = x + kEdge[e][0], ny = y + kEdge[e][1];
                        if (!inRoom(nx, ny) || Geom(nx, ny) || sinkDepth(nx, ny) > d) lip(x, y, e, d);
                    }
                }
                if (Cover(x, y)) {
                    int clear = 0;
                    for (int i = 0; i < 256; i += 3) clear += (botPix(x, y, i & 15, i >> 4) < 0);
                    if (clear >= 4) {
                        flatL(true, x, x, y, d + 0.25f, z0, z1, 0, mf);
                    } else if (outdoors && Foliage(x, y)) {
                        /* Overhanging outdoor tree tip: stand erect instead of flat pancake! */
                        popUpCard(x, y, true, z1, 0.0f, 16.0f * heightScale, 0u, 64u);
                    } else {
                        flatL(true, x, x, y, topLift, (y * 16.0f + kBaseTopLayerLift) * zScale,
                              ((y + 1) * 16.0f + kBaseTopLayerLift) * zScale, 0, 64u);
                    }
                }
            }
        }
    }

    /* Precompute 2D-unified tree base row (treeSegBot) for all foliageCanopy tiles
     * so adjacent columns of the SAME pine/broadleaf tree share 1 exact zAnchor -> ZERO cracks! */
    static int treeSegBot[64 * 64];
    for (int i = 0; i < 64 * 64; ++i) treeSegBot[i] = -1;
    for (const Run& rn : runs) {
        if (!rn.foliageCanopy) continue;
        int segBot = rn.yb;
        while (segBot >= rn.yt) {
            const int rem = segBot - rn.yt + 1;
            /* Never split a single 3- or 4-row pine/broadleaf tree across its middle! */
            const int segLen = (rem <= 4) ? rem : 3;
            const int segTop = segBot - segLen + 1;
            for (int r = segTop; r <= segBot; ++r) treeSegBot[r * 64 + rn.x] = segBot;
            segBot = segTop - 1;
        }
    }
    /* Unify treeSegBot horizontally across columns of the same tree (within +/-1 row) */
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W - 1; ++x) {
                const int a = treeSegBot[y * 64 + x];
                const int b = treeSegBot[y * 64 + (x + 1)];
                if (a >= 0 && b >= 0 && a != b && std::abs(a - b) <= 2) {
                    const int u = std::max(a, b);
                    treeSegBot[y * 64 + x] = u;
                    treeSegBot[y * 64 + (x + 1)] = u;
                }
            }
        }
    }

    /* Pass 3: Erect Pop-Up Trees + Crisp Closed Houses / Cliffs / Dungeon Walls */
    for (const Run& rn : runs) {
        const int x = rn.x, yt = rn.yt, yb = rn.yb, face = rn.face;
        const float topH = rn.topH, zFace = (yb + 1) * 16.0f * zScale;

        /* Erect Pop-Up Pine & Broadleaf Trees (Minish Woods & Hyrule):
         * Seamless grass underlay + 2D-unified upright 1:1 Capcom tree silhouettes ->
         * ZERO flat pancakes, ZERO horizontal cracks, ZERO black holes, REAL 3D shadows! */
        if (rn.foliageCanopy) {
            if (mirageMode) {
                for (int r = yt; r <= yb; ++r) {
                    if (Cover(x, r) > 0 || !DarkTile(x, r)) {
                        mirageTreeShadow(x, r, 24.0f * heightScale, kind);
                    }
                }
                continue;
            }
            for (int r = yt; r <= yb; ++r) {
                underlay(x, r);
                const int sb = std::max(r, treeSegBot[r * 64 + x]);
                const float zAnchor = (sb + 1) * 16.0f * zScale - 1.5f * zScale;
                const float hBot = (float)(sb - r) * 16.0f * heightScale;
                const float hTop = (float)(sb - r + 1) * 16.0f * heightScale;
                if (Cover(x, r) > 0) {
                    popUpCard(x, r, true, zAnchor, hBot, hTop, 0u, 64u);
                } else if (!DarkTile(x, r)) {
                    Uint32 m = bushSilhouette(x, r);
                    if (m == 0u) m = silhouette(x, r, 40);
                    popUpCard(x, r, false, zAnchor, hBot, hTop, m, 64u);
                }
            }
            continue;
        }

        /* In Mirage mode, handle outdoor cliff drops cleanly so:
         * - South-facing brown rock faces below a walkable flower plateau NEVER cast
         *   phantom shadows onto the flowers or onto themselves (s07/s08/s25 bug!).
         * - Vertical west/east cliff edges (walkable grass on left AND right) cast a
         *   clean solid shadow onto the lower path (s86/s87!) without self-shadowing.
         * - Real houses & buildings (Cover > 0 or solid roofs) cast bold, solid 3D shadows! */
        if (mirageMode && outdoors && Cover(x, yb) == 0 && Cover(x, yt) == 0) {
            const bool walkNorth = isWalkableLand(x, yt - 1) || isWalkableLand(x, yt - 2);
            const bool walkSouth = isWalkableLand(x, yb + 1) || isWalkableLand(x, yb + 2);
            const bool walkWest  = isWalkableLand(x - 1, (yt + yb) / 2);
            const bool walkEast  = isWalkableLand(x + 1, (yt + yb) / 2);
            if (walkWest && walkEast && (yb - yt + 1) >= 2) {
                const float ridgeH = 18.0f * heightScale;
                emitSolidShadowBox(x * 16.0f + 2.0f, (x + 1) * 16.0f - 2.0f, 1.0f, ridgeH,
                                   yt * 16.0f * zScale, (yb + 1) * 16.0f * zScale);
                for (int r = yt; r <= yb; ++r) {
                    casterTopY[r * 64 + x] = ridgeH + 3.0f;
                    hmap[r * 64 + x] = ridgeH;
                }
                continue;
            }
            if (walkNorth && walkSouth) {
                for (int r = yt; r <= yb; ++r) {
                    casterTopY[r * 64 + x] = 0.0f;
                    hmap[r * 64 + x] = 0.0f;
                }
                continue;
            }
        }
        /* In Mirage mode, emit watertight solid shadow blocks for houses, walls & indoor
         * obstacles so shadows have ZERO seams, ZERO gaps & ZERO corner leaks! */
        if (mirageMode) {
            const float boxH = rn.lowBlock ? (10.0f * heightScale) : topH;
            const float inset = rn.lowBlock ? 2.0f : 0.0f;
            emitSolidShadowBox(x * 16.0f + inset, (x + 1) * 16.0f - inset, 0.5f, boxH,
                               (yt * 16.0f + inset) * zScale, ((yb + 1) * 16.0f - inset) * zScale);
            for (int r = yt; r <= yb; ++r) {
                casterTopY[r * 64 + x] = rn.lowBlock ? 0.0f : (boxH + 3.0f);
                hmap[r * 64 + x] = rn.lowBlock ? 0.0f : boxH;
            }
            continue;
        }

        const bool thin = (yb - yt + 1 <= face) && !rn.lowBlock;

        Uint32 rowMask[64] = {};
        bool anyMask = false;
        if (outdoors && !rn.ledge && !rn.lowBlock) {
            for (int r = yt; r <= yb; ++r) {
                anyMask |= (rowMask[r] = Foliage(x, r) ? silhouette(x, r, 72) : 0u) != 0;
            }
        }
        for (int r = yt; r <= yb; ++r) {
            if (anyMask || r < rn.foot) underlay(x, r);
        }

        /* Pick dominant non-transparent wall color (preferring non-dark) for solid side walls */
        std::map<int, int> counts, anyCounts;
        int fill = 1, fillN = 0, anyFill = 1, anyFillN = 0;
        for (int r = yt; r <= yb; ++r) {
            for (int i = 0; i < 256; i += 4) {
                int ci = Cover(x, r) ? topIdx(x, r, i & 15, i >> 4) : -1;
                if (ci < 0) ci = botIdx(x, r, i & 15, i >> 4);
                if (ci > 0) {
                    if (++anyCounts[ci] > anyFillN) { anyFillN = anyCounts[ci]; anyFill = ci; }
                    if (!Dark555(gBgPltt[ci]) && ++counts[ci] > fillN) { fillN = counts[ci]; fill = ci; }
                }
            }
        }
        if (fillN == 0 && anyFillN > 0) { fill = anyFill; fillN = anyFillN; }
        const Uint32 fillP = fillN ? (Uint32)fill + 1u : 0u;
        const Uint32 runEmissive = TileMatFlags(yb * 64 + x) & 16u;

        /* Compact low obstacles (water boulders, woodpiles, yard fences, dungeon pots):
         * crisp front/top + clean solid-fill side & north walls (zero stretched stripes!). */
        if (rn.lowBlock) {
            const float z0 = yt * 16.0f * zScale, z1 = (yb + 1) * 16.0f * zScale;
            wallV(x, yb, z1, 0.0f, topH, 0u, fillP, kNormSouth, 64u | runEmissive);
            if (hAt(x, yt - 1) < topH) {
                wallV(x, yt, z0, 0.0f, topH, 0u, fillP, kNormNorth, 64u | 256u);
            }
            for (int b = yt; b <= yb; ++b) {
                const float bz0 = b * 16.0f * zScale, bz1 = (b + 1) * 16.0f * zScale;
                flatV(x, b, topH, bz0, bz1, 0u, fillP, 64u | runEmissive);
                if (hAt(x - 1, b) < topH && x > 0) sideV(x, b, false, bz0, bz1, topH, (Uint32)fill, 0u);
                if (hAt(x + 1, b) < topH && x < W - 1) sideV(x, b, true, bz0, bz1, topH, (Uint32)fill, 0u);
            }
            continue;
        }

        /* Architectural Walls, Houses & Cliffs */
        for (int i = 0; i < face; ++i) {
            wallV(x, yb - i, zFace, i * rn.faceH, rn.faceH, rowMask[yb - i], fillP, kNormSouth, 64u | runEmissive);
        }
        const float thinDepth = 8.0f * zScale;
        const float zBack = thin ? (zFace - thinDepth) : (rn.foot * 16.0f * zScale);
        if (!anyMask && hAt(x, thin ? (yb - 1) : (rn.foot - 1)) < topH) {
            wallV(x, yt, zBack, 0.0f, topH, 0u, fillP, kNormNorth, 64u | 256u);
        }

        auto artRow = [&](int b) { return thin ? yt : std::max(yt, b - face); };
        if (thin) {
            flatV(x, yt, topH, zFace - thinDepth, zFace, rowMask[yt], anyMask ? 0u : fillP, 64u | runEmissive);
        } else {
            for (int b = rn.foot; b <= yb; ++b) {
                const int r = artRow(b);
                flatV(x, r, topH, b * 16.0f * zScale, (b + 1) * 16.0f * zScale, rowMask[r],
                      rowMask[r] ? 0u : fillP, 64u | runEmissive);
            }
        }
        for (int b = thin ? yb : rn.foot; b <= yb; ++b) {
            const float z0 = thin ? (zFace - thinDepth) : (b * 16.0f * zScale);
            const float z1 = thin ? zFace : ((b + 1) * 16.0f * zScale);
            const int r = artRow(b);
            if (rowMask[r] != 0u) continue;
            if (hAt(x - 1, b) < topH && x > 0) sideV(x, r, false, z0, z1, topH, (Uint32)fill, 0u);
            if (hAt(x + 1, b) < topH && x < W - 1) sideV(x, r, true, z0, z1, topH, (Uint32)fill, 0u);
        }
    }

    if (topBelow) {
        constexpr float kBelow = 64.0f;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (!TopTileEmpty(x, y))
                    flatL(true, x, x, y, -kBelow, y * 16.0f * zScale - kBelow, (y + 1) * 16.0f * zScale - kBelow, 0, 0u);
    }

    /* Outdoor horizon extension margin (prevents black void around room edges;
     * matFlags |= 32u suppresses phantom shadow casting from extrapolated border tiles). */
    const int margin = outdoors ? 20 : 0;
    for (int y = -margin; y < H + margin; ++y) {
        for (int x = -margin; x < W + margin; ++x) {
            if (inRoom(x, y)) continue;
            const int ex = std::clamp(x, 0, W - 1), ey = std::clamp(y, 0, H - 1);
            const float h = hAt(ex, ey);
            const Uint32 mf = TileMatFlags(ey * 64 + ex) | 32u;
            flatL(false, x, ex, ey, h, y * 16.0f * zScale, (y + 1) * 16.0f * zScale, 0, mf);
            if (Cover(ex, ey)) flatL(true, x, ex, ey, h + 0.04f, y * 16.0f * zScale, (y + 1) * 16.0f * zScale, 0, 32u);
        }
    }

    /* Build smooth 256x256 VirtualHeightTex for Diorama Mirage mode ONLY for tall
     * canopies, houses & walls (>= 18px) — short props/bushes/stumps stay strictly 0.0
     * so big tree shadows flow continuously without bright 16x16 square cutouts!
     * Two passes of soft blur eliminate any straight 16x16 tile seams! */
    /* Seal any 1-tile dark seam/notch between adjacent tall tree canopies or walls
     * so neighbor shadow boxes NEVER cast a rectangular cutout into a canopy seam! */
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const int t = y * 64 + x;
            if (!Geom(x, y) || casterTopY[t] >= 16.0f * heightScale) continue;
            const float cL = inRoom(x - 1, y) ? casterTopY[y * 64 + (x - 1)] : 0.0f;
            const float cR = inRoom(x + 1, y) ? casterTopY[y * 64 + (x + 1)] : 0.0f;
            const float cU = inRoom(x, y - 1) ? casterTopY[(y - 1) * 64 + x] : 0.0f;
            const float cD = inRoom(x, y + 1) ? casterTopY[(y + 1) * 64 + x] : 0.0f;
            if (cL >= 18.0f * heightScale && cR >= 18.0f * heightScale) {
                casterTopY[t] = std::min(cL, cR);
            } else if (cU >= 18.0f * heightScale && cD >= 18.0f * heightScale) {
                casterTopY[t] = std::min(cU, cD);
            }
        }
    }

    float actualMaxH = std::max(40.0f, 44.0f * heightScale);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const int t = y * 64 + x;
            float vh = casterTopY[t];
            if (kind[t] == 2) vh = std::max(vh, hmap[t]);
            if (vh > actualMaxH) actualMaxH = vh;
        }
    }
    sD.max_virtual_height = actualMaxH;

    static float rawHf[256 * 256], tmpHf[256 * 256];
    for (int hy = 0; hy < 256; ++hy) {
        const int ty = std::clamp((hy * H) / 256, 0, std::max(0, H - 1));
        for (int hx = 0; hx < 256; ++hx) {
            const int tx = std::clamp((hx * W) / 256, 0, std::max(0, W - 1));
            const int t = ty * 64 + tx;
            float vh = casterTopY[t];
            if (kind[t] == 2) {
                vh = std::max(vh, hmap[t]);
            } else if (kind[t] == 0 && Cover(tx, ty) > 0 && outdoors && Foliage(tx, ty)) {
                vh = std::max(vh, 24.0f * heightScale);
            }
            /* Only tall canopies & buildings lift receiver height; short props/stumps stay 0! */
            if (vh < 16.0f * heightScale) vh = 0.0f;
            rawHf[hy * 256 + hx] = std::clamp(vh / actualMaxH, 0.0f, 1.0f);
        }
    }
    /* Two smooth passes strictly within elevated footprints + soft feather -> zero seams! */
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < 256; ++y) {
            const int ym = std::max(0, y - 1), yp = std::min(255, y + 1);
            for (int x = 0; x < 256; ++x) {
                const int xm = std::max(0, x - 1), xp = std::min(255, x + 1);
                const float c = rawHf[y * 256 + x];
                const float avg = (c * 4.0f + rawHf[y * 256 + xm] + rawHf[y * 256 + xp] +
                                   rawHf[ym * 256 + x] + rawHf[yp * 256 + x]) * 0.125f;
                tmpHf[y * 256 + x] = (c > 0.01f) ? std::max(c, avg) : avg * 0.45f;
            }
        }
        std::memcpy(rawHf, tmpHf, sizeof(rawHf));
    }
    for (int i = 0; i < 256 * 256; ++i) {
        sD.height_pixels[i] = (Uint8)std::clamp((int)(rawHf[i] * 255.0f + 0.5f), 0, 255);
    }

    sD.map_vert_count = n;
}

const u8 kObjSize[3][4][2] = {
    { { 8, 8 }, { 16, 16 }, { 32, 32 }, { 64, 64 } },
    { { 16, 8 }, { 32, 8 }, { 32, 16 }, { 64, 32 } },
    { { 8, 16 }, { 8, 32 }, { 16, 32 }, { 32, 64 } },
};

struct ObjRect {
    int x, y, w, h, sw, sh;
    float uv[4][2];
    Uint32 tile, pal, rowParam;
};

bool DecodeObj(int i, bool obj1d, ObjRect& o) {
    const u16 a0 = gOamMem[i * 4 + 0], a1 = gOamMem[i * 4 + 1], a2 = gOamMem[i * 4 + 2];
    const bool affine = (a0 & 0x100) != 0;
    if (!affine && (a0 & 0x200)) return false;
    if (((a0 >> 10) & 3) == 2) return false;
    const int shape = (a0 >> 14) & 3;
    if (shape == 3) return false;
    const int size = (a1 >> 14) & 3;
    o.sw = kObjSize[shape][size][0];
    o.sh = kObjSize[shape][size][1];
    const bool dbl = affine && (a0 & 0x200);
    o.w = dbl ? o.sw * 2 : o.sw;
    o.h = dbl ? o.sh * 2 : o.sh;
    o.y = a0 & 0xFF;
    if (o.y >= 160) o.y -= 256;
    o.x = a1 & 0x1FF;
    if (o.x >= Port_Widescreen_EffectiveViewWidth()) o.x -= 512;
    if (affine) {
        const int g = (a1 >> 9) & 31;
        const float pa = (s16)gOamMem[g * 16 + 3] / 256.0f, pb = (s16)gOamMem[g * 16 + 7] / 256.0f;
        const float pc = (s16)gOamMem[g * 16 + 11] / 256.0f, pd = (s16)gOamMem[g * 16 + 15] / 256.0f;
        for (int k = 0; k < 4; ++k) {
            const float dx = (k & 1 ? 0.5f : -0.5f) * o.w, dy = (k & 2 ? 0.5f : -0.5f) * o.h;
            o.uv[k][0] = pa * dx + pb * dy + o.sw * 0.5f;
            o.uv[k][1] = pc * dx + pd * dy + o.sh * 0.5f;
        }
    } else {
        const bool hf = (a1 & 0x1000) != 0, vf = (a1 & 0x2000) != 0;
        for (int k = 0; k < 4; ++k) {
            o.uv[k][0] = ((k & 1) != 0) != hf ? (float)o.sw : 0.0f;
            o.uv[k][1] = ((k & 2) != 0) != vf ? (float)o.sh : 0.0f;
        }
    }
    const bool b8 = (a0 & 0x2000) != 0;
    o.tile = a2 & 0x3FF;
    o.pal = a2 >> 12;
    const Uint32 perRow = obj1d ? (Uint32)(o.sw / 8) * (b8 ? 2u : 1u) : 32u;
    o.rowParam = perRow | (b8 ? 256u : 0u) | ((Uint32)(o.sw / 8 - 1) << 9) | ((Uint32)(o.sh / 8 - 1) << 12);
    return true;
}

SDL_GPUShader* MakeShader(SDL_GPUDevice* dev, const unsigned char* code, size_t len, SDL_GPUShaderStage stage,
                          Uint32 nSamp, Uint32 nUbo, const char* lbl) {
    SDL_GPUShaderCreateInfo ci{};
    ci.code = code;
    ci.code_size = len;
    ci.entrypoint = "main";
    ci.format = SDL_GPU_SHADERFORMAT_SPIRV;
    ci.stage = stage;
    ci.num_samplers = nSamp;
    ci.num_uniform_buffers = nUbo;
    SDL_GPUShader* s = SDL_CreateGPUShader(dev, &ci);
    if (!s) std::fprintf(stderr, "[hd2d-diorama] shader %s failed: %s\n", lbl, SDL_GetError());
    return s;
}

SDL_GPUTexture* MakeTex(SDL_GPUDevice* dev, Uint32 w, Uint32 h, SDL_GPUTextureFormat fmt,
                        SDL_GPUTextureUsageFlags usage) {
    SDL_GPUTextureCreateInfo ci{};
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = fmt;
    ci.usage = usage;
    ci.width = w;
    ci.height = h;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    return SDL_CreateGPUTexture(dev, &ci);
}

void RelTex(SDL_GPUDevice* dev, SDL_GPUTexture*& t) {
    if (t && dev) SDL_ReleaseGPUTexture(dev, t);
    t = nullptr;
}

void ReleaseSizedTargets(SDL_GPUDevice* dev) {
    if (dev && (sD.shadow_tex || sD.scene_tex || sD.depth_tex || sD.dof_tmp || sD.dof_out || sD.bloom_down[0] ||
                sD.bloom_up[0])) {
        SDL_WaitForGPUIdle(dev);
    }
    RelTex(dev, sD.shadow_tex);
    RelTex(dev, sD.scene_tex);
    RelTex(dev, sD.depth_tex);
    RelTex(dev, sD.dof_tmp);
    RelTex(dev, sD.dof_out);
    for (int i = 0; i < kMaxBloomLevels; ++i) {
        RelTex(dev, sD.bloom_down[i]);
        sD.bloom_w[i] = 0; sD.bloom_h[i] = 0;
    }
    for (int i = 0; i < kMaxBloomLevels - 1; ++i) {
        RelTex(dev, sD.bloom_up[i]);
    }
    sD.shadow_size = 0;
    sD.scene_w = sD.scene_h = 0;
    sD.dof_w = sD.dof_h = 0;
    sD.targets_cleared = false;
}

bool EnsureInit(const Hd2dDioramaSharedGpu& sh) {
    if (sD.ready) return true;
    if (sD.init_tried) return false;
    sD.init_tried = true;
    SDL_GPUDevice* dev = sh.dev;
    sD.dev = dev;

    const SDL_GPUTextureUsageFlags samp = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    if (!SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_R8_UINT, SDL_GPU_TEXTURETYPE_2D, samp) ||
        !SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_R16_UINT, SDL_GPU_TEXTURETYPE_2D, samp)) {
        std::fprintf(stderr, "[hd2d-diorama] device lacks R8_UINT/R16_UINT sampling\n");
        return false;
    }

    /* Depth format for scene (D32_FLOAT preferred) & shadow map (depth + sampler). */
    const SDL_GPUTextureUsageFlags depUse = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    const SDL_GPUTextureUsageFlags shUse = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;

    sD.depth_fmt = SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTURETYPE_2D, depUse)
                       ? SDL_GPU_TEXTUREFORMAT_D32_FLOAT
                       : SDL_GPU_TEXTUREFORMAT_D16_UNORM;
    sD.shadow_fmt = SDL_GPUTextureSupportsFormat(dev, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTURETYPE_2D, shUse)
                        ? SDL_GPU_TEXTUREFORMAT_D32_FLOAT
                        : SDL_GPU_TEXTUREFORMAT_D16_UNORM;

    sD.vs_shadow = MakeShader(dev, kDioramaShadowVertSpv, sizeof(kDioramaShadowVertSpv), SDL_GPU_SHADERSTAGE_VERTEX, 0,
                              1, "diorama_shadow.vert");
    sD.fs_shadow = MakeShader(dev, kDioramaShadowFragSpv, sizeof(kDioramaShadowFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT,
                              3, 0, "diorama_shadow.frag");
    sD.vs_scene = MakeShader(dev, kDioramaSceneVertSpv, sizeof(kDioramaSceneVertSpv), SDL_GPU_SHADERSTAGE_VERTEX, 0, 1,
                             "diorama_scene.vert");
    sD.fs_scene = MakeShader(dev, kDioramaSceneFragSpv, sizeof(kDioramaSceneFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT, 7,
                             2, "diorama_scene.frag");
    sD.vs_mirage = MakeShader(dev, kMirageSceneVertSpv, sizeof(kMirageSceneVertSpv), SDL_GPU_SHADERSTAGE_VERTEX, 0, 1,
                              "mirage_scene.vert");
    sD.fs_mirage = MakeShader(dev, kMirageSceneFragSpv, sizeof(kMirageSceneFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT, 5,
                              2, "mirage_scene.frag");
    sD.fs_mirage_mobile = MakeShader(dev, kMirageMobileFragSpv, sizeof(kMirageMobileFragSpv),
                                     SDL_GPU_SHADERSTAGE_FRAGMENT, 3, 2, "mirage_mobile.frag");
    sD.fs_bloom_pre = MakeShader(dev, kDioramaBloomPreFragSpv, sizeof(kDioramaBloomPreFragSpv),
                                 SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1, "diorama_bloom_pre.frag");
    sD.fs_dof = MakeShader(dev, kDioramaDofFragSpv, sizeof(kDioramaDofFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 1,
                           "diorama_dof.frag");
    sD.fs_comp = MakeShader(dev, kDioramaCompFragSpv, sizeof(kDioramaCompFragSpv), SDL_GPU_SHADERSTAGE_FRAGMENT, 5, 1,
                            "diorama_comp.frag");
    sD.fs_comp_mobile = MakeShader(dev, kDioramaCompMobileFragSpv, sizeof(kDioramaCompMobileFragSpv),
                                   SDL_GPU_SHADERSTAGE_FRAGMENT, 2, 1, "diorama_comp_mobile.frag");

    if (!sD.vs_shadow || !sD.fs_shadow || !sD.vs_scene || !sD.fs_scene || !sD.vs_mirage || !sD.fs_mirage ||
        !sD.fs_bloom_pre || !sD.fs_dof || !sD.fs_comp) {
        Hd2d_Diorama_Shutdown(dev);
        sD.init_tried = true;
        return false;
    }

    SDL_GPUVertexBufferDescription vbd{};
    vbd.slot = 0;
    vbd.pitch = sizeof(DioramaVert);
    vbd.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attrs[4]{};
    attrs[0] = { 0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, (Uint32)offsetof(DioramaVert, pos) };
    attrs[1] = { 1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, (Uint32)offsetof(DioramaVert, norm) };
    attrs[2] = { 2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, (Uint32)offsetof(DioramaVert, uv) };
    attrs[3] = { 3, 0, SDL_GPU_VERTEXELEMENTFORMAT_UINT4, (Uint32)offsetof(DioramaVert, p) };

    /* 1. Depth-only Shadow Map pipeline (with hardware slope depth bias -> zero acne!). */
    {
        SDL_GPUGraphicsPipelineCreateInfo pci{};
        pci.vertex_shader = sD.vs_shadow;
        pci.fragment_shader = sD.fs_shadow;
        pci.vertex_input_state.vertex_buffer_descriptions = &vbd;
        pci.vertex_input_state.num_vertex_buffers = 1;
        pci.vertex_input_state.vertex_attributes = attrs;
        pci.vertex_input_state.num_vertex_attributes = 4;
        pci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pci.rasterizer_state.enable_depth_bias = true;
        pci.rasterizer_state.depth_bias_constant_factor = 1.5f;
        pci.rasterizer_state.depth_bias_slope_factor = 2.0f;
        pci.depth_stencil_state.enable_depth_test = true;
        pci.depth_stencil_state.enable_depth_write = true;
        pci.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        pci.target_info.num_color_targets = 0;
        pci.target_info.has_depth_stencil_target = true;
        pci.target_info.depth_stencil_format = sD.shadow_fmt;
        sD.pipe_shadow = SDL_CreateGPUGraphicsPipeline(dev, &pci);
    }

    /* 2. Main 3D Diorama Scene pipelines (room: depth write ON; sprites: depth test ON, write OFF). */
    {
        SDL_GPUColorTargetDescription ctd{};
        ctd.format = sh.hdr_fmt;
        SDL_GPUGraphicsPipelineCreateInfo pci{};
        pci.vertex_shader = sD.vs_scene;
        pci.fragment_shader = sD.fs_scene;
        pci.vertex_input_state.vertex_buffer_descriptions = &vbd;
        pci.vertex_input_state.num_vertex_buffers = 1;
        pci.vertex_input_state.vertex_attributes = attrs;
        pci.vertex_input_state.num_vertex_attributes = 4;
        pci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pci.depth_stencil_state.enable_depth_test = true;
        pci.depth_stencil_state.enable_depth_write = true;
        pci.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        pci.target_info.num_color_targets = 1;
        pci.target_info.color_target_descriptions = &ctd;
        pci.target_info.has_depth_stencil_target = true;
        pci.target_info.depth_stencil_format = sD.depth_fmt;
        sD.pipe_scene = SDL_CreateGPUGraphicsPipeline(dev, &pci);

        pci.depth_stencil_state.enable_depth_write = false;
        sD.pipe_sprite = SDL_CreateGPUGraphicsPipeline(dev, &pci);
    }

    /* 2b. Diorama Mirage continuous single-quad scene pipeline (no depth target needed!). */
    {
        SDL_GPUColorTargetDescription ctd{};
        ctd.format = sh.hdr_fmt;
        SDL_GPUGraphicsPipelineCreateInfo pci{};
        pci.vertex_shader = sD.vs_mirage;
        pci.fragment_shader = sD.fs_mirage;
        pci.vertex_input_state.vertex_buffer_descriptions = &vbd;
        pci.vertex_input_state.num_vertex_buffers = 1;
        pci.vertex_input_state.vertex_attributes = attrs;
        pci.vertex_input_state.num_vertex_attributes = 4;
        pci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        pci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        pci.target_info.num_color_targets = 1;
        pci.target_info.color_target_descriptions = &ctd;
        sD.pipe_mirage = SDL_CreateGPUGraphicsPipeline(dev, &pci);
        if (sD.fs_mirage_mobile) {
            pci.fragment_shader = sD.fs_mirage_mobile;
            sD.pipe_mirage_mobile = SDL_CreateGPUGraphicsPipeline(dev, &pci);
        }
    }

    /* 3. Fullscreen post-processing pipelines (Bloom prefilter, DoF, Final Composite). */
    auto makeQuad = [&](SDL_GPUShader* fs, SDL_GPUTextureFormat fmt) -> SDL_GPUGraphicsPipeline* {
        SDL_GPUColorTargetDescription ctd{};
        ctd.format = fmt;
        SDL_GPUGraphicsPipelineCreateInfo pci{};
        pci.vertex_shader = sh.vert_quad;
        pci.fragment_shader = fs;
        pci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
        pci.target_info.num_color_targets = 1;
        pci.target_info.color_target_descriptions = &ctd;
        return SDL_CreateGPUGraphicsPipeline(dev, &pci);
    };
    const SDL_GPUTextureFormat bFmt = (sh.bloom_fmt != SDL_GPU_TEXTUREFORMAT_INVALID) ? sh.bloom_fmt : sh.hdr_fmt;
    sD.pipe_bloom_pre = makeQuad(sD.fs_bloom_pre, bFmt);
    sD.pipe_dof = makeQuad(sD.fs_dof, sh.hdr_fmt);
    sD.pipe_comp = makeQuad(sD.fs_comp, sh.swap_fmt);
    if (sD.fs_comp_mobile) {
        sD.pipe_comp_mobile = makeQuad(sD.fs_comp_mobile, sh.swap_fmt);
    }

    /* Shadow sampler (nearest clamp-to-edge for manual PCF comparisons). */
    {
        SDL_GPUSamplerCreateInfo sci{};
        sci.min_filter = SDL_GPU_FILTER_NEAREST;
        sci.mag_filter = SDL_GPU_FILTER_NEAREST;
        sci.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sci.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sci.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sci.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sD.sampler_shadow = SDL_CreateGPUSampler(dev, &sci);
    }

    /* Live GBA decode + Mirage VirtualHeightTex textures. */
    sD.vram_tex = MakeTex(dev, 256, 384, SDL_GPU_TEXTUREFORMAT_R8_UINT, samp);
    sD.map_tex = MakeTex(dev, 128, 256, SDL_GPU_TEXTUREFORMAT_R16_UINT, samp);
    sD.pal_tex = MakeTex(dev, 512, 1, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, samp);
    sD.bgaux_tex = MakeTex(dev, MODE1_GBA_WIDTH, 480, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, samp);
    sD.mask_tex = MakeTex(dev, 256, 256, SDL_GPU_TEXTUREFORMAT_R8_UNORM, samp);
    sD.height_tex = MakeTex(dev, 256, 256, SDL_GPU_TEXTUREFORMAT_R8_UNORM, samp);

    {
        SDL_GPUBufferCreateInfo bci{};
        bci.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
        bci.size = (Uint32)((kMaxMapVerts + kMaxDynVerts) * sizeof(DioramaVert));
        sD.vert_buf = SDL_CreateGPUBuffer(dev, &bci);

        SDL_GPUTransferBufferCreateInfo tci{};
        tci.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        tci.size = kVramBytes + 2 * kMapBytes + kPalBytes + kBgAuxBytes + (Uint32)(kMaxDynVerts * sizeof(DioramaVert));
        sD.xfer_dyn = SDL_CreateGPUTransferBuffer(dev, &tci);

        tci.size = (Uint32)(sizeof(sD.map_verts) + sizeof(sD.mask_pixels) + sizeof(sD.height_pixels));
        sD.xfer_map = SDL_CreateGPUTransferBuffer(dev, &tci);
    }

    if (!sD.pipe_shadow || !sD.pipe_scene || !sD.pipe_sprite || !sD.pipe_mirage || !sD.pipe_bloom_pre || !sD.pipe_dof ||
        !sD.pipe_comp || !sD.sampler_shadow || !sD.vram_tex || !sD.map_tex || !sD.pal_tex || !sD.bgaux_tex ||
        !sD.mask_tex || !sD.height_tex || !sD.vert_buf || !sD.xfer_dyn || !sD.xfer_map) {
        Hd2d_Diorama_Shutdown(dev);
        sD.init_tried = true;
        return false;
    }

    sD.ready = true;
    std::fprintf(stderr, "[hd2d-diorama] 5-pass 2.5D Diorama pipeline ready (SPIR-V Vulkan 1.1, shadow_fmt=%d)\n",
                 (int)sD.shadow_fmt);
    return true;
}

bool EnsureTargets(const Hd2dDioramaSharedGpu& sh, int swapW, int swapH, int preset) {
#ifdef __ANDROID__
    /* Multi-GPU Android TBDR scalability (POCO X6 Pro 2712x1220 Mali-G615, Mi A3, Odin 3):
     * Respects explicit manual Internal Scale (1x..4x) from Bloco 7 when set (> 0);
     * otherwise auto-tunes sceneScale for ultra-high-res screens (> 2000px wide) so
     * Balanced stays locked at 60 FPS while walking while remaining ~4x native GBA res! */
    const int wantShadow = (preset <= HD2D_PRESET_LOW) ? 512 : (preset == HD2D_PRESET_MEDIUM ? 1024 : 2048);
    const bool ultraHiRes = (std::max(swapW, swapH) > 2000);
    const float lowScale = sh.low_end_mobile ? 0.34f : (ultraHiRes ? 0.34f : 0.38f);
    const float medScale = ultraHiRes ? 0.50f : 0.68f;
    const float hiScale = ultraHiRes ? 0.76f : 1.0f;
    float sceneScale = (preset <= HD2D_PRESET_LOW) ? lowScale : (preset == HD2D_PRESET_MEDIUM ? medScale : hiScale);
    const Hd2dConfig* hcfg = Hd2d_Config_Get();
    const int userScale = hcfg ? hcfg->internal_scale_override : 0;
    if (userScale >= 1 && userScale <= 4) {
        const float targetW = (float)(std::max(240, virtuappu_mode1_frame_width()) * userScale);
        sceneScale = std::clamp(targetW / (float)std::max(1, swapW), 0.25f, 1.0f);
    }
    const float dofScale = (preset <= HD2D_PRESET_LOW)
                               ? 0.25f
                               : (preset == HD2D_PRESET_MEDIUM ? (ultraHiRes ? 0.34f : 0.45f)
                                                               : (ultraHiRes ? 0.52f : 0.65f));
#else
    const int wantShadow = (preset >= HD2D_PRESET_HIGH) ? 2048 : 1024;
    const float sceneScale = (preset <= HD2D_PRESET_LOW) ? 0.75f : (preset == HD2D_PRESET_MEDIUM ? 0.85f : 1.0f);
    const float dofScale = (preset >= HD2D_PRESET_HIGH) ? 0.75f : 0.50f;
#endif
    const int wantSceneW = std::max(64, (int)(swapW * sceneScale));
    const int wantSceneH = std::max(64, (int)(swapH * sceneScale));
    const int wantDofW = std::max(32, (int)(swapW * dofScale));
    const int wantDofH = std::max(32, (int)(swapH * dofScale));

    if (sD.shadow_size == wantShadow && sD.scene_w == wantSceneW && sD.scene_h == wantSceneH &&
        sD.dof_w == wantDofW && sD.dof_h == wantDofH && sD.scene_tex && sD.shadow_tex && sD.dof_out) {
        return true;
    }

    ReleaseSizedTargets(sh.dev);
    const SDL_GPUTextureUsageFlags rtUse = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    const SDL_GPUTextureUsageFlags depUse = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
    const SDL_GPUTextureUsageFlags shUse = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    const SDL_GPUTextureFormat bFmt = (sh.bloom_fmt != SDL_GPU_TEXTUREFORMAT_INVALID) ? sh.bloom_fmt : sh.hdr_fmt;

    sD.shadow_tex = MakeTex(sh.dev, (Uint32)wantShadow, (Uint32)wantShadow, sD.shadow_fmt, shUse);
    sD.scene_tex = MakeTex(sh.dev, (Uint32)wantSceneW, (Uint32)wantSceneH, sh.hdr_fmt, rtUse);
    sD.depth_tex = MakeTex(sh.dev, (Uint32)wantSceneW, (Uint32)wantSceneH, sD.depth_fmt, depUse);
    sD.dof_tmp = MakeTex(sh.dev, (Uint32)wantDofW, (Uint32)wantDofH, sh.hdr_fmt, rtUse);
    sD.dof_out = MakeTex(sh.dev, (Uint32)wantDofW, (Uint32)wantDofH, sh.hdr_fmt, rtUse);

    int bw = std::max(16, wantSceneW / 4);
    int bh = std::max(16, wantSceneH / 4);
    for (int i = 0; i < kMaxBloomLevels; ++i) {
        sD.bloom_w[i] = bw;
        sD.bloom_h[i] = bh;
        sD.bloom_down[i] = MakeTex(sh.dev, (Uint32)bw, (Uint32)bh, bFmt, rtUse);
        if (i < kMaxBloomLevels - 1) {
            sD.bloom_up[i] = MakeTex(sh.dev, (Uint32)bw, (Uint32)bh, bFmt, rtUse);
        }
        bw = std::max(8, bw / 2);
        bh = std::max(8, bh / 2);
    }

    if (!sD.shadow_tex || !sD.scene_tex || !sD.depth_tex || !sD.dof_tmp || !sD.dof_out || !sD.bloom_down[0] ||
        !sD.bloom_up[0]) {
        ReleaseSizedTargets(sh.dev);
        return false;
    }

    sD.shadow_size = wantShadow;
    sD.scene_w = wantSceneW;
    sD.scene_h = wantSceneH;
    sD.dof_w = wantDofW;
    sD.dof_h = wantDofH;
    return true;
}

void GatherFadeActors(DioramaSceneUbo& u, float heightScale, float zScale) {
    int n = 0;
    const float lift = kBaseTopLayerLift * heightScale;
    auto add = [&](const Entity& e) {
        if (n >= 16) return;
        u.actors[n][0] = (float)(e.x.HALF.HI - gRoomControls.origin_x);
        u.actors[n][1] = (e.collisionLayer == 2 ? lift : 0.0f) + std::max(0.0f, -(float)e.z.HALF.HI);
        u.actors[n][2] = (float)(e.y.HALF.HI - gRoomControls.origin_y) * zScale;
        u.actors[n][3] = 0.0f;
        ++n;
    };
    add(gPlayerEntity.base);
    for (int l = 0; l < 9; ++l) {
        LinkedList* list = &gEntityLists[l];
        int guard = 0;
        for (Entity* e = list->first; e && e != (Entity*)list && guard < 128; e = e->next, ++guard) {
            if (e->kind == ENEMY) add(*e);
        }
    }
    u.extraFlags[3] = (float)n;
}

} // namespace

bool Hd2d_Diorama_IsApplicable(void) {
    return gMain.task == TASK_GAME && gMain.state == GAMETASK_MAIN && gMain.substate != GAMEMAIN_SUBTASK &&
           gMain.substate != GAMEMAIN_BARRELUPDATE && gMapBottom.bgSettings != nullptr && gRoomControls.width != 0 &&
           gRoomControls.width <= 1024 && gRoomControls.height <= 1024 &&
           !(gRoomControls.area == AREA_BEANSTALKS && (gRoomControls.scroll_flags & 1)) && BottomMapShown();
}

void Hd2d_Diorama_Shutdown(SDL_GPUDevice* dev) {
    if (!dev) dev = sD.dev;
    if (dev) {
        ReleaseSizedTargets(dev);
        RelTex(dev, sD.vram_tex);
        RelTex(dev, sD.map_tex);
        RelTex(dev, sD.pal_tex);
        RelTex(dev, sD.bgaux_tex);
        RelTex(dev, sD.mask_tex);
        RelTex(dev, sD.height_tex);
        if (sD.vert_buf) { SDL_ReleaseGPUBuffer(dev, sD.vert_buf); sD.vert_buf = nullptr; }
        if (sD.xfer_dyn) { SDL_ReleaseGPUTransferBuffer(dev, sD.xfer_dyn); sD.xfer_dyn = nullptr; }
        if (sD.xfer_map) { SDL_ReleaseGPUTransferBuffer(dev, sD.xfer_map); sD.xfer_map = nullptr; }
        if (sD.sampler_shadow) { SDL_ReleaseGPUSampler(dev, sD.sampler_shadow); sD.sampler_shadow = nullptr; }
        auto relP = [dev](SDL_GPUGraphicsPipeline*& p) {
            if (p) { SDL_ReleaseGPUGraphicsPipeline(dev, p); p = nullptr; }
        };
        auto relS = [dev](SDL_GPUShader*& s) {
            if (s) { SDL_ReleaseGPUShader(dev, s); s = nullptr; }
        };
        relP(sD.pipe_shadow); relP(sD.pipe_scene); relP(sD.pipe_sprite); relP(sD.pipe_mirage);
        relP(sD.pipe_mirage_mobile); relP(sD.pipe_bloom_pre); relP(sD.pipe_dof); relP(sD.pipe_comp);
        relP(sD.pipe_comp_mobile);
        relS(sD.vs_shadow); relS(sD.fs_shadow); relS(sD.vs_scene); relS(sD.fs_scene);
        relS(sD.vs_mirage); relS(sD.fs_mirage); relS(sD.fs_mirage_mobile);
        relS(sD.fs_bloom_pre); relS(sD.fs_dof); relS(sD.fs_comp); relS(sD.fs_comp_mobile);
    }
    sD.dev = nullptr;
    sD.ready = false;
    sD.init_tried = false;
    sD.targets_cleared = false;
    sD.static_tex_cleared = false;
    sD.map_key = 0;
    sD.map_vert_count = 0;
}

void Hd2d_Diorama_PrepareTargetsBeforeCmd(const Hd2dDioramaSharedGpu& sh, int swap_w, int swap_h, int preset) {
    if (swap_w <= 0 || swap_h <= 0) return;
    if (!EnsureInit(sh)) return;
    EnsureTargets(sh, swap_w, swap_h, preset);
}

bool Hd2d_Diorama_Render(SDL_GPUCommandBuffer* cmd, const Hd2dDioramaSharedGpu& sh, SDL_GPUTexture* swap_tex,
                         int swap_w, int swap_h, SDL_GPUTexture* original_tex, SDL_GPUTexture* world_color,
                         SDL_GPUTexture* world_meta, SDL_GPUTexture* mat_tex, SDL_GPUTexture* hud_color,
                         SDL_GPUTexture* occ_tex, SDL_GPUBuffer* particle_vb, int particle_verts, int log_w, int log_h,
                         int view_scroll_y, const Hd2dWorldSnapshot* world, const Hd2dConfig* cfg) {
    if (!sD.ready && !EnsureInit(sh)) {
        return false;
    }
    /* NEVER release/recreate textures inside an open command buffer (PrepareTargetsBeforeCmd
     * handles all resizes safely after SDL_WaitForGPUIdle before acquiring cmd!). */
    if (!sD.scene_tex || !sD.shadow_tex || !sD.dof_out || !sD.bloom_down[0] || !sD.bloom_up[0]) {
        if (!EnsureTargets(sh, swap_w, swap_h, cfg->preset)) {
            return false;
        }
    }

    const bool mirageMode = (cfg->render_mode == HD2D_MODE_MIRAGE) && world_color && world_meta && mat_tex;
    const int viewW = Port_Widescreen_EffectiveViewWidth();
    const float scrollX = (float)(gRoomControls.scroll_x - gRoomControls.origin_x);
    const float scrollY = (float)(gRoomControls.scroll_y - gRoomControls.origin_y);
    const float viewScrollY = (view_scroll_y >= 0 && log_h > 160) ? (float)view_scroll_y : scrollY;
    const bool obj1d = (gIoMem[0] & 0x40) != 0;
    const float hScale = cfg->diorama_height_scale;
    const float topLift = kBaseTopLayerLift * hScale;

    /* Telephoto Diorama camera math:
     * zScale = 1/sin(pitch) compensates vertical perspective foreshortening so 16x16
     * tiles stay 100% square in the center, and narrow FOV (18-22 deg) eliminates
     * wide-angle trapezoid stretching on the left/right edges! */
    const float pitchRad = cfg->diorama_pitch_deg * kPi / 180.0f;
    const float sinPitch = std::max(0.35f, std::sin(pitchRad));
    const float zScale = 1.0f / sinPitch;

    /* Compute sun direction early so Mirage OBJ shadow proxies can face the sun
     * horizontally and cast 100% full-width character shadows at ANY sun azimuth!
     * When Day/Night Cycle is active outdoors, user Sun Azimuth / Elevation sliders
     * apply live offsets on top of the Day/Night sun arc so sliders ALWAYS respond! */
    const float azUserDelta = cfg->diorama_sun_azimuth - 33.0f;
    const float elUserDelta = cfg->diorama_sun_elevation - 42.0f;
    const float effAzDeg = world->day_night_active ? (world->day_sun_azimuth_deg + azUserDelta) : cfg->diorama_sun_azimuth;
    const float effElDeg = world->day_night_active
                               ? std::clamp(world->day_sun_elevation_deg + elUserDelta, 18.0f, 75.0f)
                               : cfg->diorama_sun_elevation;
    const float azRad = effAzDeg * kPi / 180.0f;
    const float elRad = effElDeg * kPi / 180.0f;
    const float sunDir[3] = {
        std::cos(elRad) * std::cos(azRad),
        std::sin(elRad),
        std::cos(elRad) * std::sin(azRad),
    };
    const float sunRightLen = std::max(1e-4f, std::sqrt(sunDir[0] * sunDir[0] + sunDir[2] * sunDir[2]));
    const float sunRightX = -sunDir[2] / sunRightLen;
    const float sunRightZ = sunDir[0] / sunRightLen;

    /* 1. Rebuild static room mesh + smooth VirtualHeightTex when room or pitch changes. */
    const Uint64 key = ComputeMapKey();
    bool mapDirty = (key != sD.map_key) || (mirageMode != sD.last_mirage_mode) ||
                    (std::fabs(hScale - sD.last_height_scale) > 0.005f) ||
                    (std::fabs(zScale - sD.last_z_scale) > 0.002f) ||
                    (std::fabs(pitchRad - sD.last_pitch_rad) > 0.002f);
    if (key != sD.map_key) {
        sD.settle_frames = 18;
    } else if (sD.settle_frames > 0 && --sD.settle_frames == 0) {
        mapDirty = true;
    }
    if (mapDirty) {
        BuildDioramaMap(hScale, zScale, pitchRad, mirageMode);
        sD.map_key = key;
        sD.last_mirage_mode = mirageMode;
        sD.last_height_scale = hScale;
        sD.last_z_scale = zScale;
        sD.last_pitch_rad = pitchRad;
    }

    /* 2. Build dynamic OBJ billboards (sun-facing full-width shadow proxies in Mirage
     * mode; erect 1:1 height Pop-Up cards in Extruded mode). */
    const float camUpY = std::cos(pitchRad);
    const float camUpZ = -std::sin(pitchRad);
    const float cardTilt = std::clamp(pitchRad * 0.86f, 44.0f * kPi / 180.0f, 64.0f * kPi / 180.0f);
    const float popDirY = std::sin(cardTilt);
    const float popDirZ = -std::cos(cardTilt);
    const float popStep = 1.0f / std::max(0.45f, popDirY * camUpY + popDirZ * camUpZ);
    const float popDy = popDirY * popStep;
    const float popDz = popDirZ * popStep;
    const float entNorm[3] = { 0.22f, 0.89f, 0.40f };
    const float flatNorm[3] = { 0.0f, 1.0f, 0.0f };

    const bool isOutdoorScene = (world->biome == HD2D_BIOME_OVERWORLD || world->biome == HD2D_BIOME_FOREST);
    const bool isInteriorScene = (world->biome == HD2D_BIOME_INTERIOR);
    /* In outdoor & remastered interior Mirage mode, Pass A is skipped (organic raymarch
     * shadows + smooth 8x8 Contact AO run directly in Pass B with zero 16x16 shadow boxes!). */
    const bool mirageOutdoorFastUpload = (mirageMode && (isOutdoorScene || isInteriorScene) && sD.static_tex_cleared);

    int dynN = 0;
    if (!mirageOutdoorFastUpload) {
        for (int i = 127; i >= 0; --i) {
        const PortVoxelOamTag tag = gPortVoxelOamTags[i];
        if (tag.kind == PORT_VOXEL_OAM_HUD) continue;
        if (mirageMode && tag.kind == PORT_VOXEL_OAM_DECAL) continue; /* decals don't cast 3D shadows */
        ObjRect o;
        if (!DecodeObj(i, obj1d, o)) continue;
        if (tag.parked) {
            o.x = tag.trueX;
            o.y = tag.trueY;
        }
        const float x0 = o.x + scrollX, x1 = x0 + o.w;
        const int sy0 = o.y, sy1 = sy0 + o.h;
        const float elev = (tag.layer == 2) ? topLift : 0.0f;
        const bool isEmissive = ((world->emissive_oam_mask[i >> 5] >> (i & 31)) & 1u) != 0u;
        Uint32 mflags = isEmissive ? 16u : 0u;

        float c[4][3];
        const float* norm = entNorm;
        if (tag.kind == PORT_VOXEL_OAM_DECAL) {
            mflags |= 32u;
            const float y = elev + 0.25f, z0 = (sy0 + scrollY) * zScale, z1 = (sy1 + scrollY) * zScale;
            const float d[4][3] = { { x0, y, z0 }, { x1, y, z0 }, { x0, y, z1 }, { x1, y, z1 } };
            std::memcpy(c, d, sizeof(c));
            norm = flatNorm;
        } else if (mirageMode) {
            /* Mirage grounded upright shadow billboard facing the sun horizontally ->
             * anchored tightly at footY=0.0 so Link & NPC shadows touch their boots with zero gap! */
            const int foot = std::max<int>(tag.groundY, sy1);
            const float cx = 0.5f * (x0 + x1);
            const float halfW = 0.38f * (float)o.w;
            const float footZ = (foot + scrollY) * zScale;
            const float footY = elev;
            const float h0 = (float)(foot - sy0) * 0.96f * hScale;
            const float h1 = (float)(foot - sy1) * 0.96f * hScale;
            const float dx = sunRightX * halfW;
            const float dz = sunRightZ * halfW * zScale;
            const float d[4][3] = { { cx - dx, footY + h0, footZ - dz },
                                    { cx + dx, footY + h0, footZ + dz },
                                    { cx - dx, footY + h1, footZ - dz },
                                    { cx + dx, footY + h1, footZ + dz } };
            std::memcpy(c, d, sizeof(c));
        } else {
            const int foot = std::max<int>(tag.groundY, sy1);
            const float footZ = (foot + scrollY) * zScale, footY = elev + 0.45f;
            const float h0 = (float)(foot - sy0), h1 = (float)(foot - sy1);
            const float d[4][3] = { { x0, footY + popDy * h0, footZ + popDz * h0 },
                                    { x1, footY + popDy * h0, footZ + popDz * h0 },
                                    { x0, footY + popDy * h1, footZ + popDz * h1 },
                                    { x1, footY + popDy * h1, footZ + popDz * h1 } };
            std::memcpy(c, d, sizeof(c));
        }
        EmitQuadUv(sD.dyn_verts, kMaxDynVerts, dynN, c, norm, o.uv, 1u | (mflags << 4), o.tile, o.pal, o.rowParam);
        }
    }
    const int spriteVerts = dynN;

    /* Single continuous Mirage quad (2 triangles = 6 vertices, ZERO 16px tile cuts!). */
    const int mirageFirstVert = dynN;
    if (mirageMode) {
        const float mx0 = scrollX, mx1 = scrollX + (float)log_w;
        const float mz0 = viewScrollY * zScale, mz1 = (viewScrollY + (float)log_h) * zScale;
        const float mc[4][3] = { { mx0, 0.0f, mz0 }, { mx1, 0.0f, mz0 }, { mx0, 0.0f, mz1 }, { mx1, 0.0f, mz1 } };
        EmitQuad(sD.dyn_verts, kMaxDynVerts, dynN, mc, flatNorm, 0.0f, 0.0f, 1.0f, 1.0f, 3u, 0u, 0u, 0u);
    }
    const int mirageVertCount = dynN - mirageFirstVert;

    /* Backdrop BG3 (skies / clouds / far mountains behind outdoor horizon — Extruded mode). */
    bool hasBack = false;
    const int backFirstVert = dynN;
    if (!mirageMode) {
        const void* bgs[4] = { nullptr, &gScreen.bg1, &gScreen.bg2, nullptr };
        auto pkey = [](int i) { return (gIoMem[8 + i * 2] & 3) * 4 + i; };
        const int bottomBg = LayerBg(gMapBottom.bgSettings);
        const int kb = bottomBg < 0 ? 0 : pkey(bottomBg);
        const int bld = gIoMem[0x50], eva = gIoMem[0x52] & 31;
        static uint32_t lineBuf[MODE1_GBA_WIDTH];
        for (int i = 1; i <= 3; ++i) {
            const bool on = (gIoMem[1] & (1 << i)) != 0 && ((gIoMem[0] & 7) == 0 || i == 1);
            const bool veil = ((bld >> 6) & 3) == 1 && (bld & (1 << i)) && eva < 16 && pkey(i) < kb;
            const bool bound = gMapBottom.bgSettings == bgs[i] || (gMapTop.bgSettings == bgs[i] && TopMapShown());
            if (on && !veil && (i == 3 || !bound) && pkey(i) >= kb) {
                if (!hasBack) {
                    std::memset(&sD.bgaux_pixels[160 * MODE1_GBA_WIDTH], 0, sizeof(uint32_t) * MODE1_GBA_WIDTH * 160);
                    hasBack = true;
                }
                for (int y = 0; y < 160; ++y) {
                    std::memset(lineBuf, 0, sizeof(lineBuf));
                    virtuappu_mode1_render_text_bg_line(i, y, lineBuf, nullptr);
                    uint32_t* dstRow = &sD.bgaux_pixels[(160 + y) * MODE1_GBA_WIDTH];
                    for (int x = 0; x < MODE1_GBA_WIDTH; ++x)
                        if (!(dstRow[x] >> 24) && (lineBuf[x] >> 24)) dstRow[x] = lineBuf[x];
                }
            }
        }
    }
    if (hasBack) {
        const float w = (float)viewW;
        const float c[4][3] = { { 0, 0, 0 }, { w, 0, 0 }, { 0, 160, 0 }, { w, 160, 0 } };
        EmitQuad(sD.dyn_verts, kMaxDynVerts, dynN, c, flatNorm, 0, 0, w, 160, 2u, 160u, 0u, 0u);
    }

    /* 3. Coalesced GPU Upload (skip 162KB VRAM/Map/Pal copies in outdoor Mirage fast path!). */
    const Uint32 bgOff = kVramBytes + 2 * kMapBytes + kPalBytes;
    const Uint32 vertOff = bgOff + kBgAuxBytes;
    const bool uploadBgAux = !mirageOutdoorFastUpload && (hasBack || !sD.static_tex_cleared);
    auto* dst = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(sh.dev, sD.xfer_dyn, true));
    if (!dst) return false;

    if (!mirageOutdoorFastUpload) {
        std::memcpy(dst, gVram, kVramBytes);
        std::memcpy(dst + kVramBytes, gMapDataBottomSpecial, kMapBytes);
        std::memcpy(dst + kVramBytes + kMapBytes, gMapDataTopSpecial, kMapBytes);

        static Uint32 pal[512];
#if defined(__ARM_NEON) || defined(__aarch64__)
        /* ARM NEON vectorized RGB555 -> RGBA8888 palette unpacking (8 entries/iter). */
        const uint16x8_t vMask5 = vdupq_n_u16(31u);
        const uint8x8_t vAlpha = vdup_n_u8(0xFFu);
        for (int bank = 0; bank < 2; ++bank) {
            const u16* srcPal = (bank == 0) ? gBgPltt : gObjPltt;
            Uint8* dstBytes = reinterpret_cast<Uint8*>(&pal[bank * 256]);
            for (int i = 0; i < 256; i += 8) {
                const uint16x8_t c = vld1q_u16(&srcPal[i]);
                uint8x8x4_t rgba;
                rgba.val[0] = vmovn_u16(vshlq_n_u16(vandq_u16(c, vMask5), 3));
                rgba.val[1] = vmovn_u16(vshlq_n_u16(vandq_u16(vshrq_n_u16(c, 5), vMask5), 3));
                rgba.val[2] = vmovn_u16(vshlq_n_u16(vandq_u16(vshrq_n_u16(c, 10), vMask5), 3));
                rgba.val[3] = vAlpha;
                vst4_u8(dstBytes + i * 4, rgba);
            }
        }
#else
        for (int i = 0; i < 512; ++i) {
            const u16 c = (i < 256) ? gBgPltt[i] : gObjPltt[i - 256];
            const Uint32 r = (c & 31u) << 3, g = ((c >> 5) & 31u) << 3, b = ((c >> 10) & 31u) << 3;
            pal[i] = r | (g << 8) | (b << 16) | 0xFF000000u;
        }
#endif
        Port_PPU_ColorCorrectBuffer(pal, 512);
        std::memcpy(dst + kVramBytes + 2 * kMapBytes, pal, sizeof(pal));

        if (hasBack) {
            Port_PPU_ColorCorrectBuffer(&sD.bgaux_pixels[160 * MODE1_GBA_WIDTH], MODE1_GBA_WIDTH * 160);
        } else if (!sD.static_tex_cleared) {
            std::memset(sD.bgaux_pixels, 0, sizeof(sD.bgaux_pixels));
        }
        if (uploadBgAux) {
            std::memcpy(dst + bgOff, sD.bgaux_pixels, sizeof(sD.bgaux_pixels));
        }
    }
    if (dynN > 0) std::memcpy(dst + vertOff, sD.dyn_verts, (size_t)dynN * sizeof(DioramaVert));
    SDL_UnmapGPUTransferBuffer(sh.dev, sD.xfer_dyn);

    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    auto upTex = [&](SDL_GPUTexture* t, Uint32 off, Uint32 w, Uint32 h) {
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = sD.xfer_dyn;
        src.offset = off;
        src.pixels_per_row = w;
        src.rows_per_layer = h;
        SDL_GPUTextureRegion r{};
        r.texture = t; r.w = w; r.h = h; r.d = 1;
        SDL_UploadToGPUTexture(cp, &src, &r, false);
    };
    if (!mirageOutdoorFastUpload) {
        upTex(sD.vram_tex, 0, 256, 384);
        upTex(sD.map_tex, kVramBytes, 128, 256);
        upTex(sD.pal_tex, kVramBytes + 2 * kMapBytes, 512, 1);
        if (uploadBgAux) upTex(sD.bgaux_tex, bgOff, MODE1_GBA_WIDTH, 480);
    }

    const Uint32 dynFirst = (Uint32)kMaxMapVerts;
    if (dynN > 0) {
        SDL_GPUTransferBufferLocation vsrc{ sD.xfer_dyn, vertOff };
        SDL_GPUBufferRegion vdst{ sD.vert_buf, dynFirst * (Uint32)sizeof(DioramaVert),
                                  (Uint32)(dynN * sizeof(DioramaVert)) };
        SDL_UploadToGPUBuffer(cp, &vsrc, &vdst, false);
    }
    if (mapDirty || !sD.static_tex_cleared) {
        auto* m = static_cast<Uint8*>(SDL_MapGPUTransferBuffer(sh.dev, sD.xfer_map, true));
        if (m) {
            if (sD.map_vert_count > 0) {
                std::memcpy(m, sD.map_verts, (size_t)sD.map_vert_count * sizeof(DioramaVert));
            }
            std::memcpy(m + sizeof(sD.map_verts), sD.mask_pixels, sizeof(sD.mask_pixels));
            std::memcpy(m + sizeof(sD.map_verts) + sizeof(sD.mask_pixels), sD.height_pixels, sizeof(sD.height_pixels));
            SDL_UnmapGPUTransferBuffer(sh.dev, sD.xfer_map);
            if (sD.map_vert_count > 0) {
                SDL_GPUTransferBufferLocation msrc{ sD.xfer_map, 0 };
                SDL_GPUBufferRegion mdst{ sD.vert_buf, 0, (Uint32)(sD.map_vert_count * sizeof(DioramaVert)) };
                SDL_UploadToGPUBuffer(cp, &msrc, &mdst, false);
            }
            SDL_GPUTextureTransferInfo ksrc{};
            ksrc.transfer_buffer = sD.xfer_map;
            ksrc.offset = (Uint32)sizeof(sD.map_verts);
            ksrc.pixels_per_row = 256; ksrc.rows_per_layer = 256;
            SDL_GPUTextureRegion kdst{};
            kdst.texture = sD.mask_tex; kdst.w = 256; kdst.h = 256; kdst.d = 1;
            SDL_UploadToGPUTexture(cp, &ksrc, &kdst, false);

            SDL_GPUTextureTransferInfo hsrc{};
            hsrc.transfer_buffer = sD.xfer_map;
            hsrc.offset = (Uint32)(sizeof(sD.map_verts) + sizeof(sD.mask_pixels));
            hsrc.pixels_per_row = 256; hsrc.rows_per_layer = 256;
            SDL_GPUTextureRegion hdst{};
            hdst.texture = sD.height_tex; hdst.w = 256; hdst.h = 256; hdst.d = 1;
            SDL_UploadToGPUTexture(cp, &hsrc, &hdst, false);
        }
    }
    SDL_EndGPUCopyPass(cp);
    sD.static_tex_cleared = true;

    /* One-time clean initialization of newly created render/depth targets so Arm Mali
     * Valhall NEVER samples VK_IMAGE_LAYOUT_UNDEFINED / uninitialized FP16 NaN VRAM
     * when Pass A (outdoor Mirage), Pass B/C (clean interior), or Pass D (DoF off) is skipped! */
    if (!sD.targets_cleared) {
        auto clearColorTex = [&](SDL_GPUTexture* tex) {
            if (!tex) return;
            SDL_GPUColorTargetInfo ct{};
            ct.texture = tex;
            ct.clear_color = { 0.0f, 0.0f, 0.0f, 0.0f };
            ct.load_op = SDL_GPU_LOADOP_CLEAR;
            ct.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            if (rp) SDL_EndGPURenderPass(rp);
        };
        if (sD.shadow_tex) {
            SDL_GPUDepthStencilTargetInfo dep{};
            dep.texture = sD.shadow_tex;
            dep.clear_depth = 1.0f;
            dep.load_op = SDL_GPU_LOADOP_CLEAR;
            dep.store_op = SDL_GPU_STOREOP_STORE;
            dep.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
            dep.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, nullptr, 0, &dep);
            if (rp) SDL_EndGPURenderPass(rp);
        }
        clearColorTex(sD.scene_tex);
        clearColorTex(sD.dof_tmp);
        clearColorTex(sD.dof_out);
        clearColorTex(sD.bloom_down[0]);
        clearColorTex(sD.bloom_up[0]);
        sD.targets_cleared = true;
    }

    /* 4. Telephoto Camera & Texel-Snapped Orthographic Sun Shadow Matrix. */
    const float fovRad = cfg->diorama_fov_deg * kPi / 180.0f;
    const float effHalfH = (mirageMode ? (float)log_h : 160.0f) * 0.5f;
    const float target3[3] = { scrollX + (mirageMode ? (float)log_w : (float)viewW) * 0.5f, 0.0f,
                               (viewScrollY + effHalfH) * zScale };
    /* Exact zero-black-corners telephoto guard in Mirage mode:
     * Top ray hits ground at distance H_cam / sin(pitch - fov/2), so top half-width
     * expands by sin(pitch) / sin(pitch - fov/2). Combined with aspectGuard and 2%
     * overscan, all 4 corners stay 100% inside WorldColor at ANY pitch/FOV/aspect! */
    const float topRayPitch = std::max(0.25f, pitchRad - fovRad * 0.5f);
    const float topWidthRatio = sinPitch / std::sin(topRayPitch);
    /* Match camera projection aspect to the stretch-free logical frame aspect so pixels
     * stay 1:1 square across 3:2, 16:9, 20:9/21:9 Ultrawide, Portrait Expanded, and small rooms! */
    const float quadAspect = (float)std::max(1, log_w) / (float)std::max(1, log_h);
    const float rawSceneAspect = (float)sD.scene_w / (float)std::max(1, sD.scene_h);
#ifdef __ANDROID__
    const bool explicitStretch = (swap_w >= swap_h) && (Port_Config_AspectMode() == PORT_ASPECT_SUPER_ULTRAWIDE_32_9);
    const float sceneAspect = explicitStretch ? rawSceneAspect : quadAspect;
#else
    const float sceneAspect = rawSceneAspect;
#endif
    const float aspectGuard = std::max(1.0f, sceneAspect / std::max(0.1f, quadAspect));
    /* Camera Zoom / Height (diorama_zoom: 0.75..1.45):
     * - 2.5D Classic (!mirageMode): full 3D room mesh exists, so 0.75..1.45 freely raises/lowers camera!
     * - Diorama Mirage (mirageMode): default 1.0 fits WorldColor with 0 black corners; >1.0 zooms in
     *   closely; <1.0 relaxes tilted overscan guard cleanly without revealing black borders! */
    const float rawZoom = std::clamp(cfg->diorama_zoom, 0.70f, 1.55f);
    const float mirageGuard = mirageMode
                                  ? std::max(1.0f, topWidthRatio * aspectGuard *
                                                       (rawZoom < 1.0f ? (0.88f + 0.125f * rawZoom) : 1.005f))
                                  : 1.0f;
    const float effZoom = mirageMode ? std::max(1.0f, rawZoom) : rawZoom;
    const float camDist = (effHalfH / (effZoom * mirageGuard)) / std::tan(fovRad * 0.5f);
    const float eye[3] = { target3[0], camDist * std::sin(pitchRad), target3[2] + camDist * std::cos(pitchRad) };
    const float upYAxis[3] = { 0.0f, 1.0f, 0.0f };

    const Mat4 camMvp = Mul(Perspective(fovRad, sceneAspect, 40.0f, 4000.0f),
                            LookAt(eye, target3, upYAxis));

    /* Dynamic full-widescreen shadow frustum + true world-origin texel snapping:
     * Always covers 100% of visible 384x160 tilted viewport + 84px caster overhang
     * at ANY sun azimuth so shadows NEVER cut off at screen/map edges or shimmer! */
    const float visHalfX = (mirageMode ? (float)log_w : (float)viewW) * 0.5f * topWidthRatio + 84.0f;
    const float visHalfZ = 80.0f * zScale * topWidthRatio + 84.0f;
    const float shadowHalfExtent = std::max(320.0f, std::sqrt(visHalfX * visHalfX + visHalfZ * visHalfZ) * 0.96f);
    const float lightEyeRaw[3] = {
        target3[0] + sunDir[0] * 560.0f,
        target3[1] + sunDir[1] * 560.0f,
        target3[2] + sunDir[2] * 560.0f,
    };
    const Mat4 lightViewRaw = LookAt(lightEyeRaw, target3, upYAxis);
    const float texelWorld = (2.0f * shadowHalfExtent) / (float)sD.shadow_size;
    /* Snap world origin (0,0,0) in light view space (m[12], m[13]) to texel grid. */
    const float snapDx = std::floor(lightViewRaw.m[12] / texelWorld) * texelWorld - lightViewRaw.m[12];
    const float snapDy = std::floor(lightViewRaw.m[13] / texelWorld) * texelWorld - lightViewRaw.m[13];
    Mat4 lightView = lightViewRaw;
    lightView.m[12] += snapDx;
    lightView.m[13] += snapDy;

    const Mat4 lightMvp = Mul(OrthoLight(-shadowHalfExtent, shadowHalfExtent, -shadowHalfExtent, shadowHalfExtent,
                                         20.0f, 1300.0f),
                              lightView);

    /* =========================================================================
     * PASS A: 3D Directional Shadow Map (Depth-Only with Alpha Cutout)
     * Skipped in clean house interiors AND in outdoor Mirage mode (where organic
     * pixel-silhouette raymarch shadows run directly in Pass B with zero 16x16 boxes!).
     * ========================================================================= */
    if (!(mirageMode && (isOutdoorScene || isInteriorScene))) {
        SDL_GPUDepthStencilTargetInfo dep{};
        dep.texture = sD.shadow_tex;
        dep.clear_depth = 1.0f;
        dep.load_op = SDL_GPU_LOADOP_CLEAR;
        dep.store_op = SDL_GPU_STOREOP_STORE;
        dep.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        dep.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, nullptr, 0, &dep);
        SDL_GPUViewport svp{ 0, 0, (float)sD.shadow_size, (float)sD.shadow_size, 0, 1 };
        SDL_SetGPUViewport(rp, &svp);
        SDL_BindGPUGraphicsPipeline(rp, sD.pipe_shadow);

        SDL_GPUTextureSamplerBinding sbinds[3] = {
            { sD.vram_tex, sh.sampler_nearest },
            { sD.map_tex, sh.sampler_nearest },
            { sD.mask_tex, sh.sampler_nearest },
        };
        SDL_BindGPUFragmentSamplers(rp, 0, sbinds, 3);
        SDL_GPUBufferBinding vb{ sD.vert_buf, 0 };
        SDL_BindGPUVertexBuffers(rp, 0, &vb, 1);

        ShadowCamUbo scu;
        std::memcpy(scu.lightMvp, lightMvp.m, sizeof(scu.lightMvp));
        SDL_PushGPUVertexUniformData(cmd, 0, &scu, sizeof(scu));

        if (sD.map_vert_count > 0) {
            SDL_DrawGPUPrimitives(rp, (Uint32)sD.map_vert_count, 1, 0, 0);
        }
        if (spriteVerts > 0) {
            SDL_DrawGPUPrimitives(rp, (Uint32)spriteVerts, 1, dynFirst, 0);
        }
        SDL_EndGPURenderPass(rp);
    }

    /* =========================================================================
     * PASS B: Diorama Mirage (Single Continuous Quad) OR Extruded 3D Scene
     * Skipped completely in clean house/shop interiors (renders 100% clean original
     * sharp-bilinear widescreen + pure 2D isolated HUD in Pass E!).
     * ========================================================================= */
    if (mirageMode && mirageVertCount > 0) {
        SDL_GPUColorTargetInfo ct{};
        ct.texture = sD.scene_tex;
        ct.clear_color = { 0.0f, 0.0f, 0.0f, 0.0f };
        ct.load_op = sh.low_end_mobile ? SDL_GPU_LOADOP_DONT_CARE : SDL_GPU_LOADOP_CLEAR;
        ct.store_op = SDL_GPU_STOREOP_STORE;

        const bool isOutdoor = (world->biome == HD2D_BIOME_OVERWORLD || world->biome == HD2D_BIOME_FOREST);
        const float biomeShadowMul = isOutdoor ? 1.0f : (world->biome == HD2D_BIOME_INTERIOR ? 0.72f : 0.45f);
        const float ambMul = cfg->ambient_intensity;

        MirageSceneUbo mu{};
        std::memcpy(mu.lightMvp, lightMvp.m, sizeof(mu.lightMvp));
        mu.sunDirAndShadow[0] = sunDir[0];
        mu.sunDirAndShadow[1] = sunDir[1];
        mu.sunDirAndShadow[2] = sunDir[2];
        mu.sunDirAndShadow[3] = cfg->diorama_shadow_strength * biomeShadowMul;

        if (!cfg->lighting_enabled) {
            /* Dynamic Lighting explicitly disabled: clean flat neutral ambient (respects ambientIntensity). */
            mu.sunColorAndSoft[0] = 0.0f;
            mu.sunColorAndSoft[1] = 0.0f;
            mu.sunColorAndSoft[2] = 0.0f;
            mu.ambientAndBiome[0] = 0.92f * ambMul;
            mu.ambientAndBiome[1] = 0.92f * ambMul;
            mu.ambientAndBiome[2] = 0.92f * ambMul;
            mu.shadowTintAndAO[0] = 0.55f;
            mu.shadowTintAndAO[1] = 0.58f;
            mu.shadowTintAndAO[2] = 0.66f;
        } else if (isOutdoor && !world->is_twilight_area) {
            if (world->day_night_active) {
                /* Continuous 6-phase Day/Night Cycle (Dawn -> Morning -> Noon -> Golden Hour -> Dusk -> Moonlight) */
                const float forestTint = (world->biome == HD2D_BIOME_FOREST) ? 0.94f : 1.0f;
                mu.sunColorAndSoft[0] = world->day_sun_rgb[0] * ambMul * forestTint;
                mu.sunColorAndSoft[1] = world->day_sun_rgb[1] * ambMul;
                mu.sunColorAndSoft[2] = world->day_sun_rgb[2] * ambMul;
                mu.ambientAndBiome[0] = world->day_ambient_rgb[0] * ambMul * forestTint;
                mu.ambientAndBiome[1] = world->day_ambient_rgb[1] * ambMul;
                mu.ambientAndBiome[2] = world->day_ambient_rgb[2] * ambMul;
                mu.shadowTintAndAO[0] = world->day_shadow_tint[0];
                mu.shadowTintAndAO[1] = world->day_shadow_tint[1];
                mu.shadowTintAndAO[2] = world->day_shadow_tint[2];
            } else if (world->biome == HD2D_BIOME_FOREST) {
                mu.sunColorAndSoft[0] = 0.48f * ambMul;
                mu.sunColorAndSoft[1] = 0.46f * ambMul;
                mu.sunColorAndSoft[2] = 0.38f * ambMul;
                mu.ambientAndBiome[0] = 0.52f * ambMul;
                mu.ambientAndBiome[1] = 0.55f * ambMul;
                mu.ambientAndBiome[2] = 0.62f * ambMul;
                mu.shadowTintAndAO[0] = 0.38f;
                mu.shadowTintAndAO[1] = 0.56f;
                mu.shadowTintAndAO[2] = 0.72f;
            } else {
                mu.sunColorAndSoft[0] = 0.46f * ambMul;
                mu.sunColorAndSoft[1] = 0.45f * ambMul;
                mu.sunColorAndSoft[2] = 0.40f * ambMul;
                mu.ambientAndBiome[0] = 0.55f * ambMul;
                mu.ambientAndBiome[1] = 0.57f * ambMul;
                mu.ambientAndBiome[2] = 0.63f * ambMul;
                mu.shadowTintAndAO[0] = 0.44f;
                mu.shadowTintAndAO[1] = 0.58f;
                mu.shadowTintAndAO[2] = 0.78f;
            }
        } else if (world->biome == HD2D_BIOME_INTERIOR) {
            /* Bloco 5/7 Physical Interior Remaster + Full 6-Phase Day/Night Cycle:
             * Configurable interior darkness (0=bright classic .. 1=dramatic dim) so real physical
             * lights (forge, hearths, ovens, lamps, sunlit/moonlit windows) genuinely shine! */
            const float nf = world->night_factor;
            if (!cfg->interior_remaster_enabled) {
                mu.sunColorAndSoft[0] = 0.22f * ambMul;
                mu.sunColorAndSoft[1] = 0.22f * ambMul;
                mu.sunColorAndSoft[2] = 0.22f * ambMul;
                mu.ambientAndBiome[0] = 0.72f * ambMul;
                mu.ambientAndBiome[1] = 0.72f * ambMul;
                mu.ambientAndBiome[2] = 0.72f * ambMul;
                mu.shadowTintAndAO[0] = 0.50f;
                mu.shadowTintAndAO[1] = 0.50f;
                mu.shadowTintAndAO[2] = 0.56f;
            } else {
                /* darkness 0.62 -> scale ~1.0 (calibrated dim); 0.0 -> 1.55x brighter; 1.0 -> 0.65x darker */
                const float darkScale = 1.55f - std::clamp(cfg->interior_darkness, 0.0f, 1.0f) * 0.90f;
                if (world->day_night_active) {
                    mu.sunColorAndSoft[0] = (0.03f + world->day_sun_rgb[0] * 0.11f) * ambMul * darkScale;
                    mu.sunColorAndSoft[1] = (0.03f + world->day_sun_rgb[1] * 0.10f) * ambMul * darkScale;
                    mu.sunColorAndSoft[2] = (0.03f + world->day_sun_rgb[2] * 0.10f) * ambMul * darkScale;
                    mu.ambientAndBiome[0] = (0.07f + world->day_ambient_rgb[0] * 0.37f - 0.04f * nf) * ambMul * darkScale;
                    mu.ambientAndBiome[1] = (0.07f + world->day_ambient_rgb[1] * 0.36f - 0.03f * nf) * ambMul * darkScale;
                    mu.ambientAndBiome[2] = (0.08f + world->day_ambient_rgb[2] * 0.38f + 0.03f * nf) * ambMul * darkScale;
                    mu.shadowTintAndAO[0] = world->day_shadow_tint[0] * 0.90f;
                    mu.shadowTintAndAO[1] = world->day_shadow_tint[1] * 0.88f;
                    mu.shadowTintAndAO[2] = world->day_shadow_tint[2] * 0.95f;
                } else {
                    mu.sunColorAndSoft[0] = 0.09f * ambMul * darkScale;
                    mu.sunColorAndSoft[1] = 0.08f * ambMul * darkScale;
                    mu.sunColorAndSoft[2] = 0.07f * ambMul * darkScale;
                    mu.ambientAndBiome[0] = 0.31f * ambMul * darkScale;
                    mu.ambientAndBiome[1] = 0.29f * ambMul * darkScale;
                    mu.ambientAndBiome[2] = 0.28f * ambMul * darkScale;
                    mu.shadowTintAndAO[0] = 0.38f;
                    mu.shadowTintAndAO[1] = 0.40f;
                    mu.shadowTintAndAO[2] = 0.54f;
                }
            }
        } else {
            /* Deepwood Shrine / Cave of Flames / Twilight: deep indigo/wine shadows + vivid HDR lights. */
            const bool isLavaBiome = (world->biome == HD2D_BIOME_LAVA);
            mu.sunColorAndSoft[0] = std::max(0.20f, world->sun_rgb[0] * 1.12f) * ambMul;
            mu.sunColorAndSoft[1] = std::max(0.20f, world->sun_rgb[1] * 1.10f) * ambMul;
            mu.sunColorAndSoft[2] = std::max(0.22f, world->sun_rgb[2] * 1.10f) * ambMul;
            mu.ambientAndBiome[0] = std::max(0.40f, world->ambient_rgb[0] * 1.08f) * ambMul;
            mu.ambientAndBiome[1] = std::max(0.42f, world->ambient_rgb[1] * 1.08f) * ambMul;
            mu.ambientAndBiome[2] = std::max(0.46f, world->ambient_rgb[2] * 1.12f) * ambMul;
            mu.shadowTintAndAO[0] = isLavaBiome ? 0.50f : 0.38f;
            mu.shadowTintAndAO[1] = isLavaBiome ? 0.36f : 0.46f;
            mu.shadowTintAndAO[2] = isLavaBiome ? 0.44f : 0.68f;
        }
        mu.sunColorAndSoft[3] = cfg->diorama_shadow_softness;
        mu.ambientAndBiome[3] = (float)world->biome;
        mu.shadowTintAndAO[3] = cfg->surface_renewal_enabled ? cfg->contact_ao_strength : 0.0f;

        /* Project Link's world position into screen Y [0..1] for Tilt-Shift focal center. */
        float focusScreenY = 0.52f;
        if (world->player_valid) {
            const float px = (float)(gPlayerEntity.base.x.HALF.HI - gRoomControls.origin_x);
            const float pz = (float)(gPlayerEntity.base.y.HALF.HI - gRoomControls.origin_y) * zScale;
            const float cy = camMvp.m[1] * px + camMvp.m[9] * pz + camMvp.m[13];
            const float cw = std::max(1e-4f, camMvp.m[3] * px + camMvp.m[11] * pz + camMvp.m[15]);
            const float sy = 0.5f - 0.5f * (cy / cw);
            focusScreenY = std::clamp(sy, 0.46f, 0.56f);
        }
        mu.focusAndDof[0] = focusScreenY;
        mu.focusAndDof[1] = cfg->diorama_focus_band;
        mu.focusAndDof[2] = sinPitch;
        mu.focusAndDof[3] = (float)cfg->preset;

        mu.scrollAndTime[0] = scrollX;
        mu.scrollAndTime[1] = viewScrollY;
        mu.scrollAndTime[2] = world->time_sec;
        mu.scrollAndTime[3] = (float)world->light_count;

        mu.roomAndMaxH[0] = (float)std::max(16, (int)gRoomControls.width);
        mu.roomAndMaxH[1] = (float)std::max(16, (int)gRoomControls.height);
        mu.roomAndMaxH[2] = sD.max_virtual_height;
        mu.roomAndMaxH[3] = 1.0f / (float)sD.shadow_size;

        mu.occInfoAndWater[0] = world->occ_offset_x;
        mu.occInfoAndWater[1] = world->occ_offset_y - (scrollY - viewScrollY);
        mu.occInfoAndWater[2] = (float)HD2D_OCC_W;
        mu.occInfoAndWater[3] = (float)HD2D_OCC_H;

        mu.screenAndScene[0] = (float)log_w;
        mu.screenAndScene[1] = (float)log_h;
        mu.screenAndScene[2] = 1.0f / (float)sD.scene_w;
        mu.screenAndScene[3] = 1.0f / (float)sD.scene_h;

        const float nightLightBoost = 1.0f + world->night_factor * 0.65f;
        mu.extraFlags[0] = cfg->water_shader_enabled ? cfg->water_intensity : 0.0f;
        mu.extraFlags[1] = cfg->lighting_enabled ? (cfg->dynamic_light_intensity * nightLightBoost) : 0.0f;
        mu.extraFlags[2] = cfg->color_grading;
        mu.extraFlags[3] = cfg->diorama_height_scale;

        /* Continuous open-sky clouds across ALL open-air outdoor areas (including Castle
         * Garden, Minish Village & Shrine exterior so clouds never cut off on outdoor borders!).
         * Indoors, Caves, Dungeons & Twilight stay strictly 0.0. */
        const bool isOpenSkyArea =
            ((gArea.areaMetadata & AR_IS_OVERWORLD) != 0) ||
            (world->area_id == AREA_MINISH_VILLAGE) ||
            (world->area_id == AREA_CASTLE_GARDEN) ||
            (world->area_id == AREA_DEEPWOOD_SHRINE_ENTRY);
        const bool isOpenSky = isOpenSkyArea && isOutdoor && !world->is_twilight_area;
        const float presetAtmMul = (cfg->preset == HD2D_PRESET_LOW) ? 0.90f : 1.0f;
        const bool atmOn = cfg->atmosphere_enabled && isOpenSky;
        const float dayRayFactor = world->day_night_active ? (1.0f - world->night_factor * 0.78f) : 1.0f;
        mu.cloudAndRays[0] = atmOn ? (cfg->cloud_shadow_strength * presetAtmMul * (1.0f - world->night_factor * 0.45f)) : 0.0f;
        mu.cloudAndRays[1] = cfg->cloud_scale;
        mu.cloudAndRays[2] = world->time_sec * cfg->cloud_drift_speed;
        /* Organic dappled sunlight: strictly open-sky outdoors only (0.0 when lighting disabled or indoors). */
        mu.cloudAndRays[3] = (atmOn && cfg->lighting_enabled) ? (cfg->sun_rays_overworld * presetAtmMul * dayRayFactor) : 0.0f;
        mu.worldOrigin[0] = (float)gRoomControls.origin_x;
        mu.worldOrigin[1] = (float)gRoomControls.origin_y;
        mu.worldOrigin[2] = world->player_valid ? (float)(gPlayerEntity.base.x.HALF.HI - gRoomControls.origin_x)
                                                : (scrollX + (float)log_w * 0.5f);
        mu.worldOrigin[3] = world->player_valid ? (float)(gPlayerEntity.base.y.HALF.HI - gRoomControls.origin_y)
                                                : (scrollY + (float)log_h * 0.5f);

        /* Pillar 3: Height-separated low volumetric mist (ALTTP t02/t08 look).
         * Minish Woods / Deepwood / Swamp / Royal Valley get soft ground mist (#4A7B91 etc.)
         * that thins over BG1 canopies; sunny Hyrule Town/Field/Lake Hylia stays crystal clear! */
        const float fogScale = cfg->atmosphere_enabled ? (cfg->fog_intensity * presetAtmMul) : 0.0f;
        if (world->is_swamp_area) {
            mu.fogColorAndDensity[0] = 0.28f;
            mu.fogColorAndDensity[1] = 0.46f;
            mu.fogColorAndDensity[2] = 0.34f;
            mu.fogColorAndDensity[3] = 0.34f * fogScale;
        } else if (world->is_twilight_area) {
            mu.fogColorAndDensity[0] = 0.24f;
            mu.fogColorAndDensity[1] = 0.33f;
            mu.fogColorAndDensity[2] = 0.48f;
            mu.fogColorAndDensity[3] = 0.36f * fogScale;
        } else if (world->biome == HD2D_BIOME_FOREST) {
            /* #4A7B91 cool cyan-blue forest floor mist matching ALTTP t02/t08! */
            mu.fogColorAndDensity[0] = 0.29f;
            mu.fogColorAndDensity[1] = 0.48f;
            mu.fogColorAndDensity[2] = 0.57f;
            mu.fogColorAndDensity[3] = 0.36f * fogScale;
        } else if (world->biome == HD2D_BIOME_DUNGEON) {
            mu.fogColorAndDensity[0] = 0.24f;
            mu.fogColorAndDensity[1] = 0.41f;
            mu.fogColorAndDensity[2] = 0.51f;
            mu.fogColorAndDensity[3] = 0.34f * fogScale;
        } else if (world->biome == HD2D_BIOME_LAVA) {
            mu.fogColorAndDensity[0] = 0.43f;
            mu.fogColorAndDensity[1] = 0.24f;
            mu.fogColorAndDensity[2] = 0.15f;
            mu.fogColorAndDensity[3] = 0.13f * fogScale;
        } else if (world->biome == HD2D_BIOME_INTERIOR) {
            mu.fogColorAndDensity[0] = 0.62f;
            mu.fogColorAndDensity[1] = 0.56f;
            mu.fogColorAndDensity[2] = 0.46f;
            mu.fogColorAndDensity[3] = 0.04f * fogScale;
        } else {
            /* Sunny Hyrule Town / Field / Lake Hylia: crystal-clear air by day, soft moonlight mist at night */
            if (world->day_night_active) {
                mu.fogColorAndDensity[0] = world->day_fog_rgb[0];
                mu.fogColorAndDensity[1] = world->day_fog_rgb[1];
                mu.fogColorAndDensity[2] = world->day_fog_rgb[2];
                mu.fogColorAndDensity[3] = (0.03f + world->night_factor * 0.14f) * fogScale;
            } else {
                mu.fogColorAndDensity[0] = 0.56f;
                mu.fogColorAndDensity[1] = 0.72f;
                mu.fogColorAndDensity[2] = 0.84f;
                mu.fogColorAndDensity[3] = 0.03f * fogScale;
            }
        }
        mu.reliefAndWind[0] = (cfg->surface_renewal_enabled && cfg->lighting_enabled) ? cfg->normal_strength_bg : 0.0f;
        mu.reliefAndWind[1] = cfg->surface_renewal_enabled ? cfg->micro_texture_strength : 0.0f;
        mu.reliefAndWind[2] = world->wind_phase;
        mu.reliefAndWind[3] = world->wind_strength;

        LightArrayUbo la{};
        for (int i = 0; i < world->light_count && i < HD2D_MAX_LIGHTS; ++i) {
            la.lights[i] = world->lights[i];
            la.lights[i].pos_x += scrollX;
            la.lights[i].pos_y = (la.lights[i].pos_y + scrollY) * zScale;
        }

        MirageCamUbo mcu{};
        std::memcpy(mcu.camMvp, camMvp.m, sizeof(mcu.camMvp));

        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        SDL_GPUViewport vp{ 0, 0, (float)sD.scene_w, (float)sD.scene_h, 0, 1 };
        SDL_SetGPUViewport(rp, &vp);

        SDL_GPUTextureSamplerBinding binds[5] = {
            { world_color, sh.sampler_linear },
            { world_meta, sh.sampler_nearest },
            { mat_tex, sh.sampler_nearest },
            { sD.height_tex, sh.sampler_linear },
            { sD.shadow_tex, sD.sampler_shadow },
        };
        SDL_GPUBufferBinding vb{ sD.vert_buf, 0 };

        /* Always use zero-spill mobile Mirage shader on entry-level Adreno 600-619 GPUs
         * (Xiaomi Mi A3 / SD665) across ALL presets — avoids Adreno 610 register-spill
         * corruption (yellow floor bands) & 4 FPS stalls even if user picks Balanced/Max! */
        const bool useMirageMobile = (sh.low_end_mobile && sD.pipe_mirage_mobile != nullptr);
        if (useMirageMobile) {
            SDL_GPUTextureSamplerBinding mbinds[3] = {
                { world_color, sh.sampler_linear },
                { world_meta, sh.sampler_nearest },
                { mat_tex, sh.sampler_nearest },
            };
            SDL_BindGPUGraphicsPipeline(rp, sD.pipe_mirage_mobile);
            SDL_BindGPUFragmentSamplers(rp, 0, mbinds, 3);
        } else {
            SDL_BindGPUGraphicsPipeline(rp, sD.pipe_mirage);
            SDL_BindGPUFragmentSamplers(rp, 0, binds, 5);
        }
        SDL_BindGPUVertexBuffers(rp, 0, &vb, 1);
        SDL_PushGPUVertexUniformData(cmd, 0, &mcu, sizeof(mcu));
        SDL_PushGPUFragmentUniformData(cmd, 0, &mu, sizeof(mu));
        SDL_PushGPUFragmentUniformData(cmd, 1, &la, sizeof(la));
        SDL_DrawGPUPrimitives(rp, (Uint32)mirageVertCount, 1, dynFirst + (Uint32)mirageFirstVert, 0);
        SDL_EndGPURenderPass(rp);
    } else {
        const u16 bd = gBgPltt[0];
        uint32_t bdc = ((bd & 31u) << 3) | (((bd >> 5) & 31u) << 11) | (((bd >> 10) & 31u) << 19);
        Port_PPU_ColorCorrectBuffer(&bdc, 1);

        SDL_GPUColorTargetInfo ct{};
        ct.texture = sD.scene_tex;
        ct.clear_color = { (bdc & 255) / 255.0f, ((bdc >> 8) & 255) / 255.0f, ((bdc >> 16) & 255) / 255.0f, 0.85f };
        ct.load_op = SDL_GPU_LOADOP_CLEAR;
        ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUDepthStencilTargetInfo dep{};
        dep.texture = sD.depth_tex;
        dep.clear_depth = 1.0f;
        dep.load_op = SDL_GPU_LOADOP_CLEAR;
        dep.store_op = SDL_GPU_STOREOP_DONT_CARE;
        dep.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        dep.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

        DioramaSceneUbo su{};
        su.camAndFade[0] = eye[0]; su.camAndFade[1] = eye[1]; su.camAndFade[2] = eye[2];
        su.camAndFade[3] = cfg->diorama_wall_fade ? 1.0f : 0.0f;
        /* Tight sightline tunnel + invZScale (sinPitch) in .w for Contact AO un-projection. */
        su.fadeParams[0] = 0.28f; su.fadeParams[1] = 10.0f; su.fadeParams[2] = 6.0f; su.fadeParams[3] = sinPitch;

        /* Directional sun + shadow strength calibrated per biome (bold sunny in
         * Overworld/Forest, atmospheric directional + dynamic torches in Dungeons). */
        const bool isOutdoor = (world->biome == HD2D_BIOME_OVERWORLD || world->biome == HD2D_BIOME_FOREST);
        const float biomeShadowMul = isOutdoor ? 1.0f : (world->biome == HD2D_BIOME_INTERIOR ? 0.65f : 0.45f);
        su.sunDirAndElev[0] = sunDir[0]; su.sunDirAndElev[1] = sunDir[1]; su.sunDirAndElev[2] = sunDir[2];
        su.sunDirAndElev[3] = cfg->diorama_shadow_strength * biomeShadowMul;

        /* Clean, bright sunlit miniature daylight in Overworld/Forest matching the
         * crisp, airy Pokemon 2.5D references (luminous paths, clean cool slate-blue shadows). */
        const float ambMul = cfg->ambient_intensity;
        if (!cfg->lighting_enabled) {
            su.sunColorAndShadow[0] = 0.0f;
            su.sunColorAndShadow[1] = 0.0f;
            su.sunColorAndShadow[2] = 0.0f;
            su.ambientAndBiome[0] = 0.92f * ambMul;
            su.ambientAndBiome[1] = 0.92f * ambMul;
            su.ambientAndBiome[2] = 0.92f * ambMul;
            su.shadowTintAndAO[0] = 0.55f;
            su.shadowTintAndAO[1] = 0.58f;
            su.shadowTintAndAO[2] = 0.66f;
        } else if (isOutdoor && !world->is_twilight_area) {
            if (world->day_night_active) {
                su.sunColorAndShadow[0] = world->day_sun_rgb[0] * ambMul;
                su.sunColorAndShadow[1] = world->day_sun_rgb[1] * ambMul;
                su.sunColorAndShadow[2] = world->day_sun_rgb[2] * ambMul;
                su.ambientAndBiome[0] = world->day_ambient_rgb[0] * ambMul;
                su.ambientAndBiome[1] = world->day_ambient_rgb[1] * ambMul;
                su.ambientAndBiome[2] = world->day_ambient_rgb[2] * ambMul;
                su.shadowTintAndAO[0] = world->day_shadow_tint[0];
                su.shadowTintAndAO[1] = world->day_shadow_tint[1];
                su.shadowTintAndAO[2] = world->day_shadow_tint[2];
            } else {
                su.sunColorAndShadow[0] = 0.48f * ambMul;
                su.sunColorAndShadow[1] = 0.46f * ambMul;
                su.sunColorAndShadow[2] = 0.40f * ambMul;
                su.ambientAndBiome[0] = world->ambient_rgb[0] * 0.94f * ambMul;
                su.ambientAndBiome[1] = world->ambient_rgb[1] * 0.96f * ambMul;
                su.ambientAndBiome[2] = world->ambient_rgb[2] * 0.99f * ambMul;
                su.shadowTintAndAO[0] = 0.46f;
                su.shadowTintAndAO[1] = 0.56f;
                su.shadowTintAndAO[2] = 0.76f;
            }
        } else {
            su.sunColorAndShadow[0] = world->sun_rgb[0] * 1.25f * ambMul;
            su.sunColorAndShadow[1] = world->sun_rgb[1] * 1.25f * ambMul;
            su.sunColorAndShadow[2] = world->sun_rgb[2] * 1.25f * ambMul;
            su.ambientAndBiome[0] = world->ambient_rgb[0] * ambMul;
            su.ambientAndBiome[1] = world->ambient_rgb[1] * ambMul;
            su.ambientAndBiome[2] = world->ambient_rgb[2] * ambMul;
            su.shadowTintAndAO[0] = world->shadow_tint[0];
            su.shadowTintAndAO[1] = world->shadow_tint[1];
            su.shadowTintAndAO[2] = world->shadow_tint[2];
        }
        su.sunColorAndShadow[3] = cfg->diorama_shadow_softness;
        su.ambientAndBiome[3] = (float)world->biome;
        su.shadowTintAndAO[3] = cfg->surface_renewal_enabled ? cfg->contact_ao_strength : 0.0f;

        /* Focus plane tracks Link smoothly in Z-compensated world coordinates. */
        float focusZ = target3[2];
        if (world->player_valid) {
            const float linkRoomZ = (float)(gPlayerEntity.base.y.HALF.HI - gRoomControls.origin_y) * zScale;
            focusZ = std::clamp(linkRoomZ, target3[2] - 32.0f * zScale, target3[2] + 32.0f * zScale);
        }
        su.focusAndDof[0] = focusZ;
        su.focusAndDof[1] = cfg->diorama_focus_band * 160.0f * zScale; /* crisp focal band half-width */
        su.focusAndDof[2] = 54.0f * zScale;                            /* creamy bokeh transition */
        su.focusAndDof[3] = (float)cfg->preset;

        su.scrollAndTime[0] = scrollX;
        su.scrollAndTime[1] = scrollY;
        su.scrollAndTime[2] = world->time_sec;
        su.scrollAndTime[3] = (float)world->light_count;

        su.occInfoAndWater[0] = world->occ_offset_x;
        su.occInfoAndWater[1] = world->occ_offset_y;
        su.occInfoAndWater[2] = (float)HD2D_OCC_W;
        su.occInfoAndWater[3] = (float)HD2D_OCC_H;

        su.extraFlags[0] = cfg->water_shader_enabled ? cfg->water_intensity : 0.0f;
        su.extraFlags[1] = 1.0f / (float)sD.shadow_size;
        su.extraFlags[2] = cfg->lighting_enabled ? cfg->dynamic_light_intensity : 0.0f;
        GatherFadeActors(su, hScale, zScale);

        /* Convert dynamic screen-space lights to Z-compensated room-local 3D world X/Z. */
        LightArrayUbo la{};
        for (int i = 0; i < world->light_count && i < HD2D_MAX_LIGHTS; ++i) {
            la.lights[i] = world->lights[i];
            la.lights[i].pos_x += scrollX;
            la.lights[i].pos_y = (la.lights[i].pos_y + scrollY) * zScale;
        }

        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, &dep);
        SDL_GPUViewport vp{ 0, 0, (float)sD.scene_w, (float)sD.scene_h, 0, 1 };
        SDL_SetGPUViewport(rp, &vp);

        SDL_GPUTextureSamplerBinding binds[7] = {
            { sD.vram_tex, sh.sampler_nearest },
            { sD.map_tex, sh.sampler_nearest },
            { sD.pal_tex, sh.sampler_nearest },
            { sD.bgaux_tex, sh.sampler_nearest },
            { sD.mask_tex, sh.sampler_nearest },
            { sD.shadow_tex, sD.sampler_shadow },
            { occ_tex, sh.sampler_linear },
        };
        SDL_GPUBufferBinding vb{ sD.vert_buf, 0 };

        SDL_BindGPUGraphicsPipeline(rp, sD.pipe_scene);
        SDL_BindGPUFragmentSamplers(rp, 0, binds, 7);
        SDL_BindGPUVertexBuffers(rp, 0, &vb, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, &su, sizeof(su));
        SDL_PushGPUFragmentUniformData(cmd, 1, &la, sizeof(la));

        /* Optional BG3 sky/backdrop at far depth */
        if (dynN > backFirstVert) {
            DioramaCamUbo bcu{};
            Mat4 back = OrthoScreen((float)viewW, 160.0f);
            back.m[14] = 0.99999f;
            std::memcpy(bcu.camMvp, back.m, sizeof(bcu.camMvp));
            std::memcpy(bcu.lightMvp, lightMvp.m, sizeof(bcu.lightMvp));
            SDL_PushGPUVertexUniformData(cmd, 0, &bcu, sizeof(bcu));
            SDL_DrawGPUPrimitives(rp, (Uint32)(dynN - backFirstVert), 1, dynFirst + (Uint32)backFirstVert, 0);
        }

        DioramaCamUbo dcu{};
        std::memcpy(dcu.camMvp, camMvp.m, sizeof(dcu.camMvp));
        std::memcpy(dcu.lightMvp, lightMvp.m, sizeof(dcu.lightMvp));
        SDL_PushGPUVertexUniformData(cmd, 0, &dcu, sizeof(dcu));

        if (sD.map_vert_count > 0) {
            SDL_DrawGPUPrimitives(rp, (Uint32)sD.map_vert_count, 1, 0, 0);
        }
        if (spriteVerts > 0) {
            SDL_BindGPUGraphicsPipeline(rp, sD.pipe_sprite);
            SDL_BindGPUFragmentSamplers(rp, 0, binds, 7);
            SDL_BindGPUVertexBuffers(rp, 0, &vb, 1);
            SDL_PushGPUVertexUniformData(cmd, 0, &dcu, sizeof(dcu));
            SDL_DrawGPUPrimitives(rp, (Uint32)spriteVerts, 1, dynFirst, 0);
        }
        SDL_EndGPURenderPass(rp);
    }

    /* =========================================================================
     * PASS C: Selective Sun Bloom & Emissive Glow (Dual-Kawase, 2-4 mips)
     * On entry-level mobile GPUs (Adreno 600-619) in Low preset, skip the multi-mip
     * bloom pyramid so total GPU work stays at 2 passes (Mirage + Composite) for ~60 FPS!
     * ========================================================================= */
    const bool mobileTwoPass = (sh.low_end_mobile && sD.pipe_mirage_mobile != nullptr);
    const bool runBloom = !world->is_clean_interior && cfg->bloom_enabled && !mobileTwoPass;
    const int bloomLevels = (cfg->preset <= HD2D_PRESET_LOW) ? 2 : ((cfg->preset >= HD2D_PRESET_HIGH) ? 4 : 3);
    if (runBloom) {
        const bool sunnyBiome = (world->biome == HD2D_BIOME_OVERWORLD || world->biome == HD2D_BIOME_FOREST);
        BloomPreUbo bp{};
        /* Surgical ALTTP Core Bloom threshold (0.90, knee 0.14):
         * Focuses cleanly on emissive cores (charged sword, torches, lava, portals,
         * water sparkles) & true sunlit peaks — zero muddy halo on Link's face! */
        bp.threshKneeTexel[0] = sunnyBiome ? (mirageMode ? 0.90f : 0.88f) : std::max(0.86f, world->bloom_threshold);
        bp.threshKneeTexel[1] = sunnyBiome ? 0.14f : world->bloom_knee;
        bp.threshKneeTexel[2] = 1.0f / (float)sD.scene_w;
        bp.threshKneeTexel[3] = 1.0f / (float)sD.scene_h;

        SDL_GPUColorTargetInfo ct{};
        ct.texture = sD.bloom_down[0];
        ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
        ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUTextureSamplerBinding sb{ sD.scene_tex, sh.sampler_linear };
        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(rp, sD.pipe_bloom_pre);
        SDL_BindGPUFragmentSamplers(rp, 0, &sb, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, &bp, sizeof(bp));
        SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
        SDL_EndGPURenderPass(rp);

        for (int i = 1; i < bloomLevels; ++i) {
            KawaseUbo ku{};
            ku.halfPixelAndParam[0] = 0.5f / (float)sD.bloom_w[i - 1];
            ku.halfPixelAndParam[1] = 0.5f / (float)sD.bloom_h[i - 1];
            ku.halfPixelAndParam[2] = (sunnyBiome && mirageMode) ? 1.02f : 1.25f;
            ct.texture = sD.bloom_down[i];
            SDL_GPUTextureSamplerBinding db{ sD.bloom_down[i - 1], sh.sampler_linear };
            rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(rp, sh.pipe_bloom_down);
            SDL_BindGPUFragmentSamplers(rp, 0, &db, 1);
            SDL_PushGPUFragmentUniformData(cmd, 0, &ku, sizeof(ku));
            SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
            SDL_EndGPURenderPass(rp);
        }

        for (int i = bloomLevels - 2; i >= 0; --i) {
            SDL_GPUTexture* lo = (i == bloomLevels - 2) ? sD.bloom_down[i + 1] : sD.bloom_up[i + 1];
            KawaseUbo ku{};
            ku.halfPixelAndParam[0] = 0.5f / (float)sD.bloom_w[i + 1];
            ku.halfPixelAndParam[1] = 0.5f / (float)sD.bloom_h[i + 1];
            ku.halfPixelAndParam[2] = (sunnyBiome && mirageMode) ? 0.92f : 1.15f;
            ku.halfPixelAndParam[3] = (sunnyBiome && mirageMode) ? 0.58f : 0.65f;
            ct.texture = sD.bloom_up[i];
            SDL_GPUTextureSamplerBinding ub[2] = { { lo, sh.sampler_linear }, { sD.bloom_down[i], sh.sampler_linear } };
            rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(rp, sh.pipe_bloom_up);
            SDL_BindGPUFragmentSamplers(rp, 0, ub, 2);
            SDL_PushGPUFragmentUniformData(cmd, 0, &ku, sizeof(ku));
            SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
            SDL_EndGPURenderPass(rp);
        }
    }

    /* =========================================================================
     * PASS D: 2-Pass Separable Tilt-Shift Bokeh DoF (Horizontal -> Vertical)
     * True GPU bypass: when diorama_dof_enabled == false, skip BOTH blur passes
     * completely (zero GPU cost, 100% razor-sharp edge-to-edge image).
     * ========================================================================= */
    const bool runDof = !world->is_clean_interior && !mobileTwoPass && cfg->tilt_shift_enabled &&
                        cfg->diorama_dof_enabled && (cfg->diorama_dof_strength > 0.001f);
    if (runDof) {
        const float maxRad = (cfg->preset >= HD2D_PRESET_HIGH) ? 16.0f
                           : (cfg->preset == HD2D_PRESET_MEDIUM) ? 13.5f : 6.5f;
        /* Pass D1: Horizontal blur scene_tex -> dof_tmp */
        {
            DofParamsUbo dp{};
            dp.dirAndRadius[0] = 1.0f / (float)sD.dof_w;
            dp.dirAndRadius[1] = 0.0f;
            dp.dirAndRadius[2] = maxRad;
            dp.dirAndRadius[3] = cfg->diorama_dof_strength;

            SDL_GPUColorTargetInfo ct{};
            ct.texture = sD.dof_tmp;
            ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
            ct.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPUTextureSamplerBinding b{ sD.scene_tex, sh.sampler_linear };
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(rp, sD.pipe_dof);
            SDL_BindGPUFragmentSamplers(rp, 0, &b, 1);
            SDL_PushGPUFragmentUniformData(cmd, 0, &dp, sizeof(dp));
            SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
            SDL_EndGPURenderPass(rp);
        }
        /* Pass D2: Vertical blur dof_tmp -> dof_out */
        {
            DofParamsUbo dp{};
            dp.dirAndRadius[0] = 0.0f;
            dp.dirAndRadius[1] = 1.0f / (float)sD.dof_h;
            dp.dirAndRadius[2] = maxRad;
            dp.dirAndRadius[3] = cfg->diorama_dof_strength;

            SDL_GPUColorTargetInfo ct{};
            ct.texture = sD.dof_out;
            ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
            ct.store_op = SDL_GPU_STOREOP_STORE;
            SDL_GPUTextureSamplerBinding b{ sD.dof_tmp, sh.sampler_linear };
            SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
            SDL_BindGPUGraphicsPipeline(rp, sD.pipe_dof);
            SDL_BindGPUFragmentSamplers(rp, 0, &b, 1);
            SDL_PushGPUFragmentUniformData(cmd, 0, &dp, sizeof(dp));
            SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);
            SDL_EndGPURenderPass(rp);
        }
    }

    /* =========================================================================
     * PASS E: Final Composite -> swap_tex + Pure 2D HudColor + Native HD Particles
     * ========================================================================= */
    {
        /* Compute destination viewport inside swapchain (Portrait Native Expanded / Portrait
         * Classic Top / Landscape stretch-free 16:9 / Ultrawide 20:9-21:9 / GBA 3:2 / Stretch). */
        float vpX = 0.0f, vpY = 0.0f, vpW = (float)swap_w, vpH = (float)swap_h;
        float hx = 0.0f, hy = 0.0f, hw = vpW, hh = vpH;
#ifdef __ANDROID__
        const bool isPortrait = (swap_h > swap_w);
        if (isPortrait) {
            const float frameAsp = (float)std::max(1, log_w) / (float)std::max(1, log_h);
            vpW = (float)swap_w;
            vpH = vpW / frameAsp;
            if (vpH > (float)swap_h) {
                vpH = (float)swap_h;
                vpW = vpH * frameAsp;
            }
            vpX = ((float)swap_w - vpW) * 0.5f;
            const float topSafe = std::round((float)swap_h * 0.055f);
            if (cfg->portrait_layout_mode == 1) {
                /* Portrait Classic: crisp 3:2 pinned below display cutout, controls below */
                vpY = topSafe;
                if (vpY + vpH > (float)swap_h) vpY = std::max(0.0f, (float)swap_h - vpH);
                hx = 0.0f; hy = 0.0f; hw = vpW; hh = vpH;
            } else if (log_h > 160) {
                /* Portrait Native Expanded Full-Screen (1:1 square pixels, zero stretch!) */
                vpY = ((float)swap_h - vpH) * 0.5f;
                /* Anchor 240x160 HUD safely below display cutout at exact 1:1 pixel width */
                hw = vpW;
                hh = vpW * (160.0f / (float)std::max(1, log_w));
                hx = 0.0f;
                hy = std::max(0.0f, topSafe - vpY);
            } else {
                /* Small interior or menu in Portrait Expanded: clean 1:1 upper-centered */
                vpY = std::max(topSafe, ((float)swap_h - vpH) * 0.30f);
                if (vpY + vpH > (float)swap_h) vpY = std::max(0.0f, (float)swap_h - vpH);
                hx = 0.0f; hy = 0.0f; hw = vpW; hh = vpH;
            }
        } else {
            const PortAspectMode am = Port_Config_AspectMode();
            if (am != PORT_ASPECT_SUPER_ULTRAWIDE_32_9) {
                float stageW = (float)swap_w;
                float stageH = (float)swap_h;
                if (am == PORT_ASPECT_WIDESCREEN_16_9 || am == PORT_ASPECT_NATIVE_3_2) {
                    const float targetAsp = (am == PORT_ASPECT_WIDESCREEN_16_9) ? (16.0f / 9.0f) : (3.0f / 2.0f);
                    const float swapAsp = (float)swap_w / (float)std::max(1, swap_h);
                    if (swapAsp > targetAsp) {
                        stageH = (float)swap_h;
                        stageW = stageH * targetAsp;
                    } else {
                        stageW = (float)swap_w;
                        stageH = stageW / targetAsp;
                    }
                }
                const float frameAsp = (float)std::max(1, log_w) / (float)std::max(1, log_h);
                const float stageAsp = stageW / std::max(1.0f, stageH);
                if (stageAsp > frameAsp) {
                    vpH = stageH;
                    vpW = vpH * frameAsp;
                } else {
                    vpW = stageW;
                    vpH = vpW / frameAsp;
                }
                vpX = ((float)swap_w - vpW) * 0.5f;
                vpY = ((float)swap_h - vpH) * 0.5f;
            }
            hw = vpW;
            hh = hw * (float)log_h / (float)std::max(1, log_w);
            if (hh > vpH) {
                hh = vpH;
                hw = hh * (float)log_w / (float)std::max(1, log_h);
            }
            hx = (vpW - hw) * 0.5f;
            hy = (vpH - hh) * 0.5f;
        }
#else
        hw = vpW;
        hh = hw * (float)log_h / (float)std::max(1, log_w);
        if (hh > vpH) {
            hh = vpH;
            hw = hh * (float)log_w / (float)std::max(1, log_h);
        }
        hx = (vpW - hw) * 0.5f;
        hy = (vpH - hh) * 0.5f;
#endif

        DioramaCompUbo cu{};
        cu.hudRect[0] = hx / std::max(1.0f, vpW);
        cu.hudRect[1] = hy / std::max(1.0f, vpH);
        cu.hudRect[2] = hw / std::max(1.0f, vpW);
        cu.hudRect[3] = hh / std::max(1.0f, vpH);
        cu.logicalAndSwap[0] = (float)log_w;
        cu.logicalAndSwap[1] = (float)log_h;
        cu.logicalAndSwap[2] = vpW;
        cu.logicalAndSwap[3] = vpH;
        const bool sunnyBiomeComp = (world->biome == HD2D_BIOME_OVERWORLD || world->biome == HD2D_BIOME_FOREST);
        cu.postParams[0] = runDof ? cfg->diorama_dof_strength : 0.0f;
        cu.postParams[1] =
            runBloom ? (cfg->diorama_sun_bloom * (sunnyBiomeComp ? 0.72f : 0.78f)) : 0.0f;
        cu.postParams[2] = cfg->color_grading;
        cu.postParams[3] = world->vignette_strength * cfg->vignette_intensity * 0.75f;
        cu.splitAndState[0] = cfg->split_screen ? 1.0f : 0.0f;
        cu.splitAndState[1] = cfg->split_pos;
        cu.splitAndState[2] = world->is_clean_interior ? 0.0f : world->effect_weight;
        cu.splitAndState[3] = (float)world->biome;

        const bool useCompMobile = (mobileTwoPass && !cfg->split_screen && !world->is_clean_interior &&
                                    world->effect_weight > 0.98f && sD.pipe_comp_mobile);
        SDL_GPUColorTargetInfo ct{};
        ct.texture = swap_tex;
        ct.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
        ct.load_op = (useCompMobile && vpX == 0.0f && vpY == 0.0f && vpW >= (float)swap_w && vpH >= (float)swap_h)
                         ? SDL_GPU_LOADOP_DONT_CARE
                         : SDL_GPU_LOADOP_CLEAR;
        ct.store_op = SDL_GPU_STOREOP_STORE;

        SDL_GPUTextureSamplerBinding binds[5] = {
            { sD.scene_tex, sh.sampler_linear },
            { runDof ? sD.dof_out : sD.scene_tex, sh.sampler_linear },
            { sD.bloom_up[0], sh.sampler_linear },
            { hud_color, sh.sampler_linear },
            { original_tex, sh.sampler_linear },
        };

        SDL_GPURenderPass* rp = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
        SDL_GPUViewport vp{ vpX, vpY, vpW, vpH, 0, 1 };
        SDL_SetGPUViewport(rp, &vp);

        if (useCompMobile) {
            SDL_GPUTextureSamplerBinding mbinds[2] = {
                { sD.scene_tex, sh.sampler_linear },
                { hud_color, sh.sampler_nearest },
            };
            SDL_BindGPUGraphicsPipeline(rp, sD.pipe_comp_mobile);
            SDL_BindGPUFragmentSamplers(rp, 0, mbinds, 2);
        } else {
            SDL_BindGPUGraphicsPipeline(rp, sD.pipe_comp);
            SDL_BindGPUFragmentSamplers(rp, 0, binds, 5);
        }
        SDL_PushGPUFragmentUniformData(cmd, 0, &cu, sizeof(cu));
        SDL_DrawGPUPrimitives(rp, 4, 1, 0, 0);

        /* Native-resolution HD Particles in the centered GBA viewport (masked by HUD & split). */
        if (particle_verts > 0 && world->effect_weight > 0.01f && sh.pipe_particle && particle_vb) {
            SDL_GPUViewport pvp{ vpX + hx, vpY + hy, hw, hh, 0, 1 };
            SDL_SetGPUViewport(rp, &pvp);

            ParticleParamsUbo pu{};
            pu.logicalAndViewport[0] = (float)log_w;
            pu.logicalAndViewport[1] = (float)log_h;
            pu.logicalAndViewport[2] = hw;
            pu.logicalAndViewport[3] = hh;
            pu.splitAndEffect[0] = cfg->split_screen ? 1.0f : 0.0f;
            pu.splitAndEffect[1] = cfg->split_pos;
            pu.splitAndEffect[2] = world->effect_weight;

            SDL_GPUBufferBinding pvb{ particle_vb, 0 };
            SDL_GPUTextureSamplerBinding pbind{ hud_color, sh.sampler_linear };
            SDL_BindGPUGraphicsPipeline(rp, sh.pipe_particle);
            SDL_BindGPUVertexBuffers(rp, 0, &pvb, 1);
            SDL_BindGPUFragmentSamplers(rp, 0, &pbind, 1);
            SDL_PushGPUFragmentUniformData(cmd, 0, &pu, sizeof(pu));
            SDL_DrawGPUPrimitives(rp, (Uint32)particle_verts, 1, 0, 0);
        }

        SDL_EndGPURenderPass(rp);
    }

    return true;
}

#endif /* TMC_GPU_RENDERER */
