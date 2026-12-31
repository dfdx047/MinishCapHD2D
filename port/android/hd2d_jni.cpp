// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

/*
 * hd2d_jni.cpp — Real-time thread-safe JNI bridge for Minish Cap HD-2D Android.
 *
 * Exports JNI methods on `dev.picori.tmc.NativeBridge` (kept by proguard-rules.pro).
 */

#ifdef __ANDROID__

#include "hd2d_jni.h"
#include "../hd2d/hd2d_config.h"
#include "../hd2d/hd2d_particles.h"
#include "../hd2d/hd2d_world.h"
extern "C" {
#include "../port_audio.h"
}
#include "../port_runtime_config.h"
#include "../port_gpu_renderer.h"
#include "../port_ppu.h"

#include <android/log.h>
#include <jni.h>
#include <SDL3/SDL.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

extern "C" {
int Port_QuickSave_SaveSlot(int slot);
int Port_QuickSave_LoadSlot(int slot);
int Port_Save_Flush(void);
void Port_PPU_RefreshAspect(void);
}

namespace {

constexpr const char* kTag = "MinishHD2D_JNI";

/* Pending live HD-2D + runtime parameters pushed from Android UI thread. */
struct LiveMailbox {
    std::mutex mu;
    bool configDirty = false;
    bool resetDefaultsRequested = false;
    bool widescreenDirty = false;
    int widescreenMode = 0; /* 0 = 16:9, 1 = Fullscreen (21:9), 2 = GBA 3:2 */
    bool volumeDirty = false;
    float masterVolume = 1.0f;

    bool displayFilterDirty = false;
    bool portraitModeDirty = false;
    int portraitLayoutMode = 0;    /* 0 = Native Expanded Full-Screen, 1 = Classic Top */
    bool worldCycleDirty = false;
    bool windEnabled = true;
    int windIntensity = 1;
    bool dayNightEnabled = true;
    int dayNightMode = 0;
    float dayNightHour = 10.5f;
    bool dayNightHourForced = false;
    bool advGfxDirty = false;
    int internalScale = 0;
    bool shadowsEnabled = true;
    int shadowQuality = 1;
    bool contactAoEnabled = true;
    bool lightingEnabled = true;
    bool bloomEnabled = true;
    float normalStrengthObj = 0.28f;
    float waterIntensity = 1.00f;
    float vignetteIntensity = 0.85f;
    int particleLimit = -1;
    bool interiorRemasterEnabled = true;
    float interiorDarkness = 0.62f;
    float interiorLightStrength = 1.00f;
    float cameraZoom = 1.00f;
    int targetFps = -1;            /* -1 = Display/Auto, 0 = Unlimited, 30/60/90/120/144 */
    bool vsyncEnabled = true;
    bool gbaColorCorrection = true;
    bool screenFilterEnabled = false;
    int screenFilterPreset = 0;    /* 0..6 */
    float screenFilterIntensity = 0.85f;
    float screenFilterScanlines = 0.50f;
    float screenFilterCurvature = 0.10f;
    float screenFilterLcdGrid = 0.55f;
    float screenFilterSharpness = 1.00f;

    Hd2dConfig staged{};
    bool stagedInit = false;

    int pendingSaveSlot = 0; /* 1..3 */
    int pendingLoadSlot = 0; /* 1..3 */
    bool saveFlushRequested = false;

