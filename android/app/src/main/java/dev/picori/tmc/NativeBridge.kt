// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc

import android.util.Log
import dev.picori.tmc.data.Hd2dSettings
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json

@Serializable
data class TelemetrySnapshot(
    val fps: Float = 60.0f,
    val frametimeMs: Float = 16.67f,
    val biome: Int = 0,
    val renderMode: Int = 0,
    val gpu: String = "Vulkan 1.1",
    val hdr: String = "RGBA16F",
    val gamepad: Boolean = false,
    val inMenu: Boolean = true,
    val ffSpeed: Int = 1,
    val toastSeq: Int = 0,
    val toastCode: Int = 0,
    val gameHour: Float = 10.5f
)

/**
 * Thread-safe JNI bridge to `port/android/hd2d_jni.cpp` inside `libmain.so`.
 * Kept intact by `proguard-rules.pro` under R8 release minification.
 */
object NativeBridge {
    private const val TAG = "MinishNativeBridge"

    // GBA KEYINPUT bit indices (0..9)
    const val GBA_BIT_A = 0
    const val GBA_BIT_B = 1
    const val GBA_BIT_SELECT = 2
    const val GBA_BIT_START = 3
    const val GBA_BIT_RIGHT = 4
    const val GBA_BIT_LEFT = 5
    const val GBA_BIT_UP = 6
    const val GBA_BIT_DOWN = 7
    const val GBA_BIT_R = 8
    const val GBA_BIT_L = 9

    const val GBA_MASK_A = 1 shl GBA_BIT_A
    const val GBA_MASK_B = 1 shl GBA_BIT_B
    const val GBA_MASK_SELECT = 1 shl GBA_BIT_SELECT
    const val GBA_MASK_START = 1 shl GBA_BIT_START
    const val GBA_MASK_RIGHT = 1 shl GBA_BIT_RIGHT
    const val GBA_MASK_LEFT = 1 shl GBA_BIT_LEFT
    const val GBA_MASK_UP = 1 shl GBA_BIT_UP
    const val GBA_MASK_DOWN = 1 shl GBA_BIT_DOWN
    const val GBA_MASK_R = 1 shl GBA_BIT_R
    const val GBA_MASK_L = 1 shl GBA_BIT_L

    // Physical gamepad hotkey button codes matching hd2d_jni.cpp
    const val HOTKEY_NONE = 0
    const val HOTKEY_R2 = 1
    const val HOTKEY_L2 = 2
    const val HOTKEY_R3 = 3
    const val HOTKEY_L3 = 4
    const val HOTKEY_X = 5
    const val HOTKEY_Y = 6
    const val HOTKEY_SELECT_R1 = 7
    const val HOTKEY_SELECT_L1 = 8
    const val HOTKEY_L3_R3 = 9

    private val json = Json { ignoreUnknownKeys = true; isLenient = true }

    @Volatile
    private var libraryLoaded: Boolean = false

    fun ensureLoaded(): Boolean {
        if (libraryLoaded) return true
        return try {
            System.loadLibrary("main")
            libraryLoaded = true
            true
        } catch (t: Throwable) {
            Log.e(TAG, "Failed to load libmain.so", t)
            false
        }
    }

    @JvmStatic
    external fun nativeConfigureLaunch(
        dataDir: String,
        romPath: String,
        isTranslated: Boolean,
        gameLanguage: String = Hd2dSettings.GAME_LANG_ORIGINAL
    )

    @JvmStatic
    external fun nativeApplyAllSettings(
        renderMode: Int,
        qualityPreset: Int,
        splitEnabled: Boolean,
        splitDivider: Float,
        cameraPitch: Float,
        cameraFov: Float,
        tiltShiftEnabled: Boolean,
        tiltShiftStrength: Float,
        focusBandWidth: Float,
        shadowStrength: Float,
        shadowSoftness: Float,
        sunAzimuthDeg: Float,
        sunElevationDeg: Float,
        mirageHeightScale: Float,
        contactAoStrength: Float,
        sunBloomIntensity: Float,
        daylightGradingStrength: Float,
        ambientIntensity: Float,
        dynamicLightIntensity: Float,
        cloudShadowStrength: Float,
        cloudDriftSpeed: Float,
        sunRaysIntensity: Float,
        lowFogIntensity: Float,
        waterEffectEnabled: Boolean,
        particlesEnabled: Boolean,
        microTextureStrength: Float,
        normalStrength: Float,
        widescreenMode: Int,
        audioMasterVolume: Float
    )

