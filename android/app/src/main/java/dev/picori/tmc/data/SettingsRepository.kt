package dev.picori.tmc.data

import android.content.Context
import androidx.datastore.core.DataStore
import androidx.datastore.preferences.core.Preferences
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.emptyPreferences
import androidx.datastore.preferences.core.floatPreferencesKey
import androidx.datastore.preferences.core.intPreferencesKey
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.catch
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import java.io.IOException

/**
 * Top-level DataStore singleton delegate on Context — guaranteed single instance per process.
 */
private val Context.minishSettingsDataStore: DataStore<Preferences> by preferencesDataStore(
    name = "minish_hd2d_settings"
)

class SettingsRepository private constructor(private val dataStore: DataStore<Preferences>) {

    val settingsFlow: Flow<Hd2dSettings> = dataStore.data
        .catch { err ->
            if (err is IOException) emit(emptyPreferences()) else throw err
        }
        .map { p -> fromPreferences(p) }

    suspend fun current(): Hd2dSettings = settingsFlow.first()

    suspend fun save(settings: Hd2dSettings) {
        dataStore.edit { p -> writePreferences(p, settings) }
    }

    suspend fun update(transform: (Hd2dSettings) -> Hd2dSettings): Hd2dSettings {
        var updated = Hd2dSettings()
        dataStore.edit { p ->
            updated = transform(fromPreferences(p))
            writePreferences(p, updated)
        }
        return updated
    }

