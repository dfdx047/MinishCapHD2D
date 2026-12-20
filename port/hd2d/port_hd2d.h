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
void Port_HD2D_ReloadPacks(void);
void Port_HD2D_Shutdown(void);

#ifdef __cplusplus
}

struct SDL_GPUCommandBuffer;
struct SDL_GPUTexture;

/* Present one frame through the 6-pass HD-2D SDL_GPU pipeline.
 * Returns false when HD-2D is disabled or unavailable (zero cost in Original
 * mode; caller falls through to stock presentation).
 * Must be called outside any SDL_GPURenderPass. */
bool Port_HD2D_Present(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swap_tex, int swap_w, int swap_h,
                       SDL_GPUTexture* original_tex, int orig_w, int orig_h);

/* Renders the "HD-2D Remaster" ImGui section inside the F8 menu. */
void Port_HD2D_DrawImGui(void);
#endif
