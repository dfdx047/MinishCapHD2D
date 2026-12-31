// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

#pragma once
/*
 * hd2d_jni.h — Thread-safe Android JNI bridge between Jetpack Compose UI /
 * In-Game Side Overlay and the native C/C++ Minish Cap HD-2D engine.
 *
 * All parameter writes from the Android UI thread land in a lock-free/atomic
 * mailbox that is applied once per frame on the SDL/Vulkan render thread with
 * zero restart and zero stalls.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Called at the start of every frame on the render/game thread to apply any
 * live slider/toggle/save-state commands pushed from the Compose overlay. */
void Port_Android_ApplyPendingCommands(void);

/* Live Compose touch controls GBA button bitmask (bits match GBA REG_KEYINPUT:
 * bit 0=A, 1=B, 2=SELECT, 3=START, 4=RIGHT, 5=LEFT, 6=UP, 7=DOWN, 8=R, 9=L). */
uint16_t Port_Android_GetTouchMask(void);

/* Called from port_bios.c whenever a physical SDL_Gamepad input arrives. */
void Port_Android_NotifyGamepadActivity(bool connected);

/* Called from port_bios.c when gamepad chord (L3+R3 or Select+L1) is pressed
 * to request toggling the Compose In-Game Side Overlay. */
void Port_Android_NotifyOverlayToggleChord(void);

/* True while the user paused the game from the Compose Side Overlay. */
bool Port_Android_IsPaused(void);

/* True while the Compose In-Game Side Overlay is open (masks GBA game input). */
bool Port_Android_IsOverlayOpen(void);

/* True when the user tapped "Return to Launcher" inside the Compose Overlay. */
bool Port_Android_ConsumeExitRequested(void);

/* Called from port_gpu_renderer.cpp / port_hd2d.cpp once per frame to publish
 * real-time FPS, frametime (ms), Vulkan GPU name, HDR format & active biome. */
void Port_Android_UpdateTelemetry(float fps, float frametime_ms, int biome, int render_mode,
                                  const char* gpu_name, const char* hdr_fmt_name);

/* Publish live game context (true = Title/FileSelect/Pause Menu, false = Active Gameplay). */
void Port_Android_SetInMenu(bool in_menu);

/* Active fast-forward speed multiplier (1 = normal, 2 = 2x, 3 = 3x). */
int Port_Android_GetFastForwardMultiplier(void);

/* Active Android display refresh rate in Hz (pushed from GameActivity Display.Mode). */
int Port_Android_GetDisplayRefreshHz(void);

/* Process customizable physical gamepad hotkeys (FF, Save/Load, Overlay, HD-2D toggle). */
union SDL_Event;
void Port_Android_HandleGamepadEvent(const union SDL_Event* e);

/* Returns the configured Android working directory set by Kotlin before SDL_main,
 * or NULL if unset. */
const char* Port_Android_GetDataDir(void);

/* Portrait viewport state (updated by GPU present path when swap_h > swap_w). */
void Port_Android_SetPortraitViewport(bool is_portrait);
bool Port_Android_IsPortraitViewport(void);

#ifdef __cplusplus
}
#endif
