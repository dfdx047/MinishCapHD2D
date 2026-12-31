// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

/*
 * port_android_stubs.cpp — Clean zero-bloat stubs for desktop-only subsystems
 * pruned from the Android arm64-v8a build (Dear ImGui, TTS, PC A11y, Level
 * Editor, Discord RPC, libcurl Updater, Voxel legacy, libretro .glslp, desktop
 * touch overlay & SDL file picker).
 *
 * Compiled ONLY when __ANDROID__ is defined — PC builds are 100% untouched.
 */

#ifdef __ANDROID__

#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "../port_imgui_menu.h"
#include "../port_tts.h"
#include "../port_voxel.h"
#include "../port_hd_text.h"

/* gPortVoxelOamTagsBuild, gPortVoxelOamTags, and Port_Voxel_LatchOamTags
 * are already defined by the core PPU/draw module. */

extern "C" {

/* ---- Dear ImGui & Debug Menu stubs (replaced by Jetpack Compose Overlay) ---- */
void Port_ImGui_Init(SDL_Window*, SDL_Renderer*) {}
void Port_ImGui_Shutdown(void) {}
bool Port_ImGui_CanPresent(void) { return false; }
bool Port_ImGui_WantsTextInput(void) { return false; }
bool Port_ImGui_WantsMouse(void) { return false; }
void Port_ImGui_HandleEvent(const SDL_Event*) {}
bool Port_ImGui_IsEnabled(void) { return false; }
bool Port_ImGui_RibbonEnabled(void) { return false; }
void Port_ImGui_SetRibbonEnabled(bool) {}
bool Port_ImGui_QuitConfirmed(void) { return false; }
void Port_ImGui_RequestQuitModal(void) {}
bool Port_ImGui_Render(void) { return false; }
bool Port_ImGui_RenderPrelaunch(bool, const char*, const char*, bool* play, bool* change) {
    if (play) *play = true;
    if (change) *change = false;
    return false;
}
bool Port_ImGui_RenderExtractProgress(const char*, float, int, int) { return false; }
#ifdef TMC_GPU_RENDERER
void Port_ImGui_PrepareDrawDataGpu(SDL_GPUCommandBuffer*) {}
void Port_ImGui_RenderDrawDataGpu(SDL_GPUCommandBuffer*, SDL_GPURenderPass*) {}
#endif

void Port_DebugMenu_Toggle(void) {}
bool Port_DebugMenu_IsOpen(void) { return false; }
void Port_DebugMenu_Draw(void) {}
void Port_DebugMenu_Render(struct SDL_Renderer*, int, int) {}
void Port_DebugMenu_ToastFromExternal(const char*) {}
void Port_DebugMenu_SetToast(const char*) {}
bool Port_DebugMenu_HandleKey(int) { return false; }

/* ---- HD-2D ImGui UI stub (replaced by Jetpack Compose Side Overlay) ---- */
void Port_HD2D_DrawImGui(void) {}

/* ---- Menu background & HD text stubs ---- */
void Port_MenuBackground_Init(void) {}
void Port_MenuBackground_Shutdown(void) {}
void Port_MenuBackground_Update(void) {}
void Port_MenuBackground_Render(void) {}
bool Port_MenuBackground_IsActive(void) { return false; }
void Port_HDText_Draw(const uint32_t*, int, int, int, float, float, float, float) {}

/* ---- Desktop TTS & PC A11y stubs ---- */
bool Port_TTS_Init(void) { return false; }
void Port_TTS_Shutdown(void) {}
bool Port_TTS_GetEnabled(void) { return false; }
void Port_TTS_SetEnabled(bool) {}
void Port_TTS_Speak(const char*, const PortTtsOptions*) {}
void Port_TTS_AnnounceMessage(const char*) {}
void Port_TTS_AnnounceError(const char*) {}
void Port_TTS_OnFocusChanged(const char*) {}
void Port_TTS_Stop(void) {}
void Port_TTS_Pause(void) {}
void Port_TTS_Resume(void) {}
bool Port_TTS_IsSpeaking(void) { return false; }
void Port_TTS_Update(void) {}
void Port_A11y_Init(void) {}
void Port_A11y_Update(void) {}
void Port_A11y_ScanSurroundings(void) {}
void Port_A11y_CycleNext(void) {}
void Port_A11y_LookAround(void) {}
void Port_A11yAudio_Mix(int16_t*, int) {}
void Port_A11yAudio_PlayTone(float, float, float) {}

/* ---- Legacy Voxel C API (OAM tag latch lives in core draw module) ---- */
bool Port_Voxel_IsDrawing(void) { return false; }
void Port_Voxel_RequestShot(const char*) {}

/* ---- Desktop Level Editor, Discord RPC, Update Checker, .glslp, Touch, Picker, BugReport ---- */
bool Port_LevelEditor_IsOpen(void) { return false; }
void Port_LevelEditor_Toggle(void) {}
void Port_LevelEditor_OnRoomLoad(void) {}
bool Port_LevelEditor_HandleKey(int, int) { return false; }
void Port_LevelEditor_HandleMouseButton(int, int, float, float) {}
void Port_LevelEditor_HandleMouseMotion(float, float) {}

void Port_DiscordRpc_Init(void) {}
void Port_DiscordRpc_Shutdown(void) {}
void Port_DiscordRpc_Update(void) {}
void Port_DiscordRpc_SetEnabled(bool) {}

void Port_UpdateCheck_Start(void) {}
void Port_UpdateCheck_Shutdown(void) {}
void Port_CheckForUpdates(SDL_Window*) {}

int Port_GlslpRuntime_IsActive(void) { return 0; }
int Port_GlslpRuntime_Load(const char*) { return 0; }
void Port_GlslpRuntime_Unload(void) {}
void Port_GlslpRuntime_Shutdown(void) {}
bool Port_GlslpRuntime_PresentFrame(SDL_GPUCommandBuffer*, SDL_GPUTexture*, SDL_GPUTexture*,
                                    int, int, int, int, uint32_t) { return false; }

void Port_TouchControls_Init(void) {}
void Port_TouchControls_Shutdown(void) {}
void Port_TouchControls_HandleEvent(const SDL_Event*) {}
void Port_TouchControls_NotifyRenderSize(int, int) {}
void Port_TouchControls_NotifyGamepadUsed(void) {}
void Port_TouchControls_SetGamepadAvailable(bool) {}
bool Port_TouchControls_InputPressed(int) { return false; }
void Port_TouchControls_Render(SDL_Renderer*, int, int) {}
bool Port_TouchControls_ConsumeSettingsRequest(void) { return false; }
uint16_t Port_TouchControls_GetButtons(void) { return 0; }
void Port_TouchControls_Draw(SDL_Renderer*) {}
bool Port_TouchControls_IsVisible(void) { return false; }
void Port_TouchControls_SetVisible(bool) {}

bool Port_RomPicker_PickAndCopy(SDL_Window*, char*, size_t) { return false; }
int Port_RomPicker_PromptAndInstall(void) { return 0; }
void Port_BugReport_InstallCrashHandlers(void) {}
void Port_BugReport_NoteBadHitbox(unsigned, unsigned, unsigned, unsigned long long) {}
char* Port_BugReport_Capture(const char*) { return NULL; }
int Port_CaptureBaseFramebufferPNG(const char*) { return 0; }
bool Port_WriteSurfacePNG(SDL_Surface*, const char*) { return false; }
void Port_PrelaunchLogo_Shutdown(void) {}
SDL_Surface* Port_CreateAppIcon(void) { return NULL; }

} // extern "C"

/* ---- Legacy Voxel C++ API stubs ---- */
bool Port_Voxel_Present(SDL_GPUCommandBuffer*, SDL_GPUTexture*, int, int) { return false; }
PortVoxelTileAhead Port_Voxel_TileAhead(void) { return PortVoxelTileAhead{false, -1, 0, PORT_VOXEL_SHAPE_AUTO}; }
void Port_Voxel_SetTileShape(int, int, int) {}
int Port_Voxel_AreaWallTiles(int) { return 2; }
void Port_Voxel_SetAreaWallTiles(int, int) {}
int Port_Voxel_CurrentArea(void) { return -1; }
void Port_Voxel_Shutdown(void) {}

#endif /* __ANDROID__ */