    std::string dataDir;
    std::string romPath;
    bool translatedRom = false;
};

LiveMailbox sMail;

std::atomic<uint32_t> sTouchMask{ 0u };
std::atomic<uint32_t> sTouchLatchMask{ 0u };
std::atomic<bool> sPaused{ false };
std::atomic<bool> sOverlayOpen{ false };
std::atomic<bool> sExitRequested{ false };
std::atomic<bool> sGamepadActive{ false };
std::atomic<bool> sInMenu{ true };
std::atomic<int> sOverlayChordSeq{ 0 };
std::atomic<int> sTouchFastForwardMul{ 1 };
std::atomic<int> sPadFastForwardMul{ 1 };
std::atomic<int> sDisplayRefreshHz{ 60 };
std::atomic<bool> sPortraitViewport{ false };
std::atomic<int> sHotkeyToastSeq{ 0 };
std::atomic<int> sHotkeyToastCode{ 0 }; /* 1=saved, 2=loaded, 3=hd2d_toggled */

/* Customizable physical gamepad hotkey bindings (pushed from Compose Controls tab).
 * Button IDs: 0=None, 1=R2, 2=L2, 3=R3, 4=L3, 5=X, 6=Y, 7=Select+R1, 8=Select+L1, 9=L3+R3. */
struct HotkeyBindings {
    std::mutex mu;
    int ffButton = 1;           /* R2 */
    int ffMultiplier = 2;       /* 2x or 3x */
    bool ffHoldMode = false;    /* false = toggle, true = hold */
    int saveButton = 7;         /* Select + R1 */
    int loadButton = 8;         /* Select + L1 */
    int overlayButton = 9;      /* L3 + R3 */
    int toggleHd2dButton = 2;   /* L2 */
    int activeSlot = 1;         /* 1..3 */
};
HotkeyBindings sHotkeys;

struct PadHeldState {
    bool l2 = false, r2 = false;
    bool l3 = false, r3 = false;
    bool x = false, y = false;
    bool sel = false, l1 = false, r1 = false;
};
PadHeldState sPadHeld;

bool EvalHotkeyActive(int binding, const PadHeldState& st) {
    switch (binding) {
        case 1: return st.r2;
        case 2: return st.l2;
        case 3: return st.r3;
        case 4: return st.l3;
        case 5: return st.x;
        case 6: return st.y;
        case 7: return st.sel && st.r1;
        case 8: return st.sel && st.l1;
        case 9: return st.l3 && st.r3;
        default: return false;
    }
}

/* Live telemetry snapshot (written on render thread, read from Compose UI). */
struct TelemetrySnapshot {
    std::mutex mu;
    float fps = 60.0f;
    float frametimeMs = 16.6f;
    int biome = 0;
    int renderMode = 0;
    std::string gpuName = "Vulkan 1.1";
    std::string hdrFmt = "RGBA16F";
};

TelemetrySnapshot sTel;

void EnsureStagedLocked(void) {
    if (!sMail.stagedInit) {
        /* Pure in-memory defaults — NEVER call Hd2d_Config_Get()/SDL_GetPrefPath
         * from Java UI thread before SDLActivity.onCreate() initializes SDL JNI. */
        Hd2d_Config_SetDefaults(&sMail.staged);
        sMail.stagedInit = true;
    }
}

void ApplyWidescreenMode(int mode) {
    if (mode == 2) {
        /* Original GBA 3:2 (240x160 1:1) */
        Port_Config_SetWidescreenEnabled(false);
        Port_Config_SetAspectMode(PORT_ASPECT_NATIVE_3_2);
    } else if (mode == 1) {
        /* Ultrawide native 20:9 / 21:9 stretch-free (reveals extra world width, pillarboxes small rooms) */
        Port_Config_SetWidescreenEnabled(true);
        Port_Config_SetAspectMode(PORT_ASPECT_ULTRAWIDE_21_9);
    } else if (mode == 3) {
        /* Explicit Stretch to full screen */
        Port_Config_SetWidescreenEnabled(true);
        Port_Config_SetAspectMode(PORT_ASPECT_SUPER_ULTRAWIDE_32_9);
    } else {
        /* 16:9 Widescreen default */
        Port_Config_SetWidescreenEnabled(true);
        Port_Config_SetAspectMode(PORT_ASPECT_WIDESCREEN_16_9);
    }
}

} // namespace

