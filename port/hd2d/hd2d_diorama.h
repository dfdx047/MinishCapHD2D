// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once
/*
 * hd2d_diorama.h — 2.5D Diorama Renderer (3D perspective camera, closed extruded
 * room geometry, upright entity billboards, 3D directional Shadow Mapping,
 * dynamic 3D dungeon lights, Living Water/Lava, Sun Bloom & 2-pass Tilt-Shift DoF).
 *
 * Vulkan 1.1 / SDL3 SDL_GPU mobile-ready. Leaves port_voxel.* 100% untouched.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef TMC_GPU_RENDERER
#include <SDL3/SDL_gpu.h>
#endif

struct Hd2dWorldSnapshot;
struct Hd2dConfig;

#ifdef TMC_GPU_RENDERER
typedef struct Hd2dDioramaSharedGpu {
    SDL_GPUDevice* dev;
    SDL_GPUTextureFormat swap_fmt;
    SDL_GPUTextureFormat hdr_fmt;
    SDL_GPUTextureFormat bloom_fmt;
    SDL_GPUShader* vert_quad;
    SDL_GPUGraphicsPipeline* pipe_bloom_down;
    SDL_GPUGraphicsPipeline* pipe_bloom_up;
    SDL_GPUGraphicsPipeline* pipe_particle;
    SDL_GPUSampler* sampler_nearest;
    SDL_GPUSampler* sampler_linear;
    bool low_end_mobile;
} Hd2dDioramaSharedGpu;

/* True when the current room can render in 2.5D Diorama mode (not title/menu/subtask/barrel). */
bool Hd2d_Diorama_IsApplicable(void);

/* Prepare/resize all Diorama render targets BEFORE acquiring the SDL_GPU
 * command buffer (calls SDL_WaitForGPUIdle before releasing in-flight targets). */
void Hd2d_Diorama_PrepareTargetsBeforeCmd(const Hd2dDioramaSharedGpu& shared, int swap_w, int swap_h, int preset);

/* Render one frame through the 5-pass 2.5D Diorama pipeline (`Diorama Mirage`
 * continuous plane + shadow mirage OR `Diorama Extruded` 3D geometry) into
 * `swap_tex`, compositing pure 2D `hud_color` and native-res HD particles on top. */
bool Hd2d_Diorama_Render(SDL_GPUCommandBuffer* cmd, const Hd2dDioramaSharedGpu& shared, SDL_GPUTexture* swap_tex,
                         int swap_w, int swap_h, SDL_GPUTexture* original_tex, SDL_GPUTexture* world_color,
                         SDL_GPUTexture* world_meta, SDL_GPUTexture* mat_tex, SDL_GPUTexture* hud_color,
                         SDL_GPUTexture* occ_tex, SDL_GPUBuffer* particle_vb, int particle_verts, int log_w, int log_h,
                         int view_scroll_y, const Hd2dWorldSnapshot* world, const Hd2dConfig* cfg);

void Hd2d_Diorama_Shutdown(SDL_GPUDevice* dev);
#endif
