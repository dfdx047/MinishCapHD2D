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

#include <android/log.h>
#include <jni.h>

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
std::atomic<bool> sPaused{ false };
std::atomic<bool> sExitRequested{ false };
std::atomic<bool> sGamepadActive{ false };
std::atomic<bool> sInMenu{ true };
std::atomic<int> sOverlayChordSeq{ 0 };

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
        /* Classic GBA 3:2 */
        Port_Config_SetWidescreenEnabled(false);
        Port_Config_SetAspectMode(PORT_ASPECT_NATIVE_3_2);
    } else if (mode == 1) {
        /* Fullscreen ultrawide stretch-free */
        Port_Config_SetWidescreenEnabled(true);
        Port_Config_SetAspectMode(PORT_ASPECT_ULTRAWIDE_21_9);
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
        saveSlot = sMail.pendingSaveSlot;
        sMail.pendingSaveSlot = 0;
        loadSlot = sMail.pendingLoadSlot;
        sMail.pendingLoadSlot = 0;
        flushSave = sMail.saveFlushRequested;
        sMail.saveFlushRequested = false;
    }

    if (resetDef) {
        Hd2d_Config_ResetDefaults();
        Hd2dConfig* live = Hd2d_Config_GetMutable();
        live->enabled = true;
        Hd2d_Config_Save();
        std::lock_guard<std::mutex> lk(sMail.mu);
        sMail.staged = *live;
        sMail.stagedInit = true;
        Hd2d_World_ResetSmoothing();
        Hd2d_Particles_Reset();
    } else if (cfgDirty) {
        Hd2dConfig* live = Hd2d_Config_GetMutable();
        *live = nextCfg;
        live->enabled = (live->render_mode != HD2D_MODE_ORIGINAL);
        Hd2d_Config_Save();
    }

    if (wsDirty) {
        ApplyWidescreenMode(wsMode);
    }
    if (volDirty) {
        Port_Config_SetMasterVolume(vol);
        Port_Audio_SetMasterVolume(vol);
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
    return (uint16_t)(sTouchMask.load(std::memory_order_relaxed) & 0x03FFu);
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

extern "C" const char* Port_Android_GetDataDir(void) {
    std::lock_guard<std::mutex> lk(sMail.mu);
    return sMail.dataDir.empty() ? nullptr : sMail.dataDir.c_str();
}

/* =========================================================================
 * JNI Exports for dev.picori.tmc.NativeBridge
 * ========================================================================= */

extern "C" {

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeConfigureLaunch(JNIEnv* env, jclass, jstring jDataDir,
                                                                              jstring jRomPath,
                                                                              jboolean jIsTranslated) {
    const char* dataDir = jDataDir ? env->GetStringUTFChars(jDataDir, nullptr) : nullptr;
    const char* romPath = jRomPath ? env->GetStringUTFChars(jRomPath, nullptr) : nullptr;
    {
        std::lock_guard<std::mutex> lk(sMail.mu);
        sMail.dataDir = dataDir ? dataDir : "";
        sMail.romPath = romPath ? romPath : "";
        sMail.translatedRom = (jIsTranslated == JNI_TRUE);
    }
    if (dataDir && dataDir[0]) setenv("TMC_ANDROID_DATA_DIR", dataDir, 1);
    if (romPath && romPath[0]) setenv("TMC_BASEROM", romPath, 1);
    setenv("TMC_TRANSLATED_ROM", jIsTranslated == JNI_TRUE ? "1" : "0", 1);
    setenv("TMC_AUTOPLAY", "1", 1);

    __android_log_print(ANDROID_LOG_INFO, kTag, "Launch configured: dataDir=%s rom=%s translated=%d",
                        dataDir ? dataDir : "(null)", romPath ? romPath : "(null)", jIsTranslated == JNI_TRUE ? 1 : 0);

    if (dataDir) env->ReleaseStringUTFChars(jDataDir, dataDir);
    if (romPath) env->ReleaseStringUTFChars(jRomPath, romPath);
}

/* Push ALL HD-2D & Diorama Mirage sliders/toggles atomically in one JNI call. */
JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeApplyAllSettings(
    JNIEnv*, jclass,
    jint renderMode, jint qualityPreset,
    jboolean splitEnabled, jfloat splitDivider,
    jfloat cameraPitch, jfloat cameraFov,
    jboolean tiltShiftEnabled, jfloat tiltShiftStrength, jfloat focusBandWidth,
    jfloat shadowStrength, jfloat shadowSoftness, jfloat mirageHeightScale, jfloat contactAoStrength,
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
    c.fog_intensity = lowFogIntensity;
    c.atmosphere_enabled = (cloudShadowStrength > 0.005f || sunRaysIntensity > 0.005f || lowFogIntensity > 0.005f);

    c.water_shader_enabled = (waterEffectEnabled == JNI_TRUE);
    c.particles_enabled = (particlesEnabled == JNI_TRUE);
    c.micro_texture_strength = microTextureStrength;
    c.normal_strength_bg = normalStrength;
    c.surface_renewal_enabled = (microTextureStrength > 0.005f || contactAoStrength > 0.005f || normalStrength > 0.005f);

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

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetTouchMask(JNIEnv*, jclass, jint mask) {
    sTouchMask.store((uint32_t)(mask & 0x03FF), std::memory_order_relaxed);
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeSetTouchButtonState(JNIEnv*, jclass, jint bitIndex,
                                                                                  jboolean pressed) {
    if (bitIndex < 0 || bitIndex > 9) return;
    const uint32_t bit = 1u << (unsigned)bitIndex;
    if (pressed == JNI_TRUE) {
        sTouchMask.fetch_or(bit, std::memory_order_relaxed);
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
}

JNIEXPORT void JNICALL Java_dev_picori_tmc_NativeBridge_nativeRequestExitToLauncher(JNIEnv*, jclass) {
    sPaused.store(false, std::memory_order_relaxed);
    sExitRequested.store(true, std::memory_order_release);
}

JNIEXPORT jboolean JNICALL Java_dev_picori_tmc_NativeBridge_nativeIsPhysicalGamepadActive(JNIEnv*, jclass) {
    return sGamepadActive.load(std::memory_order_relaxed) ? JNI_TRUE : JNI_FALSE;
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
    char buf[512];
    std::snprintf(buf, sizeof(buf),
                  "{\"fps\":%.1f,\"frametimeMs\":%.2f,\"biome\":%d,\"renderMode\":%d,\"gpu\":\"%s\",\"hdr\":\"%s\","
                  "\"gamepad\":%s,\"inMenu\":%s}",
                  fps, ft, biome, mode, gpu.c_str(), hdr.c_str(), pad ? "true" : "false", inMenu ? "true" : "false");
    return env->NewStringUTF(buf);
}

} // extern "C"

#endif /* __ANDROID__ */