    @JvmStatic
    external fun nativeResetHd2dDefaults()

    @JvmStatic
    external fun nativeSetPortraitLayoutMode(mode: Int)

    @JvmStatic
    external fun nativeApplyWorldCycleSettings(
        windEnabled: Boolean,
        windIntensity: Int,
        dayNightEnabled: Boolean,
        dayNightMode: Int,
        dayNightHour: Float,
        forceHour: Boolean
    )

    @JvmStatic
    external fun nativeApplyAdvancedGraphicsSettings(
        internalScale: Int,
        shadowsEnabled: Boolean,
        shadowQuality: Int,
        contactAoEnabled: Boolean,
        lightingEnabled: Boolean,
        bloomEnabled: Boolean,
        normalStrengthObj: Float,
        waterIntensity: Float,
        vignetteIntensity: Float,
        particleLimit: Int,
        interiorRemasterEnabled: Boolean,
        interiorDarkness: Float,
        interiorLightStrength: Float,
        cameraZoom: Float
    )

    @JvmStatic
    external fun nativeSetDisplayRefreshHz(hz: Int)

    @JvmStatic
    external fun nativeApplyDisplayAndFilterSettings(
        targetFps: Int,
        vsyncEnabled: Boolean,
        gbaColorCorrection: Boolean,
        screenFilterEnabled: Boolean,
        screenFilterPreset: Int,
        intensity: Float,
        scanlines: Float,
        curvature: Float,
        lcdGrid: Float,
        sharpness: Float
    )

    @JvmStatic
    external fun nativeSetTouchMask(mask: Int)

    @JvmStatic
    external fun nativeClearTouchState()

    @JvmStatic
    external fun nativeSetTouchButtonState(bitIndex: Int, pressed: Boolean)

    @JvmStatic
    external fun nativeSaveState(slot: Int)

    @JvmStatic
    external fun nativeLoadState(slot: Int)

    @JvmStatic
    external fun nativeFlushSram()

    @JvmStatic
    external fun nativeSetPaused(paused: Boolean)

    @JvmStatic
    external fun nativeSetOverlayOpen(open: Boolean)

    @JvmStatic
    external fun nativeRequestExitToLauncher()

    @JvmStatic
    external fun nativeIsPhysicalGamepadActive(): Boolean

    @JvmStatic
    external fun nativeSetFastForward(multiplier: Int)

    @JvmStatic
    external fun nativeSetHotkeyBindings(
        ffButton: Int,
        ffMultiplier: Int,
        ffHoldMode: Boolean,
        saveButton: Int,
        loadButton: Int,
        overlayButton: Int,
        toggleHd2dButton: Int,
        activeSlot: Int
    )

    @JvmStatic
    external fun nativeGetOverlayChordSeq(): Int

    @JvmStatic
    external fun nativeGetTelemetryJson(): String

