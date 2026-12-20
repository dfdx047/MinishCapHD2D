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
 * Never instantiate DataStore inside an Activity or ViewModelFactory.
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
            cameraPitchDeg = (p[KEY_CAMERA_PITCH] ?: d.cameraPitchDeg).coerceIn(45f, 76f),
            cameraFovDeg = (p[KEY_CAMERA_FOV] ?: d.cameraFovDeg).coerceIn(14f, 36f),
            tiltShiftEnabled = p[KEY_TILT_SHIFT_ENABLED] ?: d.tiltShiftEnabled,
            tiltShiftStrength = (p[KEY_TILT_SHIFT] ?: d.tiltShiftStrength).coerceIn(0f, 2f),
            focusBandWidth = (p[KEY_FOCUS_BAND] ?: d.focusBandWidth).coerceIn(0.14f, 0.44f),
            shadowStrength = (p[KEY_SHADOW_STRENGTH] ?: d.shadowStrength).coerceIn(0f, 1.2f),
            shadowSoftness = (p[KEY_SHADOW_SOFTNESS] ?: d.shadowSoftness).coerceIn(0.6f, 3.2f),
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
            audioMasterVolume = (p[KEY_AUDIO_VOL] ?: d.audioMasterVolume).coerceIn(0f, 1f),
            touchMode = p[KEY_TOUCH_MODE] ?: d.touchMode,
            touchOpacity = (p[KEY_TOUCH_OPACITY] ?: d.touchOpacity).coerceIn(0.25f, 1f),
            touchScale = (p[KEY_TOUCH_SCALE] ?: d.touchScale).coerceIn(0.75f, 1.35f),
            touchGlassGlow = (p[KEY_TOUCH_GLASS_GLOW] ?: d.touchGlassGlow).coerceIn(0.20f, 1.40f),
            touchBottomOffsetDp = (p[KEY_TOUCH_BOTTOM_OFFSET] ?: d.touchBottomOffsetDp).coerceIn(4f, 48f),
            hapticsEnabled = p[KEY_HAPTICS] ?: d.hapticsEnabled,
            buttonLayout = p[KEY_BUTTON_LAYOUT] ?: d.buttonLayout,
            showFpsPill = p[KEY_SHOW_FPS] ?: d.showFpsPill,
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
        p[KEY_AUDIO_VOL] = s.audioMasterVolume
        p[KEY_TOUCH_MODE] = s.touchMode
        p[KEY_TOUCH_OPACITY] = s.touchOpacity
        p[KEY_TOUCH_SCALE] = s.touchScale
        p[KEY_TOUCH_GLASS_GLOW] = s.touchGlassGlow
        p[KEY_TOUCH_BOTTOM_OFFSET] = s.touchBottomOffsetDp
        p[KEY_HAPTICS] = s.hapticsEnabled
        p[KEY_BUTTON_LAYOUT] = s.buttonLayout
        p[KEY_SHOW_FPS] = s.showFpsPill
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
        private val KEY_AUDIO_VOL = floatPreferencesKey("audio_master_volume")
        private val KEY_TOUCH_MODE = intPreferencesKey("touch_mode")
        private val KEY_TOUCH_OPACITY = floatPreferencesKey("touch_opacity")
        private val KEY_TOUCH_SCALE = floatPreferencesKey("touch_scale")
        private val KEY_TOUCH_GLASS_GLOW = floatPreferencesKey("touch_glass_glow")
        private val KEY_TOUCH_BOTTOM_OFFSET = floatPreferencesKey("touch_bottom_offset_dp")
        private val KEY_HAPTICS = booleanPreferencesKey("touch_haptics")
        private val KEY_BUTTON_LAYOUT = intPreferencesKey("touch_button_layout")
        private val KEY_SHOW_FPS = booleanPreferencesKey("hud_show_fps")
        private val KEY_LANGUAGE_TAG = stringPreferencesKey("app_language_tag")
        private val KEY_USE_TRANSLATED_ROM = booleanPreferencesKey("rom_use_translated")
    }
}