extern "C" void Port_Android_ApplyPendingCommands(void) {
    int saveSlot = 0;
    int loadSlot = 0;
    bool flushSave = false;
    bool resetDef = false;
    bool cfgDirty = false;
    bool wsDirty = false;
    int wsMode = 0;
    bool volDirty = false;
    float vol = 1.0f;
    bool dfDirty = false;
    bool pmDirty = false;
    int pmMode = 0;
    bool wcDirty = false;
    bool wcWindEn = true;
    int wcWindInt = 1;
    bool wcDnEn = true;
    int wcDnMode = 0;
    float wcDnHour = 10.5f;
    bool wcDnHourForced = false;
    bool advDirty = false;
    int advScale = 0, advShadowQ = 1, advPartLim = -1;
    bool advShEn = true, advAoEn = true, advLightEn = true, advBloomEn = true, advIntEn = true;
    float advNormObj = 0.28f, advWaterInt = 1.0f, advVig = 0.85f, advIntDark = 0.62f, advIntLight = 1.0f,
          advCamZoom = 1.0f;
    int dfTargetFps = -1;
    bool dfVsync = true;
    bool dfGbaCc = true;
    bool dfSfEn = false;
    int dfSfPreset = 0;
    float dfSfInt = 0.85f, dfSfScan = 0.50f, dfSfCurv = 0.10f, dfSfGrid = 0.55f, dfSfSharp = 1.00f;
    Hd2dConfig nextCfg{};

    {
        std::lock_guard<std::mutex> lk(sMail.mu);
        if (sMail.resetDefaultsRequested) {
            resetDef = true;
            sMail.resetDefaultsRequested = false;
            sMail.configDirty = false;
        } else if (sMail.configDirty) {
            cfgDirty = true;
            nextCfg = sMail.staged;
            sMail.configDirty = false;
        }
        if (sMail.widescreenDirty) {
            wsDirty = true;
            wsMode = sMail.widescreenMode;
            sMail.widescreenDirty = false;
        }
        if (sMail.volumeDirty) {
            volDirty = true;
            vol = sMail.masterVolume;
            sMail.volumeDirty = false;
        }
        if (sMail.displayFilterDirty) {
            dfDirty = true;
            dfTargetFps = sMail.targetFps;
            dfVsync = sMail.vsyncEnabled;
            dfGbaCc = sMail.gbaColorCorrection;
            dfSfEn = sMail.screenFilterEnabled;
            dfSfPreset = sMail.screenFilterPreset;
            dfSfInt = sMail.screenFilterIntensity;
            dfSfScan = sMail.screenFilterScanlines;
            dfSfCurv = sMail.screenFilterCurvature;
            dfSfGrid = sMail.screenFilterLcdGrid;
            dfSfSharp = sMail.screenFilterSharpness;
            sMail.displayFilterDirty = false;
        }
        if (sMail.portraitModeDirty) {
            pmDirty = true;
            pmMode = sMail.portraitLayoutMode;
            sMail.portraitModeDirty = false;
        }
        if (sMail.worldCycleDirty) {
            wcDirty = true;
            wcWindEn = sMail.windEnabled;
            wcWindInt = sMail.windIntensity;
            wcDnEn = sMail.dayNightEnabled;
            wcDnMode = sMail.dayNightMode;
            wcDnHour = sMail.dayNightHour;
            wcDnHourForced = sMail.dayNightHourForced;
            sMail.worldCycleDirty = false;
            sMail.dayNightHourForced = false;
        }
        if (sMail.advGfxDirty) {
            advDirty = true;
            advScale = sMail.internalScale;
            advShEn = sMail.shadowsEnabled;
            advShadowQ = sMail.shadowQuality;
            advAoEn = sMail.contactAoEnabled;
            advLightEn = sMail.lightingEnabled;
            advBloomEn = sMail.bloomEnabled;
            advNormObj = sMail.normalStrengthObj;
            advWaterInt = sMail.waterIntensity;
            advVig = sMail.vignetteIntensity;
            advPartLim = sMail.particleLimit;
            advIntEn = sMail.interiorRemasterEnabled;
            advIntDark = sMail.interiorDarkness;
            advIntLight = sMail.interiorLightStrength;
            advCamZoom = sMail.cameraZoom;
            sMail.advGfxDirty = false;
        }
        saveSlot = sMail.pendingSaveSlot;
        sMail.pendingSaveSlot = 0;
        loadSlot = sMail.pendingLoadSlot;
        sMail.pendingLoadSlot = 0;
        flushSave = sMail.saveFlushRequested;
        sMail.saveFlushRequested = false;
    }

    bool needConfigSave = false;
    if (resetDef) {
        Hd2d_Config_ResetDefaults();
        Hd2dConfig* live = Hd2d_Config_GetMutable();
        live->enabled = true;
        needConfigSave = true;
        std::lock_guard<std::mutex> lk(sMail.mu);
        sMail.staged = *live;
        sMail.stagedInit = true;
        Hd2d_World_ResetSmoothing();
        Hd2d_Particles_Reset();
    } else if (cfgDirty) {
        Hd2dConfig* live = Hd2d_Config_GetMutable();
        *live = nextCfg;
        live->enabled = (live->render_mode != HD2D_MODE_ORIGINAL);
        needConfigSave = true;
    }

    if (pmDirty) {
        Hd2dConfig* live = Hd2d_Config_GetMutable();
        live->portrait_layout_mode = (pmMode == 1) ? 1 : 0;
        needConfigSave = true;
    }
    if (wcDirty) {
        Hd2dConfig* live = Hd2d_Config_GetMutable();
        live->wind_enabled = wcWindEn;
        live->wind_intensity = (wcWindInt < 0) ? 0 : (wcWindInt > 2 ? 2 : wcWindInt);
        live->day_night_enabled = wcDnEn;
        live->day_night_mode = (wcDnMode < 0) ? 0 : (wcDnMode > 4 ? 4 : wcDnMode);
        if (wcDnHourForced || live->day_night_mode == 4) {
            live->day_night_hour = wcDnHour;
            Hd2d_World_SetHour(wcDnHour);
        }
        needConfigSave = true;
    }
    if (advDirty) {
        Hd2dConfig* live = Hd2d_Config_GetMutable();
        live->preset = (advShadowQ < 0) ? 0 : (advShadowQ > 2 ? 2 : advShadowQ);
        if (!advShEn) {
            live->diorama_shadow_strength = 0.0f;
            live->shadow_strength = 0.0f;
        }
        if (!advAoEn) {
            live->contact_ao_strength = 0.0f;
        }
        live->lighting_enabled = advLightEn;
        if (!advLightEn) {
            live->dynamic_light_intensity = 0.0f;
        }
        live->bloom_enabled = advBloomEn;
        if (!advBloomEn) {
            live->diorama_sun_bloom = 0.0f;
            live->bloom_intensity = 0.0f;
        }
        live->normal_strength_obj = advNormObj;
        live->water_intensity = advWaterInt;
        live->vignette_intensity = advVig;
        live->particle_limit = advPartLim;
        if (advPartLim == 0) {
            live->particles_enabled = false;
        }
        live->interior_remaster_enabled = advIntEn;
        live->interior_darkness = advIntDark;
        live->interior_light_strength = advIntLight;
        live->diorama_zoom = std::clamp(advCamZoom, 0.70f, 1.55f);
        live->internal_scale_override = (advScale >= 1 && advScale <= 4) ? advScale : 0;
        Port_Config_SetInternalScale((u8)((advScale >= 1 && advScale <= 4) ? advScale : 1));
        needConfigSave = true;
    }
    if (wsDirty) {
        extern void Port_Widescreen_UpdateShadows(void);
        ApplyWidescreenMode(wsMode);
        Port_Widescreen_UpdateShadows();
    }
    if (volDirty) {
        Port_Config_SetMasterVolume(vol);
        Port_Audio_SetMasterVolume(vol);
    }
    if (dfDirty) {
        const int dispHz = std::max(30, sDisplayRefreshHz.load(std::memory_order_relaxed));
        uint32_t resolvedFps = 60u;
        if (dfTargetFps < 0) {
            resolvedFps = (uint32_t)dispHz; /* Auto = match real display refresh (90/120/144 Hz!) */
        } else if (dfTargetFps == 0) {
            resolvedFps = 0u; /* Unlimited */
        } else {
            resolvedFps = (uint32_t)dfTargetFps;
        }
        Port_Config_SetDecoupleRender(true);
        Port_Config_SetTargetFps(resolvedFps);
        Port_Config_SetVSync(dfVsync);
        /* Force VSync OFF when Unlimited or target exceeds panel refresh so frame pacer runs free */
        const bool effVsync = dfVsync && (resolvedFps != 0u) && (resolvedFps <= (uint32_t)dispHz);
        Port_PPU_SetVSync(effVsync);
        Port_Config_SetColorCorrection(dfGbaCc);

        Hd2dConfig* live = Hd2d_Config_GetMutable();
        live->screen_filter_enabled = dfSfEn;
        live->screen_filter_preset = dfSfPreset;
        live->screen_filter_intensity = dfSfInt;
        live->screen_filter_scanlines = dfSfScan;
        live->screen_filter_curvature = dfSfCurv;
        live->screen_filter_lcd_grid = dfSfGrid;
        live->screen_filter_sharpness = dfSfSharp;
        Port_GPU_SetTextureScaleMode((dfSfSharp >= 0.5f) ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);

        PortGpuFilter gpuF = PORT_GPU_FILTER_NONE;
        if (dfSfEn) {
            switch (dfSfPreset) {
                case 1: gpuF = PORT_GPU_FILTER_LCD_GRID; break;
                case 2: gpuF = PORT_GPU_FILTER_HANDHELD; break;
                case 3: gpuF = PORT_GPU_FILTER_SCANLINE; break;
                case 4: gpuF = PORT_GPU_FILTER_CRT_COMPOSITE; break;
                case 5: gpuF = PORT_GPU_FILTER_CRT_RF; break;
                case 6: gpuF = PORT_GPU_FILTER_VIGNETTE; break;
                default: gpuF = PORT_GPU_FILTER_NONE; break;
            }
        }
        Port_GPU_SetFilter(gpuF);
        needConfigSave = true;
    }
    if (needConfigSave) {
        Hd2d_Config_Save();
    }
    if (saveSlot >= 1 && saveSlot <= 4) {
        int ok = Port_QuickSave_SaveSlot(saveSlot);
        __android_log_print(ANDROID_LOG_INFO, kTag, "SaveState slot %d -> %s", saveSlot, ok ? "OK" : "FAIL");
    }
    if (loadSlot >= 1 && loadSlot <= 4) {
        int ok = Port_QuickSave_LoadSlot(loadSlot);
        __android_log_print(ANDROID_LOG_INFO, kTag, "LoadState slot %d -> %s", loadSlot, ok ? "OK" : "FAIL");
    }
    if (flushSave) {
        Port_Save_Flush();
    }
}