    private fun fromPreferences(p: Preferences): Hd2dSettings {
        val d = Hd2dSettings()
        return Hd2dSettings(
            renderMode = p[KEY_RENDER_MODE] ?: d.renderMode,
            qualityPreset = p[KEY_QUALITY_PRESET] ?: d.qualityPreset,
            splitCompareEnabled = p[KEY_SPLIT_ENABLED] ?: d.splitCompareEnabled,
            splitDivider = (p[KEY_SPLIT_DIVIDER] ?: d.splitDivider).coerceIn(0.05f, 0.95f),
            cameraPitchDeg = (p[KEY_CAMERA_PITCH] ?: d.cameraPitchDeg).coerceIn(38f, 78f),
            cameraFovDeg = (p[KEY_CAMERA_FOV] ?: d.cameraFovDeg).coerceIn(12f, 48f),
            tiltShiftEnabled = p[KEY_TILT_SHIFT_ENABLED] ?: d.tiltShiftEnabled,
            tiltShiftStrength = (p[KEY_TILT_SHIFT] ?: d.tiltShiftStrength).coerceIn(0f, 2f),
            focusBandWidth = (p[KEY_FOCUS_BAND] ?: d.focusBandWidth).coerceIn(0.14f, 0.44f),
            shadowStrength = (p[KEY_SHADOW_STRENGTH] ?: d.shadowStrength).coerceIn(0f, 1.2f),
            shadowSoftness = (p[KEY_SHADOW_SOFTNESS] ?: d.shadowSoftness).coerceIn(0.6f, 3.2f),
            sunAzimuthDeg = (p[KEY_SUN_AZIMUTH] ?: d.sunAzimuthDeg).coerceIn(0f, 360f),
            sunElevationDeg = (p[KEY_SUN_ELEVATION] ?: d.sunElevationDeg).coerceIn(20f, 70f),
            mirageHeightScale = (p[KEY_MIRAGE_HEIGHT] ?: d.mirageHeightScale).coerceIn(0.5f, 1.6f),
            contactAoStrength = (p[KEY_CONTACT_AO] ?: d.contactAoStrength).coerceIn(0f, 1.5f),
            sunBloomIntensity = (p[KEY_SUN_BLOOM] ?: d.sunBloomIntensity).coerceIn(0f, 1.2f),
            daylightGradingStrength = (p[KEY_DAYLIGHT_GRADING] ?: d.daylightGradingStrength).coerceIn(0f, 1.4f),
            ambientIntensity = (p[KEY_AMBIENT] ?: d.ambientIntensity).coerceIn(0.5f, 1.5f),
            dynamicLightIntensity = (p[KEY_DYNAMIC_LIGHT] ?: d.dynamicLightIntensity).coerceIn(0f, 1.8f),
            cloudShadowStrength = (p[KEY_CLOUD_STRENGTH] ?: d.cloudShadowStrength).coerceIn(0f, 0.6f),
            cloudDriftSpeed = (p[KEY_CLOUD_DRIFT] ?: d.cloudDriftSpeed).coerceIn(0f, 2.5f),
            sunRaysIntensity = (p[KEY_SUN_RAYS] ?: d.sunRaysIntensity).coerceIn(0f, 0.5f),
            lowFogIntensity = (p[KEY_LOW_FOG] ?: d.lowFogIntensity).coerceIn(0f, 1.5f),
            waterEffectEnabled = p[KEY_WATER_ENABLED] ?: d.waterEffectEnabled,
            particlesEnabled = p[KEY_PARTICLES_ENABLED] ?: d.particlesEnabled,
            microTextureStrength = (p[KEY_MICRO_TEX] ?: d.microTextureStrength).coerceIn(0f, 1.5f),
            normalStrength = (p[KEY_NORMAL_STRENGTH] ?: d.normalStrength).coerceIn(0f, 1.5f),
            widescreenMode = p[KEY_WIDESCREEN] ?: d.widescreenMode,
            targetFps = p[KEY_TARGET_FPS] ?: d.targetFps,
            vsyncEnabled = p[KEY_VSYNC_ENABLED] ?: d.vsyncEnabled,
            gbaColorCorrection = p[KEY_GBA_COLOR_CORRECTION] ?: d.gbaColorCorrection,
            screenFilterEnabled = p[KEY_SF_ENABLED] ?: d.screenFilterEnabled,
            screenFilterPreset = (p[KEY_SF_PRESET] ?: d.screenFilterPreset).coerceIn(0, 6),
            screenFilterIntensity = (p[KEY_SF_INTENSITY] ?: d.screenFilterIntensity).coerceIn(0f, 1.5f),
            screenFilterScanlines = (p[KEY_SF_SCANLINES] ?: d.screenFilterScanlines).coerceIn(0f, 1f),
            screenFilterCurvature = (p[KEY_SF_CURVATURE] ?: d.screenFilterCurvature).coerceIn(0f, 0.35f),
            screenFilterLcdGrid = (p[KEY_SF_LCD_GRID] ?: d.screenFilterLcdGrid).coerceIn(0f, 1f),
            screenFilterSharpness = (p[KEY_SF_SHARPNESS] ?: d.screenFilterSharpness).coerceIn(0f, 1f),
            audioMasterVolume = (p[KEY_AUDIO_VOL] ?: d.audioMasterVolume).coerceIn(0f, 1f),
            touchMode = p[KEY_TOUCH_MODE] ?: d.touchMode,
            touchOpacity = (p[KEY_TOUCH_OPACITY] ?: d.touchOpacity).coerceIn(0.25f, 1f),
            touchScale = (p[KEY_TOUCH_SCALE] ?: d.touchScale).coerceIn(0.75f, 1.35f),
            touchGlassGlow = (p[KEY_TOUCH_GLASS_GLOW] ?: d.touchGlassGlow).coerceIn(0.20f, 1.40f),
            touchBottomOffsetDp = (p[KEY_TOUCH_BOTTOM_OFFSET] ?: d.touchBottomOffsetDp).coerceIn(4f, 48f),
            hapticsEnabled = p[KEY_HAPTICS] ?: d.hapticsEnabled,
            buttonLayout = p[KEY_BUTTON_LAYOUT] ?: d.buttonLayout,
            showFpsPill = p[KEY_SHOW_FPS] ?: d.showFpsPill,
            dpadOffsetX = (p[KEY_DPAD_OX] ?: d.dpadOffsetX).coerceIn(-220f, 260f),
            dpadOffsetY = (p[KEY_DPAD_OY] ?: d.dpadOffsetY).coerceIn(-220f, 120f),
            actionOffsetX = (p[KEY_ACT_OX] ?: d.actionOffsetX).coerceIn(-260f, 220f),
            actionOffsetY = (p[KEY_ACT_OY] ?: d.actionOffsetY).coerceIn(-220f, 120f),
            menuOffsetX = (p[KEY_MENU_OX] ?: d.menuOffsetX).coerceIn(-300f, 120f),
            menuOffsetY = (p[KEY_MENU_OY] ?: d.menuOffsetY).coerceIn(-40f, 260f),
            shortcutsOffsetX = (p[KEY_SHORT_OX] ?: d.shortcutsOffsetX).coerceIn(-260f, 260f),
            shortcutsOffsetY = (p[KEY_SHORT_OY] ?: d.shortcutsOffsetY).coerceIn(-220f, 220f),
            fastForwardMultiplier = (p[KEY_FF_MUL] ?: d.fastForwardMultiplier).coerceIn(2, 3),
            fastForwardHoldMode = p[KEY_FF_HOLD] ?: d.fastForwardHoldMode,
            showTouchFastForward = p[KEY_SHOW_TOUCH_FF] ?: d.showTouchFastForward,
            showTouchQuickSaveLoad = p[KEY_SHOW_TOUCH_SAVE] ?: d.showTouchQuickSaveLoad,
            quickStateSlot = (p[KEY_QUICK_SLOT] ?: d.quickStateSlot).coerceIn(1, 3),
            hotkeyFastForward = p[KEY_HK_FF] ?: d.hotkeyFastForward,
            hotkeyQuickSave = p[KEY_HK_SAVE] ?: d.hotkeyQuickSave,
            hotkeyQuickLoad = p[KEY_HK_LOAD] ?: d.hotkeyQuickLoad,
            hotkeyOverlay = p[KEY_HK_OVL] ?: d.hotkeyOverlay,
            hotkeyToggleHd2d = p[KEY_HK_HD2D] ?: d.hotkeyToggleHd2d,
            languageTag = p[KEY_LANGUAGE_TAG] ?: d.languageTag,
            useTranslatedRom = p[KEY_USE_TRANSLATED_ROM] ?: d.useTranslatedRom
        )
    }

