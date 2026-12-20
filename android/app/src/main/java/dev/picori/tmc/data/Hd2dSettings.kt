package dev.picori.tmc.data

/**
 * Complete persistent configuration for Minish Cap HD-2D Android.
 *
 * All visual defaults match the frozen launch calibration (`904cee2fc` — Diorama Mirage):
 * - Sharp pixel art (`fwidth` crispness), 56% crisp focus band (`0.28f`)
 * - Smooth PCF shadows (`0.78f` strength, `2.05f` softness)
 * - Open-sky world-space cloud shadows (`0.26f`, `1.00f` drift) + diagonal sun rays (`0.18f`)
 * - Android Balanced preset (`qualityPreset = 1` -> 1024 shadow map, 64 particles)
 */
data class Hd2dSettings(
    // ---- Render Mode & Preset ----
    val renderMode: Int = RENDER_MODE_MIRAGE,      // 0 = Diorama Mirage, 1 = Classic 2.5D, 2 = Flat HD-2D, 3 = Original GBA
    val qualityPreset: Int = PRESET_BALANCED,      // 0 = Light, 1 = Balanced (default), 2 = Maximum
    val splitCompareEnabled: Boolean = false,
    val splitDivider: Float = 0.50f,

    // ---- Camera & Tilt-Shift ----
    val cameraPitchDeg: Float = 64.0f,             // 45..76
    val cameraFovDeg: Float = 20.0f,               // 14..36
    val tiltShiftEnabled: Boolean = true,          // false = full GPU DoF pass bypass (100% sharp)
    val tiltShiftStrength: Float = 1.05f,          // 0..2
    val focusBandWidth: Float = 0.28f,             // 0.14..0.44

    // ---- Shadows & 3D Mirage Relief ----
    val shadowStrength: Float = 0.78f,             // 0..1.2
    val shadowSoftness: Float = 2.05f,             // 0.6..3.2
    val mirageHeightScale: Float = 1.05f,          // 0.5..1.6
    val contactAoStrength: Float = 0.85f,          // 0..1.5

    // ---- Sunlight & Bloom ----
    val sunBloomIntensity: Float = 0.44f,          // 0..1.2
    val daylightGradingStrength: Float = 0.90f,    // 0..1.4
    val ambientIntensity: Float = 1.00f,           // 0.5..1.5
    val dynamicLightIntensity: Float = 1.05f,      // 0..1.8

    // ---- Clouds & Sun Rays ----
    val cloudShadowStrength: Float = 0.26f,        // 0..0.6
    val cloudDriftSpeed: Float = 1.00f,            // 0..2.5
    val sunRaysIntensity: Float = 0.18f,           // 0..0.5
    val lowFogIntensity: Float = 0.75f,            // 0..1.5

    // ---- Water, Relief & Particles ----
    val waterEffectEnabled: Boolean = true,
    val particlesEnabled: Boolean = true,
    val microTextureStrength: Float = 0.85f,       // 0..1.5
    val normalStrength: Float = 0.80f,             // 0..1.5

    // ---- Display, Audio & Controls ----
    val widescreenMode: Int = WIDESCREEN_16_9,     // 0 = 16:9, 1 = Fullscreen (21:9), 2 = GBA 3:2
    val audioMasterVolume: Float = 1.00f,          // 0..1
    val touchMode: Int = TOUCH_AUTO,               // 0 = Auto (hide on gamepad), 1 = Always, 2 = Hidden
    val touchOpacity: Float = 0.78f,               // 0.25..1.0
    val touchScale: Float = 1.00f,                 // 0.75..1.35
    val touchGlassGlow: Float = 0.85f,             // 0.20..1.40 Liquid Glass specular sheen
    val touchBottomOffsetDp: Float = 16.0f,        // 4..48 dp ergonomic bottom margin
    val hapticsEnabled: Boolean = true,
    val buttonLayout: Int = LAYOUT_NINTENDO,       // 0 = Nintendo (B/A), 1 = Xbox (A/B)
    val showFpsPill: Boolean = true,

    // ---- Language & Translation ----
    val languageTag: String = LANG_SYSTEM,         // "", "pt-BR", "en", "es"
    val useTranslatedRom: Boolean = true           // Active when a PT-BR patch is installed
) {
    /** Reset ONLY the HD-2D / Diorama Mirage visual sliders back to the frozen launch calibration. */
    fun resetVisualToLaunchCalibration(): Hd2dSettings {
        val d = Hd2dSettings()
        return copy(
            renderMode = d.renderMode,
            qualityPreset = d.qualityPreset,
            splitCompareEnabled = d.splitCompareEnabled,
            splitDivider = d.splitDivider,
            cameraPitchDeg = d.cameraPitchDeg,
            cameraFovDeg = d.cameraFovDeg,
            tiltShiftEnabled = d.tiltShiftEnabled,
            tiltShiftStrength = d.tiltShiftStrength,
            focusBandWidth = d.focusBandWidth,
            shadowStrength = d.shadowStrength,
            shadowSoftness = d.shadowSoftness,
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
            normalStrength = d.normalStrength
        )
    }

    companion object {
        const val RENDER_MODE_MIRAGE = 0
        const val RENDER_MODE_DIORAMA_25D = 1
        const val RENDER_MODE_FLAT_HD2D = 2
        const val RENDER_MODE_ORIGINAL = 3

        const val PRESET_LIGHT = 0
        const val PRESET_BALANCED = 1
        const val PRESET_MAXIMUM = 2

        const val WIDESCREEN_16_9 = 0
        const val WIDESCREEN_FULL = 1
        const val WIDESCREEN_GBA_3_2 = 2

        const val TOUCH_AUTO = 0
        const val TOUCH_ALWAYS = 1
        const val TOUCH_HIDDEN = 2

        const val LAYOUT_NINTENDO = 0
        const val LAYOUT_XBOX = 1

        const val LANG_SYSTEM = ""
        const val LANG_PT_BR = "pt-BR"
        const val LANG_EN = "en"
        const val LANG_ES = "es"
    }
}