extern "C" uint16_t Port_Android_GetTouchMask(void) {
    const uint32_t held = sTouchMask.load(std::memory_order_relaxed);
    const uint32_t latched = sTouchLatchMask.exchange(0u, std::memory_order_acq_rel);
    return (uint16_t)((held | latched) & 0x03FFu);
}

extern "C" void Port_Android_NotifyGamepadActivity(bool connected) {
    sGamepadActive.store(connected, std::memory_order_relaxed);
}

extern "C" void Port_Android_NotifyOverlayToggleChord(void) {
    sOverlayChordSeq.fetch_add(1, std::memory_order_relaxed);
}

extern "C" bool Port_Android_IsPaused(void) {
    return sPaused.load(std::memory_order_relaxed);
}

extern "C" bool Port_Android_IsOverlayOpen(void) {
    return sOverlayOpen.load(std::memory_order_relaxed);
}

extern "C" bool Port_Android_ConsumeExitRequested(void) {
    return sExitRequested.exchange(false, std::memory_order_acq_rel);
}

extern "C" void Port_Android_UpdateTelemetry(float fps, float frametime_ms, int biome, int render_mode,
                                             const char* gpu_name, const char* hdr_fmt_name) {
    std::lock_guard<std::mutex> lk(sTel.mu);
    sTel.fps = fps;
    sTel.frametimeMs = frametime_ms;
    sTel.biome = biome;
    sTel.renderMode = render_mode;
    if (gpu_name && gpu_name[0]) sTel.gpuName = gpu_name;
    if (hdr_fmt_name && hdr_fmt_name[0]) sTel.hdrFmt = hdr_fmt_name;
}

extern "C" void Port_Android_SetInMenu(bool in_menu) {
    sInMenu.store(in_menu, std::memory_order_relaxed);
}

extern "C" int Port_Android_GetFastForwardMultiplier(void) {
    const int t = sTouchFastForwardMul.load(std::memory_order_relaxed);
    const int p = sPadFastForwardMul.load(std::memory_order_relaxed);
    return (t > p) ? t : p;
}

extern "C" int Port_Android_GetDisplayRefreshHz(void) {
    return sDisplayRefreshHz.load(std::memory_order_relaxed);
}