    private fun writePreferences(p: androidx.datastore.preferences.core.MutablePreferences, s: Hd2dSettings) {
        p[KEY_RENDER_MODE] = s.renderMode
        p[KEY_QUALITY_PRESET] = s.qualityPreset
        p[KEY_SPLIT_ENABLED] = s.splitCompareEnabled
        p[KEY_SPLIT_DIVIDER] = s.splitDivider
        p[KEY_CAMERA_PITCH] = s.cameraPitchDeg
        p[KEY_CAMERA_FOV] = s.cameraFovDeg
        p[KEY_TILT_SHIFT_ENABLED] = s.tiltShiftEnabled
        p[KEY_TILT_SHIFT] = s.tiltShiftStrength
        p[KEY_FOCUS_BAND] = s.focusBandWidth
        p[KEY_SHADOW_STRENGTH] = s.shadowStrength
        p[KEY_SHADOW_SOFTNESS] = s.shadowSoftness
        p[KEY_SUN_AZIMUTH] = s.sunAzimuthDeg
        p[KEY_SUN_ELEVATION] = s.sunElevationDeg
        p[KEY_MIRAGE_HEIGHT] = s.mirageHeightScale
        p[KEY_CONTACT_AO] = s.contactAoStrength
        p[KEY_SUN_BLOOM] = s.sunBloomIntensity
        p[KEY_DAYLIGHT_GRADING] = s.daylightGradingStrength
        p[KEY_AMBIENT] = s.ambientIntensity
        p[KEY_DYNAMIC_LIGHT] = s.dynamicLightIntensity
        p[KEY_CLOUD_STRENGTH] = s.cloudShadowStrength
        p[KEY_CLOUD_DRIFT] = s.cloudDriftSpeed
        p[KEY_SUN_RAYS] = s.sunRaysIntensity
        p[KEY_LOW_FOG] = s.lowFogIntensity
        p[KEY_WATER_ENABLED] = s.waterEffectEnabled
        p[KEY_PARTICLES_ENABLED] = s.particlesEnabled
        p[KEY_MICRO_TEX] = s.microTextureStrength
        p[KEY_NORMAL_STRENGTH] = s.normalStrength
        p[KEY_WIDESCREEN] = s.widescreenMode
        p[KEY_TARGET_FPS] = s.targetFps
        p[KEY_VSYNC_ENABLED] = s.vsyncEnabled
        p[KEY_GBA_COLOR_CORRECTION] = s.gbaColorCorrection
        p[KEY_SF_ENABLED] = s.screenFilterEnabled
        p[KEY_SF_PRESET] = s.screenFilterPreset
        p[KEY_SF_INTENSITY] = s.screenFilterIntensity
        p[KEY_SF_SCANLINES] = s.screenFilterScanlines
        p[KEY_SF_CURVATURE] = s.screenFilterCurvature
        p[KEY_SF_LCD_GRID] = s.screenFilterLcdGrid
        p[KEY_SF_SHARPNESS] = s.screenFilterSharpness
        p[KEY_AUDIO_VOL] = s.audioMasterVolume
        p[KEY_TOUCH_MODE] = s.touchMode
        p[KEY_TOUCH_OPACITY] = s.touchOpacity
        p[KEY_TOUCH_SCALE] = s.touchScale
        p[KEY_TOUCH_GLASS_GLOW] = s.touchGlassGlow
        p[KEY_TOUCH_BOTTOM_OFFSET] = s.touchBottomOffsetDp
        p[KEY_HAPTICS] = s.hapticsEnabled
        p[KEY_BUTTON_LAYOUT] = s.buttonLayout
        p[KEY_SHOW_FPS] = s.showFpsPill
        p[KEY_DPAD_OX] = s.dpadOffsetX
        p[KEY_DPAD_OY] = s.dpadOffsetY
        p[KEY_ACT_OX] = s.actionOffsetX
        p[KEY_ACT_OY] = s.actionOffsetY
        p[KEY_MENU_OX] = s.menuOffsetX
        p[KEY_MENU_OY] = s.menuOffsetY
        p[KEY_SHORT_OX] = s.shortcutsOffsetX
        p[KEY_SHORT_OY] = s.shortcutsOffsetY
        p[KEY_FF_MUL] = s.fastForwardMultiplier
        p[KEY_FF_HOLD] = s.fastForwardHoldMode
        p[KEY_SHOW_TOUCH_FF] = s.showTouchFastForward
        p[KEY_SHOW_TOUCH_SAVE] = s.showTouchQuickSaveLoad
        p[KEY_QUICK_SLOT] = s.quickStateSlot
        p[KEY_HK_FF] = s.hotkeyFastForward
        p[KEY_HK_SAVE] = s.hotkeyQuickSave
        p[KEY_HK_LOAD] = s.hotkeyQuickLoad
        p[KEY_HK_OVL] = s.hotkeyOverlay
        p[KEY_HK_HD2D] = s.hotkeyToggleHd2d
        p[KEY_LANGUAGE_TAG] = s.languageTag
        p[KEY_USE_TRANSLATED_ROM] = s.useTranslatedRom
    }