    fun applySettings(settings: Hd2dSettings) {
        if (!libraryLoaded) return
        try {
            nativeApplyAllSettings(
                renderMode = settings.renderMode,
                qualityPreset = if (settings.qualityPreset == Hd2dSettings.PRESET_CUSTOM) settings.shadowQuality else settings.qualityPreset,
                splitEnabled = settings.splitCompareEnabled,
                splitDivider = settings.splitDivider,
                cameraPitch = settings.cameraPitchDeg,
                cameraFov = settings.cameraFovDeg,
                tiltShiftEnabled = settings.tiltShiftEnabled,
                tiltShiftStrength = settings.tiltShiftStrength,
                focusBandWidth = settings.focusBandWidth,
                shadowStrength = settings.shadowStrength,
                shadowSoftness = settings.shadowSoftness,
                sunAzimuthDeg = settings.sunAzimuthDeg,
                sunElevationDeg = settings.sunElevationDeg,
                mirageHeightScale = settings.mirageHeightScale,
                contactAoStrength = settings.contactAoStrength,
                sunBloomIntensity = settings.sunBloomIntensity,
                daylightGradingStrength = settings.daylightGradingStrength,
                ambientIntensity = settings.ambientIntensity,
                dynamicLightIntensity = settings.dynamicLightIntensity,
                cloudShadowStrength = settings.cloudShadowStrength,
                cloudDriftSpeed = settings.cloudDriftSpeed,
                sunRaysIntensity = settings.sunRaysIntensity,
                lowFogIntensity = settings.lowFogIntensity,
                waterEffectEnabled = settings.waterEffectEnabled,
                particlesEnabled = settings.particlesEnabled,
                microTextureStrength = settings.microTextureStrength,
                normalStrength = settings.normalStrength,
                widescreenMode = settings.widescreenMode,
                audioMasterVolume = settings.audioMasterVolume
            )
            nativeSetHotkeyBindings(
                ffButton = settings.hotkeyFastForward,
                ffMultiplier = settings.fastForwardMultiplier,
                ffHoldMode = settings.fastForwardHoldMode,
                saveButton = settings.hotkeyQuickSave,
                loadButton = settings.hotkeyQuickLoad,
                overlayButton = settings.hotkeyOverlay,
                toggleHd2dButton = settings.hotkeyToggleHd2d,
                activeSlot = settings.quickStateSlot
            )
            nativeApplyDisplayAndFilterSettings(
                targetFps = settings.targetFps,
                vsyncEnabled = settings.vsyncEnabled,
                gbaColorCorrection = settings.gbaColorCorrection,
                screenFilterEnabled = settings.screenFilterEnabled,
                screenFilterPreset = settings.screenFilterPreset,
                intensity = settings.screenFilterIntensity,
                scanlines = settings.screenFilterScanlines,
                curvature = settings.screenFilterCurvature,
                lcdGrid = settings.screenFilterLcdGrid,
                sharpness = settings.screenFilterSharpness
            )
            nativeSetPortraitLayoutMode(settings.portraitLayoutMode)
            val forceHour = (settings.dayNightMode == Hd2dSettings.DAY_NIGHT_FIXED)
            nativeApplyWorldCycleSettings(
                windEnabled = settings.windEnabled,
                windIntensity = settings.windIntensity,
                dayNightEnabled = settings.dayNightEnabled,
                dayNightMode = settings.dayNightMode,
                dayNightHour = settings.dayNightHour,
                forceHour = forceHour
            )
            nativeApplyAdvancedGraphicsSettings(
                internalScale = settings.internalScale,
                shadowsEnabled = settings.shadowsEnabled,
                shadowQuality = settings.shadowQuality,
                contactAoEnabled = settings.contactAoEnabled,
                lightingEnabled = settings.lightingEnabled,
                bloomEnabled = settings.bloomEnabled,
                normalStrengthObj = settings.normalStrengthObj,
                waterIntensity = settings.waterIntensity,
                vignetteIntensity = settings.vignetteIntensity,
                particleLimit = settings.particleLimit,
                interiorRemasterEnabled = settings.interiorRemasterEnabled,
                interiorDarkness = settings.interiorDarkness,
                interiorLightStrength = settings.interiorLightStrength,
                cameraZoom = settings.cameraZoom
            )
        } catch (t: Throwable) {
            Log.w(TAG, "applySettings ignored before native init", t)
        }
    }

    fun setFastForward(multiplier: Int) {
        if (!libraryLoaded) return
        try {
            nativeSetFastForward(multiplier)
        } catch (_: Throwable) {
        }
    }

    fun clearTouchState() {
        if (!libraryLoaded) return
        try {
            nativeClearTouchState()
        } catch (_: Throwable) {
            try { nativeSetTouchMask(0) } catch (_: Throwable) {}
        }
    }

    fun setOverlayOpen(open: Boolean) {
        if (!libraryLoaded) return
        try {
            nativeSetOverlayOpen(open)
        } catch (_: Throwable) {
        }
    }

    fun readTelemetry(): TelemetrySnapshot {
        if (!libraryLoaded) return TelemetrySnapshot()
        return try {
            val raw = nativeGetTelemetryJson()
            json.decodeFromString(TelemetrySnapshot.serializer(), raw)
        } catch (_: Throwable) {
            TelemetrySnapshot()
        }
    }
}
