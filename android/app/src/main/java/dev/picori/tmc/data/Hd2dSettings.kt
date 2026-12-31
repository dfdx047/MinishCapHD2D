// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.data

import dev.picori.tmc.NativeBridge

/**
 * Complete persistent configuration for Minish Cap HD-2D Android.
 *
 * Visual defaults match the DramaticVoxel-calibrated Diorama Mirage launch baseline:
 * - Sun Southeast (azimuth 33 deg, elevation 44.5 deg -> crisp grounded Northwest shadows)
 * - Sharp pixel art (`fwidth` crispness) + remastered crisp menu textures
 * - 56% crisp focus band (`0.28f`) + real GPU Tilt-Shift bypass toggle
 * - Android Balanced preset (`qualityPreset = 1` -> 1024 shadow map, 64 particles)
 */
data class Hd2dSettings(
    // ---- Render Mode & Preset ----
    val renderMode: Int = RENDER_MODE_MIRAGE,      // 0 = Diorama Mirage, 1 = Classic 2.5D, 2 = Flat HD-2D, 3 = Original GBA
    val qualityPreset: Int = PRESET_BALANCED,      // 0 = Light, 1 = Balanced (default), 2 = Maximum, 3 = Custom
    val internalScale: Int = 0,                    // 0 = Auto/Native, 1 = 1x, 2 = 2x, 3 = 3x, 4 = 4x
    val shadowsEnabled: Boolean = true,
    val shadowQuality: Int = PRESET_BALANCED,      // 0 = 512 (Fast), 1 = 1024 (Balanced), 2 = 2048 (High)
    val contactAoEnabled: Boolean = true,
    val lightingEnabled: Boolean = true,
    val bloomEnabled: Boolean = true,
    val normalStrengthObj: Float = 0.28f,          // 0..1.5 character/entity normal relief
    val waterIntensity: Float = 1.00f,             // 0..1.5 water wave/caustic intensity
    val vignetteIntensity: Float = 0.85f,          // 0..1.5 screen vignette
    val particleLimit: Int = -1,                   // -1 = Auto, 0 = Off, 32/64/96/128/160
    val interiorRemasterEnabled: Boolean = true,   // Physical interior lighting & shadows
    val interiorDarkness: Float = 0.62f,           // 0..1.0 ambient dimness so real interior lights pop
    val interiorLightStrength: Float = 1.00f,      // 0.3..1.8 forge/hearth/lamp/window light multiplier
    val splitCompareEnabled: Boolean = false,
    val splitDivider: Float = 0.50f,

    // ---- Camera & Tilt-Shift ----
    val cameraPitchDeg: Float = 73.0f,             // 38..78 (1:1 high vertical framing, free to tilt lower!)
    val cameraFovDeg: Float = 14.0f,               // 12..48 (minimal overscan 1:1 framing, free to widen!)
    val cameraZoom: Float = 1.00f,                 // 0.75..1.45 (camera height / zoom distance)
    val tiltShiftEnabled: Boolean = true,          // false = full GPU DoF pass bypass (100% sharp)
    val tiltShiftStrength: Float = 0.62f,          // 0..2 (refined edge bokeh, preserves top bushes/cliffs)
    val focusBandWidth: Float = 0.34f,             // 0.14..0.44 (~68% razor-sharp gameplay center)

    // ---- Shadows & 3D Mirage Relief ----
    val shadowStrength: Float = 0.82f,             // 0..1.2
    val shadowSoftness: Float = 1.45f,             // 0.6..3.2 (silky-smooth penumbra, zero grain)
    val sunAzimuthDeg: Float = 33.0f,              // 0..360 (33 deg SE -> shadows fall NW)
    val sunElevationDeg: Float = 42.0f,            // 20..70 (grounded directional shadows)
    val mirageHeightScale: Float = 1.05f,          // 0.5..1.6
    val contactAoStrength: Float = 0.85f,          // 0..1.5

    // ---- Sunlight & Bloom ----
    val sunBloomIntensity: Float = 0.28f,          // 0..1.2 (balanced glow, zero highlight blowout)
    val daylightGradingStrength: Float = 0.65f,    // 0..1.4 (Faithful contrast finish: 0=GBA, 0.65=calibrated)
    val ambientIntensity: Float = 0.86f,           // 0.5..1.5 (calibrated rich daylight & cozy interiors)
    val dynamicLightIntensity: Float = 0.82f,      // 0..1.8

    // ---- Clouds & Sun Rays ----
    val cloudShadowStrength: Float = 0.34f,        // 0..0.6
    val cloudDriftSpeed: Float = 1.45f,            // 0..2.5
    val sunRaysIntensity: Float = 0.18f,           // 0..0.5
    val lowFogIntensity: Float = 0.75f,            // 0..1.5

    // ---- Water, Relief & Particles ----
    val waterEffectEnabled: Boolean = true,
    val particlesEnabled: Boolean = true,
    val microTextureStrength: Float = 0.85f,       // 0..1.5
    val normalStrength: Float = 0.80f,             // 0..1.5

    // ---- Living World: Intermittent Gusting Wind & Full Day/Night Cycle ----
    val windEnabled: Boolean = true,
    val windIntensity: Int = WIND_NORMAL,          // 0 = Subtle, 1 = Normal, 2 = Strong
    val dayNightEnabled: Boolean = true,
    val dayNightMode: Int = DAY_NIGHT_24M,         // 0 = 24m (default), 1 = 12m, 2 = 48m, 3 = System, 4 = Fixed
    val dayNightHour: Float = 10.5f,               // 0.0..23.95 fixed/persisted hour

    // ---- Display, Performance (>60 FPS + VSync), Screen Filters & Liquid Glass Controls ----
    val widescreenMode: Int = WIDESCREEN_16_9,     // 0 = 16:9, 1 = Ultrawide (20:9/21:9), 2 = GBA 3:2, 3 = Stretch
    val gameOrientation: Int = ORIENTATION_AUTO,   // 0 = Auto (Sensor), 1 = Landscape, 2 = Portrait
    val portraitLayoutMode: Int = PORTRAIT_EXPANDED, // 0 = Native Full-Screen Expanded, 1 = Classic Top + Controls Below
    val targetFps: Int = FPS_AUTO,                 // -1 = Auto (Display Hz), 0 = Unlimited, 30/60/90/120/144
    val vsyncEnabled: Boolean = true,              // true = FIFO (display Hz), false = IMMEDIATE/MAILBOX
    val gbaColorCorrection: Boolean = true,        // GBA reflective-LCD color transform
    val screenFilterEnabled: Boolean = false,      // false = 100% GPU pass bypass (0 cost)
    val screenFilterPreset: Int = FILTER_NONE,     // 0=None, 1=LCD, 2=Handheld, 3=Scanlines, 4=CRT Comp, 5=CRT RF, 6=Vignette
    val screenFilterIntensity: Float = 0.85f,      // 0..1.5
    val screenFilterScanlines: Float = 0.50f,      // 0..1.0
    val screenFilterCurvature: Float = 0.10f,      // 0..0.35
    val screenFilterLcdGrid: Float = 0.55f,        // 0..1.0
    val screenFilterSharpness: Float = 1.00f,      // 0..1.0 (1=crisp pixel, 0=soft linear)
    val audioMasterVolume: Float = 1.00f,          // 0..1
    val touchMode: Int = TOUCH_AUTO,               // 0 = Auto (hide on gamepad), 1 = Always, 2 = Hidden
    val touchOpacity: Float = 0.78f,               // 0.25..1.0
    val touchScale: Float = 1.00f,                 // 0.75..1.35
    val touchGlassGlow: Float = 0.85f,             // 0.20..1.40 Liquid Glass specular sheen
    val touchBottomOffsetDp: Float = 16.0f,        // 4..48 dp ergonomic bottom margin
    val hapticsEnabled: Boolean = true,
    val buttonLayout: Int = LAYOUT_NINTENDO,       // 0 = Nintendo (B/A), 1 = Xbox (A/B)
    val showFpsPill: Boolean = true,

    // ---- Live On-Screen Custom Drag Positions (dp offsets from default anchor) ----
    val dpadOffsetX: Float = 0f,
    val dpadOffsetY: Float = 0f,
    val actionOffsetX: Float = 0f,
    val actionOffsetY: Float = 0f,
    val menuOffsetX: Float = 0f,
    val menuOffsetY: Float = 0f,
    val shortcutsOffsetX: Float = 0f,
    val shortcutsOffsetY: Float = 0f,

    // ---- Fast-Forward (2x / 3x) & On-Screen / Physical Gamepad Hotkeys ----
    val fastForwardMultiplier: Int = 2,            // 2 = 2x, 3 = 3x
    val fastForwardHoldMode: Boolean = false,      // false = Toggle, true = Hold
    val showTouchFastForward: Boolean = true,      // Liquid Glass 2x/3x button on screen
    val showTouchQuickSaveLoad: Boolean = false,   // Optional Quick Save/Load pills on screen
    val quickStateSlot: Int = 1,                   // 1..3 active slot for Quick Save/Load hotkeys
    val hotkeyFastForward: Int = NativeBridge.HOTKEY_R2,
    val hotkeyQuickSave: Int = NativeBridge.HOTKEY_SELECT_R1,
    val hotkeyQuickLoad: Int = NativeBridge.HOTKEY_L3,
    val hotkeyOverlay: Int = NativeBridge.HOTKEY_L3_R3,
    val hotkeyToggleHd2d: Int = NativeBridge.HOTKEY_L2,

    // ---- Language & Translation ----
    val languageTag: String = LANG_SYSTEM,         // "", "pt-BR", "en", "es" (Launcher UI)
    val gameLanguage: String = GAME_LANG_ORIGINAL, // "original" (USA EN) or "pt-BR" (Embedded PT-BR)
    val useTranslatedRom: Boolean = true,          // External BPS/IPS/UPS patch priority when installed

    // ---- In-App Auto-Updater ----
    val autoCheckUpdates: Boolean = true,
    val ignoredUpdateVersion: String = "",
    val lastUpdateCheckMs: Long = 0L
) {
    /** Apply one of the calibrated quick profiles (Light / Balanced / Maximum), populating all knobs. */
    fun applyQualityPreset(preset: Int): Hd2dSettings {
        val d = Hd2dSettings()
        return when (preset) {
            PRESET_LIGHT -> copy(
                qualityPreset = PRESET_LIGHT,
                internalScale = 1,
                shadowsEnabled = true,
                shadowQuality = PRESET_LIGHT,
                shadowStrength = 0.72f,
                shadowSoftness = 1.10f,
                contactAoEnabled = true,
                contactAoStrength = 0.65f,
                lightingEnabled = true,
                bloomEnabled = false,
                sunBloomIntensity = 0.16f,
                ambientIntensity = 0.86f,
                dynamicLightIntensity = 0.78f,
                tiltShiftEnabled = false,
                tiltShiftStrength = 0.45f,
                particlesEnabled = true,
                particleLimit = 32,
                waterEffectEnabled = true,
                waterIntensity = 0.85f,
                microTextureStrength = 0.60f,
                normalStrength = 0.60f,
                normalStrengthObj = 0.20f,
                interiorRemasterEnabled = true,
                interiorDarkness = 0.58f,
                interiorLightStrength = 0.95f
            )
            PRESET_MAXIMUM -> copy(
                qualityPreset = PRESET_MAXIMUM,
                internalScale = 2,
                shadowsEnabled = true,
                shadowQuality = PRESET_MAXIMUM,
                shadowStrength = 0.90f,
                shadowSoftness = 1.65f,
                contactAoEnabled = true,
                contactAoStrength = 1.05f,
                lightingEnabled = true,
                bloomEnabled = true,
                sunBloomIntensity = 0.36f,
                ambientIntensity = 0.86f,
                dynamicLightIntensity = 0.92f,
                tiltShiftEnabled = true,
                tiltShiftStrength = 0.72f,
                particlesEnabled = true,
                particleLimit = 160,
                waterEffectEnabled = true,
                waterIntensity = 1.15f,
                microTextureStrength = 1.00f,
                normalStrength = 0.95f,
                normalStrengthObj = 0.38f,
                interiorRemasterEnabled = true,
                interiorDarkness = 0.68f,
                interiorLightStrength = 1.15f
            )
            else -> copy(
                qualityPreset = PRESET_BALANCED,
                internalScale = d.internalScale,
                shadowsEnabled = d.shadowsEnabled,
                shadowQuality = PRESET_BALANCED,
                shadowStrength = d.shadowStrength,
                shadowSoftness = d.shadowSoftness,
                contactAoEnabled = d.contactAoEnabled,
                contactAoStrength = d.contactAoStrength,
                lightingEnabled = d.lightingEnabled,
                bloomEnabled = d.bloomEnabled,
                sunBloomIntensity = d.sunBloomIntensity,
                ambientIntensity = d.ambientIntensity,
                dynamicLightIntensity = d.dynamicLightIntensity,
                tiltShiftEnabled = d.tiltShiftEnabled,
                tiltShiftStrength = d.tiltShiftStrength,
                particlesEnabled = d.particlesEnabled,
                particleLimit = d.particleLimit,
                waterEffectEnabled = d.waterEffectEnabled,
                waterIntensity = d.waterIntensity,
                microTextureStrength = d.microTextureStrength,
                normalStrength = d.normalStrength,
                normalStrengthObj = d.normalStrengthObj,
                interiorRemasterEnabled = d.interiorRemasterEnabled,
                interiorDarkness = d.interiorDarkness,
                interiorLightStrength = d.interiorLightStrength
            )
        }
    }

    /** Reset ONLY the HD-2D / Diorama Mirage visual sliders back to launch calibration. */
    fun resetVisualToLaunchCalibration(): Hd2dSettings {
        val d = Hd2dSettings()
        return copy(
            renderMode = d.renderMode,
            qualityPreset = d.qualityPreset,
            internalScale = d.internalScale,
            shadowsEnabled = d.shadowsEnabled,
            shadowQuality = d.shadowQuality,
            contactAoEnabled = d.contactAoEnabled,
            lightingEnabled = d.lightingEnabled,
            bloomEnabled = d.bloomEnabled,
            normalStrengthObj = d.normalStrengthObj,
            waterIntensity = d.waterIntensity,
            vignetteIntensity = d.vignetteIntensity,
            particleLimit = d.particleLimit,
            interiorRemasterEnabled = d.interiorRemasterEnabled,
            interiorDarkness = d.interiorDarkness,
            interiorLightStrength = d.interiorLightStrength,
            splitCompareEnabled = d.splitCompareEnabled,
            splitDivider = d.splitDivider,
            cameraPitchDeg = d.cameraPitchDeg,
            cameraFovDeg = d.cameraFovDeg,
            cameraZoom = d.cameraZoom,
            tiltShiftEnabled = d.tiltShiftEnabled,
            tiltShiftStrength = d.tiltShiftStrength,
            focusBandWidth = d.focusBandWidth,
            shadowStrength = d.shadowStrength,
            shadowSoftness = d.shadowSoftness,
            sunAzimuthDeg = d.sunAzimuthDeg,
            sunElevationDeg = d.sunElevationDeg,
            mirageHeightScale = d.mirageHeightScale,
            contactAoStrength = d.contactAoStrength,
            sunBloomIntensity = d.sunBloomIntensity,
            daylightGradingStrength = d.daylightGradingStrength,
            ambientIntensity = d.ambientIntensity,
            dynamicLightIntensity = d.dynamicLightIntensity,
            cloudShadowStrength = d.cloudShadowStrength,
            cloudDriftSpeed = d.cloudDriftSpeed,
            sunRaysIntensity = d.sunRaysIntensity,
            lowFogIntensity = d.lowFogIntensity,
            waterEffectEnabled = d.waterEffectEnabled,
            particlesEnabled = d.particlesEnabled,
            microTextureStrength = d.microTextureStrength,
            normalStrength = d.normalStrength,
            screenFilterEnabled = d.screenFilterEnabled,
            screenFilterPreset = d.screenFilterPreset,
            screenFilterIntensity = d.screenFilterIntensity,
            screenFilterScanlines = d.screenFilterScanlines,
            screenFilterCurvature = d.screenFilterCurvature,
            screenFilterLcdGrid = d.screenFilterLcdGrid,
            screenFilterSharpness = d.screenFilterSharpness
        )
    }

    /** Reset all on-screen dragged control positions back to their default ergonomic anchors. */
    fun resetTouchPositions(): Hd2dSettings = copy(
        dpadOffsetX = 0f,
        dpadOffsetY = 0f,
        actionOffsetX = 0f,
        actionOffsetY = 0f,
        menuOffsetX = 0f,
        menuOffsetY = 0f,
        shortcutsOffsetX = 0f,
        shortcutsOffsetY = 0f
    )

    companion object {
        const val RENDER_MODE_MIRAGE = 0
        const val RENDER_MODE_DIORAMA_25D = 1
        const val RENDER_MODE_FLAT_HD2D = 2
        const val RENDER_MODE_ORIGINAL = 3

        const val PRESET_LIGHT = 0
        const val PRESET_BALANCED = 1
        const val PRESET_MAXIMUM = 2
        const val PRESET_CUSTOM = 3

        const val WIDESCREEN_16_9 = 0
        const val WIDESCREEN_FULL = 1
        const val WIDESCREEN_GBA_3_2 = 2
        const val WIDESCREEN_STRETCH = 3

        const val ORIENTATION_AUTO = 0
        const val ORIENTATION_LANDSCAPE = 1
        const val ORIENTATION_PORTRAIT = 2

        const val PORTRAIT_EXPANDED = 0
        const val PORTRAIT_CLASSIC = 1

        const val WIND_SUBTLE = 0
        const val WIND_NORMAL = 1
        const val WIND_STRONG = 2

        const val DAY_NIGHT_24M = 0
        const val DAY_NIGHT_12M = 1
        const val DAY_NIGHT_48M = 2
        const val DAY_NIGHT_SYSTEM = 3
        const val DAY_NIGHT_FIXED = 4

        const val FPS_AUTO = -1
        const val FPS_UNLIMITED = 0

        const val FILTER_NONE = 0
        const val FILTER_LCD_GRID = 1
        const val FILTER_HANDHELD = 2
        const val FILTER_SCANLINES = 3
        const val FILTER_CRT_COMPOSITE = 4
        const val FILTER_CRT_RF = 5
        const val FILTER_VIGNETTE = 6

        const val TOUCH_AUTO = 0
        const val TOUCH_ALWAYS = 1
        const val TOUCH_HIDDEN = 2

        const val LAYOUT_NINTENDO = 0
        const val LAYOUT_XBOX = 1

        const val LANG_SYSTEM = ""
        const val LANG_PT_BR = "pt-BR"
        const val LANG_EN = "en"
        const val LANG_ES = "es"

        const val GAME_LANG_ORIGINAL = "original"
        const val GAME_LANG_PT_BR = "pt-BR"
    }
}