    companion object {
        @Volatile
        private var instance: SettingsRepository? = null

        fun getInstance(context: Context): SettingsRepository {
            return instance ?: synchronized(this) {
                instance ?: SettingsRepository(context.applicationContext.minishSettingsDataStore)
                    .also { instance = it }
            }
        }

        private val KEY_RENDER_MODE = intPreferencesKey("hd2d_render_mode")
        private val KEY_QUALITY_PRESET = intPreferencesKey("hd2d_quality_preset")
        private val KEY_SPLIT_ENABLED = booleanPreferencesKey("hd2d_split_enabled")
        private val KEY_SPLIT_DIVIDER = floatPreferencesKey("hd2d_split_divider")
        private val KEY_CAMERA_PITCH = floatPreferencesKey("hd2d_camera_pitch")
        private val KEY_CAMERA_FOV = floatPreferencesKey("hd2d_camera_fov")
        private val KEY_TILT_SHIFT_ENABLED = booleanPreferencesKey("hd2d_tilt_shift_enabled")
        private val KEY_TILT_SHIFT = floatPreferencesKey("hd2d_tilt_shift")
        private val KEY_FOCUS_BAND = floatPreferencesKey("hd2d_focus_band")
        private val KEY_SHADOW_STRENGTH = floatPreferencesKey("hd2d_shadow_strength")
        private val KEY_SHADOW_SOFTNESS = floatPreferencesKey("hd2d_shadow_softness")
        private val KEY_SUN_AZIMUTH = floatPreferencesKey("hd2d_sun_azimuth")
        private val KEY_SUN_ELEVATION = floatPreferencesKey("hd2d_sun_elevation")
        private val KEY_MIRAGE_HEIGHT = floatPreferencesKey("hd2d_mirage_height")
        private val KEY_CONTACT_AO = floatPreferencesKey("hd2d_contact_ao")
        private val KEY_SUN_BLOOM = floatPreferencesKey("hd2d_sun_bloom")
        private val KEY_DAYLIGHT_GRADING = floatPreferencesKey("hd2d_daylight_grading")
        private val KEY_AMBIENT = floatPreferencesKey("hd2d_ambient")
        private val KEY_DYNAMIC_LIGHT = floatPreferencesKey("hd2d_dynamic_light")
        private val KEY_CLOUD_STRENGTH = floatPreferencesKey("hd2d_cloud_strength")
        private val KEY_CLOUD_DRIFT = floatPreferencesKey("hd2d_cloud_drift")
        private val KEY_SUN_RAYS = floatPreferencesKey("hd2d_sun_rays")
        private val KEY_LOW_FOG = floatPreferencesKey("hd2d_low_fog")
        private val KEY_WATER_ENABLED = booleanPreferencesKey("hd2d_water_enabled")
        private val KEY_PARTICLES_ENABLED = booleanPreferencesKey("hd2d_particles_enabled")
        private val KEY_MICRO_TEX = floatPreferencesKey("hd2d_micro_tex")
        private val KEY_NORMAL_STRENGTH = floatPreferencesKey("hd2d_normal_strength")
        private val KEY_WIDESCREEN = intPreferencesKey("display_widescreen")
        private val KEY_TARGET_FPS = intPreferencesKey("display_target_fps")
        private val KEY_VSYNC_ENABLED = booleanPreferencesKey("display_vsync_enabled")
        private val KEY_GBA_COLOR_CORRECTION = booleanPreferencesKey("display_gba_color_correction")
        private val KEY_SF_ENABLED = booleanPreferencesKey("filter_enabled")
        private val KEY_SF_PRESET = intPreferencesKey("filter_preset")
        private val KEY_SF_INTENSITY = floatPreferencesKey("filter_intensity")
        private val KEY_SF_SCANLINES = floatPreferencesKey("filter_scanlines")
        private val KEY_SF_CURVATURE = floatPreferencesKey("filter_curvature")
        private val KEY_SF_LCD_GRID = floatPreferencesKey("filter_lcd_grid")
        private val KEY_SF_SHARPNESS = floatPreferencesKey("filter_sharpness")
        private val KEY_AUDIO_VOL = floatPreferencesKey("audio_master_volume")
        private val KEY_TOUCH_MODE = intPreferencesKey("touch_mode")
        private val KEY_TOUCH_OPACITY = floatPreferencesKey("touch_opacity")
        private val KEY_TOUCH_SCALE = floatPreferencesKey("touch_scale")
        private val KEY_TOUCH_GLASS_GLOW = floatPreferencesKey("touch_glass_glow")
        private val KEY_TOUCH_BOTTOM_OFFSET = floatPreferencesKey("touch_bottom_offset_dp")
        private val KEY_HAPTICS = booleanPreferencesKey("touch_haptics")
        private val KEY_BUTTON_LAYOUT = intPreferencesKey("touch_button_layout")
        private val KEY_SHOW_FPS = booleanPreferencesKey("hud_show_fps")
        private val KEY_DPAD_OX = floatPreferencesKey("touch_dpad_ox")
        private val KEY_DPAD_OY = floatPreferencesKey("touch_dpad_oy")
        private val KEY_ACT_OX = floatPreferencesKey("touch_act_ox")
        private val KEY_ACT_OY = floatPreferencesKey("touch_act_oy")
        private val KEY_MENU_OX = floatPreferencesKey("touch_menu_ox")
        private val KEY_MENU_OY = floatPreferencesKey("touch_menu_oy")
        private val KEY_SHORT_OX = floatPreferencesKey("touch_short_ox")
        private val KEY_SHORT_OY = floatPreferencesKey("touch_short_oy")
        private val KEY_FF_MUL = intPreferencesKey("hotkey_ff_mul")
        private val KEY_FF_HOLD = booleanPreferencesKey("hotkey_ff_hold")
        private val KEY_SHOW_TOUCH_FF = booleanPreferencesKey("touch_show_ff")
        private val KEY_SHOW_TOUCH_SAVE = booleanPreferencesKey("touch_show_save")
        private val KEY_QUICK_SLOT = intPreferencesKey("hotkey_quick_slot")
        private val KEY_HK_FF = intPreferencesKey("hotkey_btn_ff")
        private val KEY_HK_SAVE = intPreferencesKey("hotkey_btn_save")
        private val KEY_HK_LOAD = intPreferencesKey("hotkey_btn_load")
        private val KEY_HK_OVL = intPreferencesKey("hotkey_btn_ovl")
        private val KEY_HK_HD2D = intPreferencesKey("hotkey_btn_hd2d")
        private val KEY_LANGUAGE_TAG = stringPreferencesKey("app_language_tag")
        private val KEY_USE_TRANSLATED_ROM = booleanPreferencesKey("rom_use_translated")
    }
}