extern "C" void Port_Android_HandleGamepadEvent(const union SDL_Event* ev) {
    if (!ev) return;
    const PadHeldState prev = sPadHeld;

    if (ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || ev->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        const bool down = (ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        switch (ev->gbutton.button) {
            case SDL_GAMEPAD_BUTTON_LEFT_STICK:     sPadHeld.l3 = down; break;
            case SDL_GAMEPAD_BUTTON_RIGHT_STICK:    sPadHeld.r3 = down; break;
            case SDL_GAMEPAD_BUTTON_WEST:           sPadHeld.x = down; break;
            case SDL_GAMEPAD_BUTTON_NORTH:          sPadHeld.y = down; break;
            case SDL_GAMEPAD_BUTTON_BACK:           sPadHeld.sel = down; break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:  sPadHeld.l1 = down; break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: sPadHeld.r1 = down; break;
            default: break;
        }
    } else if (ev->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        const bool trig = (ev->gaxis.value > 16000);
        if (ev->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
            sPadHeld.l2 = trig;
        } else if (ev->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
            sPadHeld.r2 = trig;
        } else {
            return;
        }
    } else {
        return;
    }

    int ffBtn, ffMul, saveBtn, loadBtn, ovlBtn, hd2dBtn, slot;
    bool ffHold;
    {
        std::lock_guard<std::mutex> lk(sHotkeys.mu);
        ffBtn = sHotkeys.ffButton;
        ffMul = sHotkeys.ffMultiplier;
        ffHold = sHotkeys.ffHoldMode;
        saveBtn = sHotkeys.saveButton;
        loadBtn = sHotkeys.loadButton;
        ovlBtn = sHotkeys.overlayButton;
        hd2dBtn = sHotkeys.toggleHd2dButton;
        slot = sHotkeys.activeSlot;
    }

    const bool ovlOpen = sOverlayOpen.load(std::memory_order_relaxed);

    /* Always support configured overlay chord (default L3+R3) AND secondary Select+L1
     * whenever Select+L1 is not explicitly bound to another action. */
    const bool secondarySelL1Allowed = (ovlBtn != 8 && saveBtn != 8 && loadBtn != 8 && ffBtn != 8 && hd2dBtn != 8);
    const bool ovlChordNow = EvalHotkeyActive(ovlBtn, sPadHeld) || (secondarySelL1Allowed && EvalHotkeyActive(8, sPadHeld));
    const bool ovlChordWas = EvalHotkeyActive(ovlBtn, prev) || (secondarySelL1Allowed && EvalHotkeyActive(8, prev));
    if (ovlChordNow && !ovlChordWas) {
        Port_Android_NotifyOverlayToggleChord();
    }

    if (ovlOpen) {
        return; /* Do not fire gameplay hotkeys while navigating the Side Overlay */
    }

    const bool ffNow = EvalHotkeyActive(ffBtn, sPadHeld);
    const bool ffWas = EvalHotkeyActive(ffBtn, prev);
    if (ffHold) {
        sPadFastForwardMul.store(ffNow ? ffMul : 1, std::memory_order_relaxed);
    } else if (ffNow && !ffWas) {
        const int cur = sPadFastForwardMul.load(std::memory_order_relaxed);
        sPadFastForwardMul.store((cur > 1) ? 1 : ffMul, std::memory_order_relaxed);
    }

    if (EvalHotkeyActive(saveBtn, sPadHeld) && !EvalHotkeyActive(saveBtn, prev)) {
        std::lock_guard<std::mutex> lk(sMail.mu);
        sMail.pendingSaveSlot = slot;
        sHotkeyToastCode.store(1, std::memory_order_relaxed);
        sHotkeyToastSeq.fetch_add(1, std::memory_order_relaxed);
    }
    if (EvalHotkeyActive(loadBtn, sPadHeld) && !EvalHotkeyActive(loadBtn, prev)) {
        std::lock_guard<std::mutex> lk(sMail.mu);
        sMail.pendingLoadSlot = slot;
        sHotkeyToastCode.store(2, std::memory_order_relaxed);
        sHotkeyToastSeq.fetch_add(1, std::memory_order_relaxed);
    }
    if (EvalHotkeyActive(hd2dBtn, sPadHeld) && !EvalHotkeyActive(hd2dBtn, prev)) {
        extern void Port_HD2D_Toggle(void);
        Port_HD2D_Toggle();
        sHotkeyToastCode.store(3, std::memory_order_relaxed);
        sHotkeyToastSeq.fetch_add(1, std::memory_order_relaxed);
    }
}

extern "C" const char* Port_Android_GetDataDir(void) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    return sMail.dataDir.empty() ? nullptr : sMail.dataDir.c_str();
}

extern "C" void Port_Android_SetPortraitViewport(bool is_portrait) {
    sPortraitViewport.store(is_portrait, std::memory_order_relaxed);
}

extern "C" bool Port_Android_IsPortraitViewport(void) {
    return sPortraitViewport.load(std::memory_order_relaxed);
}

/* =========================================================================
 * JNI Exports for dev.picori.tmc.NativeBridge
 * ========================================================================= */

