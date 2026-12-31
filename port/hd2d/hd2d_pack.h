// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once
/*
 * hd2d_pack.h — Data-driven hook for optional external HD Texture / Material Packs.
 *
 * Searches `hd2d_packs/manifest.json` via portable SDL_IOFromFile (compatible with
 * Linux/Windows data dirs AND Android APK `assets/hd2d_packs/`).
 *
 * When a matching override PNG (2x/4x faithful albedo, normal map, or
 * roughness/emissive map) exists for the active area/tileset, it is loaded and
 * bound for GPU sampling. When no external pack is installed, the procedural
 * world-space surface renewal pipeline operates automatically across 100% of
 * the game with zero overhead.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Hd2dPackStatus {
    bool manifest_found;
    int override_count;
    bool active_override_bound;
    char pack_name[64];
    char active_label[64];
} Hd2dPackStatus;

void Hd2d_Pack_GetStatus(Hd2dPackStatus* out);

#ifdef __cplusplus
}

struct SDL_GPUDevice;
struct SDL_GPUCommandBuffer;
struct SDL_GPUTexture;

typedef struct Hd2dPackGpuBindings {
    SDL_GPUTexture* albedo_tex;    /* 1x1 transparent fallback when unused */
    SDL_GPUTexture* normal_tex;    /* 1x1 flat normal (0.5,0.5,1,0) fallback when unused */
    SDL_GPUTexture* rough_em_tex;  /* 1x1 neutral fallback when unused */
    float albedo_weight;           /* 0.0 when procedural-only */
    float normal_weight;
    float rough_em_weight;
    float tile_scale;              /* world-space repeat scale (px) */
} Hd2dPackGpuBindings;

bool Hd2d_Pack_Init(SDL_GPUDevice* dev);
void Hd2d_Pack_Shutdown(SDL_GPUDevice* dev);
void Hd2d_Pack_Reload(SDL_GPUDevice* dev);

/* Resolve GPU textures for the current area/tileset; uploads on-demand if a
 * matching manifest override is present. Always returns valid non-null textures. */
Hd2dPackGpuBindings Hd2d_Pack_Resolve(SDL_GPUDevice* dev, SDL_GPUCommandBuffer* cmd, int area_id, int tileset_id);
#endif
