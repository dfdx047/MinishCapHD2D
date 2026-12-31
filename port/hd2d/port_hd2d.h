// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once
/*
 * port_hd2d.h — Public interface for the HD-2D Remaster pipeline.
 *
 * Plugs into port_gpu_renderer.cpp (mirroring Port_Voxel_Present), port_bios.c
 * (live toggle hotkeys), and port_imgui_menu.cpp (F8 HD-2D Remaster panel).
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Live toggle Original <-> HD-2D (persisted in hd2d_config.json). */
void Port_HD2D_Toggle(void);
bool Port_HD2D_IsEnabled(void);
/* True when HD-2D actually presented the last frame (used to suppress conflicting
 * overlays such as Port_HDText_Draw while HD-2D owns the swapchain). */
bool Port_HD2D_IsActive(void);
/* True when the 2.5D Diorama 3D perspective camera rendered the last frame
 * (tells port_draw.c to retain off-screen top/side entities in OAM). */
bool Port_HD2D_IsDioramaActive(void);
/* True when the current frame actually needs the CPU VirtuaPPU framebuffer uploaded to
 * sSourceTexture (menus, fades, split-screen, debug Original view, or capture). When false,
 * port_ppu.cpp skips virtuappu_render_frame() and port_gpu_renderer.cpp skips uploading
 * sSourceTexture completely (huge CPU + bandwidth savings on mobile & desktop). */
bool Port_HD2D_NeedsSourceFramebuffer(void);
/* True on entry-level mobile GPUs (Adreno 600-619, e.g. Snapdragon 665 / Adreno 610) where
 * 8-SSBO GPU MRT + RGBA16F exceed GMEM bandwidth and the CPU-MRT + 2-pass RGBA8 fast path
 * runs ~20x faster. */
bool Port_HD2D_IsLowEndMobileGpu(void);
void Port_HD2D_ReloadPacks(void);
void Port_HD2D_Shutdown(void);

#ifdef __cplusplus
}

struct SDL_GPUCommandBuffer;
struct SDL_GPUTexture;

/* Prepare/resize all HD-2D & Diorama render targets BEFORE acquiring the
 * SDL_GPU command buffer so SDL_WaitForGPUIdle + texture release NEVER runs
 * mid-frame inside an open command buffer (critical on Arm Mali-G615). */
void Port_HD2D_PrepareTargetsBeforeCmd(int swap_w, int swap_h);

/* Present one frame through the 6-pass HD-2D SDL_GPU pipeline.
 * Returns false when HD-2D is disabled or unavailable (zero cost in Original
 * mode; caller falls through to stock presentation).
 * Must be called outside any SDL_GPURenderPass. */
bool Port_HD2D_Present(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swap_tex, int swap_w, int swap_h,
                       SDL_GPUTexture* original_tex, int orig_w, int orig_h);

/* Renders the "HD-2D Remaster" ImGui section inside the F8 menu. */
void Port_HD2D_DrawImGui(void);
#endif