extern "C" {

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeConfigureLaunch(JNIEnv* env, jclass, jstring jDataDir,
                                                                              jstring jRomPath,
                                                                              jboolean jIsTranslated,
                                                                              jstring jGameLanguage) {
    const char* dataDir = jDataDir ? env->GetStringUTFChars(jDataDir, nullptr) : nullptr;
    const char* romPath = jRomPath ? env->GetStringUTFChars(jRomPath, nullptr) : nullptr;
    const char* gameLang = jGameLanguage ? env->GetStringUTFChars(jGameLanguage, nullptr) : nullptr;
    {
        std::lock_guard<std::mutex> lk(sMail.mu);
        sMail.dataDir = dataDir ? dataDir : "";
        sMail.romPath = romPath ? romPath : "";
        sMail.translatedRom = (jIsTranslated == JNI_TRUE);
    }
    if (dataDir && dataDir[0]) setenv("TMC_ANDROID_DATA_DIR", dataDir, 1);
    if (romPath && romPath[0]) setenv("TMC_BASEROM", romPath, 1);
    setenv("TMC_TRANSLATED_ROM", jIsTranslated == JNI_TRUE ? "1" : "0", 1);
    setenv("TMC_GAME_LANGUAGE", (gameLang && gameLang[0]) ? gameLang : "original", 1);
    setenv("TMC_AUTOPLAY", "1", 1);

    __android_log_print(ANDROID_LOG_INFO, kTag, "Launch configured: dataDir=%s rom=%s translated=%d gameLang=%s",
                        dataDir ? dataDir : "(null)", romPath ? romPath : "(null)",
                        jIsTranslated == JNI_TRUE ? 1 : 0, (gameLang && gameLang[0]) ? gameLang : "original");

    if (dataDir) env->ReleaseStringUTFChars(jDataDir, dataDir);
    if (romPath) env->ReleaseStringUTFChars(jRomPath, romPath);
    if (gameLang) env->ReleaseStringUTFChars(jGameLanguage, gameLang);
}

/* Push ALL HD-2D & Diorama Mirage sliders/toggles atomically in one JNI call. */
JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeApplyAllSettings(
    JNIEnv*, jclass,
    jint renderMode, jint qualityPreset,
    jboolean splitEnabled, jfloat splitDivider,
    jfloat cameraPitch, jfloat cameraFov,
    jboolean tiltShiftEnabled, jfloat tiltShiftStrength, jfloat focusBandWidth,
    jfloat shadowStrength, jfloat shadowSoftness, jfloat sunAzimuthDeg, jfloat sunElevationDeg,
    jfloat mirageHeightScale, jfloat contactAoStrength,
    jfloat sunBloomIntensity, jfloat daylightGradingStrength, jfloat ambientIntensity, jfloat dynamicLightIntensity,
    jfloat cloudShadowStrength, jfloat cloudDriftSpeed, jfloat sunRaysIntensity, jfloat lowFogIntensity,
    jboolean waterEffectEnabled, jboolean particlesEnabled, jfloat microTextureStrength, jfloat normalStrength,
    jint widescreenMode, jfloat audioMasterVolume) {

    std::lock_guard<std::mutex> lk(sMail.mu);
    EnsureStagedLocked();
    Hd2dConfig& c = sMail.staged;

    c.render_mode = (int)renderMode;
    c.enabled = (renderMode != HD2D_MODE_ORIGINAL);
    c.preset = (int)qualityPreset;
    c.split_screen = (splitEnabled == JNI_TRUE);
    c.split_pos = splitDivider;

    c.diorama_pitch_deg = cameraPitch;
    c.diorama_fov_deg = cameraFov;
    c.diorama_dof_enabled = (tiltShiftEnabled == JNI_TRUE);
    c.tilt_shift_enabled = (tiltShiftEnabled == JNI_TRUE);
    c.diorama_dof_strength = tiltShiftStrength;
    c.diorama_focus_band = focusBandWidth;

    c.diorama_shadow_strength = shadowStrength;
    c.shadow_strength = shadowStrength;
    c.diorama_shadow_softness = shadowSoftness;
    c.diorama_sun_azimuth = sunAzimuthDeg;
    c.diorama_sun_elevation = sunElevationDeg;
    c.diorama_height_scale = mirageHeightScale;
    c.contact_ao_strength = contactAoStrength;

    c.diorama_sun_bloom = sunBloomIntensity;
    c.bloom_intensity = sunBloomIntensity;
    c.bloom_enabled = (sunBloomIntensity > 0.005f);
    c.color_grading = daylightGradingStrength;
    c.ambient_intensity = ambientIntensity;
    c.dynamic_light_intensity = dynamicLightIntensity;

    c.cloud_shadow_strength = cloudShadowStrength;
    c.cloud_drift_speed = cloudDriftSpeed;
    c.sun_rays_overworld = sunRaysIntensity;
    c.god_rays_intensity = sunRaysIntensity * 3.0f;
    c.fog_intensity = lowFogIntensity;
    c.atmosphere_enabled = (cloudShadowStrength > 0.005f || sunRaysIntensity > 0.005f || lowFogIntensity > 0.005f);

    c.water_shader_enabled = (waterEffectEnabled == JNI_TRUE);
    c.particles_enabled = (particlesEnabled == JNI_TRUE);
    c.micro_texture_strength = microTextureStrength;
    c.normal_strength_bg = normalStrength;
    c.surface_renewal_enabled = (microTextureStrength > 0.005f || contactAoStrength > 0.005f || normalStrength > 0.005f ||
                                 c.normal_strength_obj > 0.005f);

    sMail.configDirty = true;
    sMail.widescreenMode = (int)widescreenMode;
    sMail.widescreenDirty = true;
    sMail.masterVolume = audioMasterVolume;
    sMail.volumeDirty = true;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeResetHd2dDefaults(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    sMail.resetDefaultsRequested = true;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetPortraitLayoutMode(JNIEnv*, jclass, jint mode) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    EnsureStagedLocked();
    const int clamped = (mode == 1) ? 1 : 0;
    sMail.staged.portrait_layout_mode = clamped;
    sMail.portraitLayoutMode = clamped;
    sMail.portraitModeDirty = true;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeApplyWorldCycleSettings(
    JNIEnv*, jclass, jboolean windEnabled, jint windIntensity, jboolean dayNightEnabled, jint dayNightMode,
    jfloat dayNightHour, jboolean forceHour) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    EnsureStagedLocked();
    sMail.windEnabled = (windEnabled == JNI_TRUE);
    sMail.windIntensity = (int)windIntensity;
    sMail.dayNightEnabled = (dayNightEnabled == JNI_TRUE);
    sMail.dayNightMode = (int)dayNightMode;
    sMail.dayNightHour = dayNightHour;
    if (forceHour == JNI_TRUE) {
        sMail.dayNightHourForced = true;
    }
    sMail.staged.wind_enabled = sMail.windEnabled;
    sMail.staged.wind_intensity = sMail.windIntensity;
    sMail.staged.day_night_enabled = sMail.dayNightEnabled;
    sMail.staged.day_night_mode = sMail.dayNightMode;
    if (forceHour == JNI_TRUE || sMail.dayNightMode == 4) {
        sMail.staged.day_night_hour = dayNightHour;
    }
    sMail.worldCycleDirty = true;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeApplyAdvancedGraphicsSettings(
    JNIEnv*, jclass,
    jint internalScale, jboolean shadowsEnabled, jint shadowQuality, jboolean contactAoEnabled,
    jboolean lightingEnabled, jboolean bloomEnabled, jfloat normalStrengthObj, jfloat waterIntensity,
    jfloat vignetteIntensity, jint particleLimit, jboolean interiorRemasterEnabled,
    jfloat interiorDarkness, jfloat interiorLightStrength, jfloat cameraZoom) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    EnsureStagedLocked();
    sMail.internalScale = (int)internalScale;
    sMail.shadowsEnabled = (shadowsEnabled == JNI_TRUE);
    sMail.shadowQuality = (int)shadowQuality;
    sMail.contactAoEnabled = (contactAoEnabled == JNI_TRUE);
    sMail.lightingEnabled = (lightingEnabled == JNI_TRUE);
    sMail.bloomEnabled = (bloomEnabled == JNI_TRUE);
    sMail.normalStrengthObj = normalStrengthObj;
    sMail.waterIntensity = waterIntensity;
    sMail.vignetteIntensity = vignetteIntensity;
    sMail.particleLimit = (int)particleLimit;
    sMail.interiorRemasterEnabled = (interiorRemasterEnabled == JNI_TRUE);
    sMail.interiorDarkness = interiorDarkness;
    sMail.interiorLightStrength = interiorLightStrength;
    sMail.cameraZoom = cameraZoom;

    Hd2dConfig& c = sMail.staged;
    c.preset = (sMail.shadowQuality < 0) ? 0 : (sMail.shadowQuality > 2 ? 2 : sMail.shadowQuality);
    if (!sMail.shadowsEnabled) {
        c.diorama_shadow_strength = 0.0f;
        c.shadow_strength = 0.0f;
    }
    if (!sMail.contactAoEnabled) {
        c.contact_ao_strength = 0.0f;
    }
    c.lighting_enabled = sMail.lightingEnabled;
    if (!sMail.lightingEnabled) {
        c.dynamic_light_intensity = 0.0f;
    }
    c.bloom_enabled = sMail.bloomEnabled;
    if (!sMail.bloomEnabled) {
        c.diorama_sun_bloom = 0.0f;
        c.bloom_intensity = 0.0f;
    }
    c.normal_strength_obj = normalStrengthObj;
    c.water_intensity = waterIntensity;
    c.vignette_intensity = vignetteIntensity;
    c.particle_limit = (int)particleLimit;
    if (c.particle_limit == 0) {
        c.particles_enabled = false;
    }
    c.interior_remaster_enabled = sMail.interiorRemasterEnabled;
    c.interior_darkness = interiorDarkness;
    c.interior_light_strength = interiorLightStrength;
    c.diorama_zoom = std::clamp(cameraZoom, 0.70f, 1.55f);
    sMail.advGfxDirty = true;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetDisplayRefreshHz(JNIEnv*, jclass, jint hz) {
    if (hz >= 30 && hz <= 360) {
        const int prev = sDisplayRefreshHz.exchange((int)hz, std::memory_order_relaxed);
        if (prev != (int)hz) {
            std::lock_guard<std::mutex> lk(sMail.mu);
            sMail.displayFilterDirty = true;
        }
    }
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeApplyDisplayAndFilterSettings(
    JNIEnv*, jclass,
    jint targetFps, jboolean vsyncEnabled, jboolean gbaColorCorrection,
    jboolean screenFilterEnabled, jint screenFilterPreset,
    jfloat intensity, jfloat scanlines, jfloat curvature, jfloat lcdGrid, jfloat sharpness) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    sMail.targetFps = (int)targetFps;
    sMail.vsyncEnabled = (vsyncEnabled == JNI_TRUE);
    sMail.gbaColorCorrection = (gbaColorCorrection == JNI_TRUE);
    sMail.screenFilterEnabled = (screenFilterEnabled == JNI_TRUE);
    sMail.screenFilterPreset = (int)screenFilterPreset;
    sMail.screenFilterIntensity = intensity;
    sMail.screenFilterScanlines = scanlines;
    sMail.screenFilterCurvature = curvature;
    sMail.screenFilterLcdGrid = lcdGrid;
    sMail.screenFilterSharpness = sharpness;
    sMail.displayFilterDirty = true;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetTouchMask(JNIEnv*, jclass, jint mask) {
    const uint32_t next = (uint32_t)(mask & 0x03FF);
    const uint32_t prev = sTouchMask.exchange(next, std::memory_order_relaxed);
    const uint32_t rising = next & ~prev;
    if (rising != 0u) {
        sTouchLatchMask.fetch_or(rising, std::memory_order_release);
    }
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeClearTouchState(JNIEnv*, jclass) {
    sTouchMask.store(0u, std::memory_order_relaxed);
    sTouchLatchMask.store(0u, std::memory_order_release);
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetTouchButtonState(JNIEnv*, jclass, jint bitIndex,
                                                                                  jboolean pressed) {
    if (bitIndex < 0 || bitIndex > 9) return;
    const uint32_t bit = 1u << (unsigned)bitIndex;
    if (pressed == JNI_TRUE) {
        sTouchMask.fetch_or(bit, std::memory_order_relaxed);
        sTouchLatchMask.fetch_or(bit, std::memory_order_release);
    } else {
        sTouchMask.fetch_and(~bit, std::memory_order_relaxed);
    }
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSaveState(JNIEnv*, jclass, jint slot) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    sMail.pendingSaveSlot = (int)slot;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeLoadState(JNIEnv*, jclass, jint slot) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    sMail.pendingLoadSlot = (int)slot;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeFlushSram(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    sMail.saveFlushRequested = true;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetPaused(JNIEnv*, jclass, jboolean paused) {
    sPaused.store(paused == JNI_TRUE, std::memory_order_relaxed);
    if (paused == JNI_TRUE) {
        sTouchMask.store(0u, std::memory_order_relaxed);
        sTouchLatchMask.store(0u, std::memory_order_release);
    }
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetOverlayOpen(JNIEnv*, jclass, jboolean open) {
    const bool isOpen = (open == JNI_TRUE);
    sOverlayOpen.store(isOpen, std::memory_order_release);
    sTouchMask.store(0u, std::memory_order_relaxed);
    sTouchLatchMask.store(0u, std::memory_order_release);
    if (!isOpen) {
        sPadHeld = PadHeldState{};
    }
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeRequestExitToLauncher(JNIEnv*, jclass) {
    sPaused.store(false, std::memory_order_relaxed);
    sOverlayOpen.store(false, std::memory_order_relaxed);
    sTouchMask.store(0u, std::memory_order_relaxed);
    sTouchLatchMask.store(0u, std::memory_order_release);
    sExitRequested.store(true, std::memory_order_release);
}

JNIEXPORT jboolean JNICALL Java_dev_picori_tmc_NativeBridge_nativeIsPhysicalGamepadActive(JNIEnv*, jclass) {
    return sGamepadActive.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetFastForward(JNIEnv*, jclass, jint multiplier) {
    const int clamped = (multiplier >= 3) ? 3 : (multiplier == 2 ? 2 : 1);
    sTouchFastForwardMul.store(clamped, std::memory_order_relaxed);
    if (clamped == 1) {
        sPadFastForwardMul.store(1, std::memory_order_relaxed);
    }
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetHotkeyBindings(
    JNIEnv*, jclass,
    jint ffButton, jint ffMultiplier, jboolean ffHoldMode,
    jint saveButton, jint loadButton, jint overlayButton, jint toggleHd2dButton, jint activeSlot) {
    std::lock_guard<std::mutex> lk(sHotkeys.mu);
    sHotkeys.ffButton = (int)ffButton;
    sHotkeys.ffMultiplier = (ffMultiplier >= 3) ? 3 : 2;
    sHotkeys.ffHoldMode = (ffHoldMode == JNI_TRUE);
    sHotkeys.saveButton = (int)saveButton;
    sHotkeys.loadButton = (int)loadButton;
    sHotkeys.overlayButton = (int)overlayButton;
    sHotkeys.toggleHd2dButton = (int)toggleHd2dButton;
    sHotkeys.activeSlot = (activeSlot >= 1 && activeSlot <= 3) ? (int)activeSlot : 1;
}

JNIEXPORT jint JNICALL Java_dev_picori_tmc_NativeBridge_nativeGetOverlayChordSeq(JNIEnv*, jclass) {
    return (jint)sOverlayChordSeq.load(std::memory_order_relaxed);
}

JNIEXPORT jstring JNICALL Java_dev_picori_tmc_NativeBridge_nativeGetTelemetryJson(JNIEnv* env, jclass) {
    float fps, ft;
    int biome, mode;
    std::string gpu, hdr;
    {
        std::lock_guard<std::mutex> lk(sTel.mu);
        fps = sTel.fps;
        ft = sTel.frametimeMs;
        biome = sTel.biome;
        mode = sTel.renderMode;
        gpu = sTel.gpuName;
        hdr = sTel.hdrFmt;
    }
    const bool pad = sGamepadActive.load(std::memory_order_relaxed);
    const bool inMenu = sInMenu.load(std::memory_order_relaxed);
    const int ffSpeed = Port_Android_GetFastForwardMultiplier();
    const int toastSeq = sHotkeyToastSeq.load(std::memory_order_relaxed);
    const int toastCode = sHotkeyToastCode.load(std::memory_order_relaxed);
    const float gameHour = Hd2d_World_GetHour();
    char buf[512];
    std::snprintf(buf, sizeof(buf),
                  "{\"fps\":%.1f,\"frametimeMs\":%.2f,\"biome\":%d,\"renderMode\":%d,\"gpu\":\"%s\",\"hdr\":\"%s\","
                  "\"gamepad\":%s,\"inMenu\":%s,\"ffSpeed\":%d,\"toastSeq\":%d,\"toastCode\":%d,\"gameHour\":%.2f}",
                  fps, ft, biome, mode, gpu.c_str(), hdr.c_str(), pad ? "true" : "false", inMenu ? "true" : "false",
                  ffSpeed, toastSeq, toastCode, gameHour);
    return env->NewStringUTF(buf);
}

} // extern "C"

#endif /* __ANDROID__ */
