// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.data

import android.content.Context
import androidx.datastore.core.CorruptionException
import androidx.datastore.core.DataStore
import androidx.datastore.core.MultiProcessDataStoreFactory
import androidx.datastore.core.Serializer
import androidx.datastore.core.handlers.ReplaceFileCorruptionHandler
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.catch
import kotlinx.coroutines.flow.first
import org.json.JSONObject
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream

/**
 * Zero-reflection JSON serializer for [Hd2dSettings] used with [MultiProcessDataStoreFactory].
 * Safe across LauncherActivity (main process) and GameActivity (:game process) with POSIX flock
 * synchronization and automatic cross-process change observation.
 */
private fun detectLowEndAdrenoGpu(): Boolean {
    return try {
        val model = File("/sys/class/kgsl/kgsl-3d0/gpu_model").takeIf { it.canRead() }?.readText()?.trim().orEmpty()
        val idx = model.indexOf("Adreno", ignoreCase = true)
        if (idx >= 0) {
            val digits = model.substring(idx + 6).takeWhile { it.isDigit() }.toIntOrNull()
            if (digits != null && digits in 400..619) return true
        }
        val soc = android.os.Build.HARDWARE.lowercase()
        soc.contains("trinket") || soc.contains("bengal") || soc.contains("sm6125")
    } catch (_: Throwable) {
        false
    }
}

private object Hd2dSettingsJsonSerializer : Serializer<Hd2dSettings> {
    override val defaultValue: Hd2dSettings by lazy {
        if (detectLowEndAdrenoGpu()) {
            Hd2dSettings(qualityPreset = Hd2dSettings.PRESET_LIGHT)
        } else {
            Hd2dSettings()
        }
    }

    override suspend fun readFrom(input: InputStream): Hd2dSettings {
        return try {
            val raw = input.readBytes().toString(Charsets.UTF_8).trim()
            if (raw.isEmpty()) defaultValue else decode(JSONObject(raw))
        } catch (err: Exception) {
            throw CorruptionException("Corrupt minish_hd2d_settings.json", err)
        }
    }

    override suspend fun writeTo(t: Hd2dSettings, output: OutputStream) {
        val json = encode(t).toString()
        output.write(json.toByteArray(Charsets.UTF_8))
    }

    private fun JSONObject.optFloat(key: String, fallback: Float): Float {
        if (!has(key) || isNull(key)) return fallback
        val v = optDouble(key, fallback.toDouble())
        return if (v.isNaN() || v.isInfinite()) fallback else v.toFloat()
    }

    private fun decode(j: JSONObject): Hd2dSettings {
        val d = Hd2dSettings()
        val qp = j.optInt("qualityPreset", d.qualityPreset).coerceIn(0, 3)
        val defaultShadowQ = if (qp in 0..2) qp else d.shadowQuality
        return Hd2dSettings(
            renderMode = j.optInt("renderMode", d.renderMode).coerceIn(0, 3),
            qualityPreset = qp,
            internalScale = j.optInt("internalScale", d.internalScale).coerceIn(0, 4),
            shadowsEnabled = j.optBoolean("shadowsEnabled", d.shadowsEnabled),
            shadowQuality = j.optInt("shadowQuality", defaultShadowQ).coerceIn(0, 2),
            contactAoEnabled = j.optBoolean("contactAoEnabled", d.contactAoEnabled),
            lightingEnabled = j.optBoolean("lightingEnabled", d.lightingEnabled),
            bloomEnabled = j.optBoolean("bloomEnabled", d.bloomEnabled),
            normalStrengthObj = j.optFloat("normalStrengthObj", d.normalStrengthObj).coerceIn(0f, 1.5f),
            waterIntensity = j.optFloat("waterIntensity", d.waterIntensity).coerceIn(0f, 1.5f),
            vignetteIntensity = j.optFloat("vignetteIntensity", d.vignetteIntensity).coerceIn(0f, 1.5f),
            particleLimit = j.optInt("particleLimit", d.particleLimit).coerceIn(-1, 160),
            interiorRemasterEnabled = j.optBoolean("interiorRemasterEnabled", d.interiorRemasterEnabled),
            interiorDarkness = j.optFloat("interiorDarkness", d.interiorDarkness).coerceIn(0f, 1f),
            interiorLightStrength = j.optFloat("interiorLightStrength", d.interiorLightStrength).coerceIn(0.3f, 1.8f),
            splitCompareEnabled = j.optBoolean("splitCompareEnabled", d.splitCompareEnabled),
            splitDivider = j.optFloat("splitDivider", d.splitDivider).coerceIn(0.05f, 0.95f),
            cameraPitchDeg = j.optFloat("cameraPitchDeg", d.cameraPitchDeg).coerceIn(38f, 78f),
            cameraFovDeg = j.optFloat("cameraFovDeg", d.cameraFovDeg).coerceIn(12f, 48f),
            cameraZoom = j.optFloat("cameraZoom", d.cameraZoom).coerceIn(0.75f, 1.45f),
            tiltShiftEnabled = j.optBoolean("tiltShiftEnabled", d.tiltShiftEnabled),
            tiltShiftStrength = j.optFloat("tiltShiftStrength", d.tiltShiftStrength).coerceIn(0f, 2f),
            focusBandWidth = j.optFloat("focusBandWidth", d.focusBandWidth).coerceIn(0.14f, 0.44f),
            shadowStrength = j.optFloat("shadowStrength", d.shadowStrength).coerceIn(0f, 1.2f),
            shadowSoftness = j.optFloat("shadowSoftness", d.shadowSoftness).coerceIn(0.6f, 3.2f),
            sunAzimuthDeg = j.optFloat("sunAzimuthDeg", d.sunAzimuthDeg).coerceIn(0f, 360f),
            sunElevationDeg = j.optFloat("sunElevationDeg", d.sunElevationDeg).coerceIn(20f, 70f),
            mirageHeightScale = j.optFloat("mirageHeightScale", d.mirageHeightScale).coerceIn(0.5f, 1.6f),
            contactAoStrength = j.optFloat("contactAoStrength", d.contactAoStrength).coerceIn(0f, 1.5f),
            sunBloomIntensity = j.optFloat("sunBloomIntensity", d.sunBloomIntensity).coerceIn(0f, 1.2f),
            daylightGradingStrength = j.optFloat("daylightGradingStrength", d.daylightGradingStrength).coerceIn(0f, 1.4f),
            ambientIntensity = j.optFloat("ambientIntensity", d.ambientIntensity).coerceIn(0.5f, 1.5f),
            dynamicLightIntensity = j.optFloat("dynamicLightIntensity", d.dynamicLightIntensity).coerceIn(0f, 1.8f),
            cloudShadowStrength = j.optFloat("cloudShadowStrength", d.cloudShadowStrength).coerceIn(0f, 0.6f),
            cloudDriftSpeed = j.optFloat("cloudDriftSpeed", d.cloudDriftSpeed).coerceIn(0f, 2.5f),
            sunRaysIntensity = j.optFloat("sunRaysIntensity", d.sunRaysIntensity).coerceIn(0f, 0.5f),
            lowFogIntensity = j.optFloat("lowFogIntensity", d.lowFogIntensity).coerceIn(0f, 1.5f),
            waterEffectEnabled = j.optBoolean("waterEffectEnabled", d.waterEffectEnabled),
            particlesEnabled = j.optBoolean("particlesEnabled", d.particlesEnabled),
            microTextureStrength = j.optFloat("microTextureStrength", d.microTextureStrength).coerceIn(0f, 1.5f),
            normalStrength = j.optFloat("normalStrength", d.normalStrength).coerceIn(0f, 1.5f),
            windEnabled = j.optBoolean("windEnabled", d.windEnabled),
            windIntensity = j.optInt("windIntensity", d.windIntensity).coerceIn(0, 2),
            dayNightEnabled = j.optBoolean("dayNightEnabled", d.dayNightEnabled),
            dayNightMode = j.optInt("dayNightMode", d.dayNightMode).coerceIn(0, 4),
            dayNightHour = j.optFloat("dayNightHour", d.dayNightHour).coerceIn(0f, 23.95f),
            widescreenMode = j.optInt("widescreenMode", d.widescreenMode).coerceIn(0, 3),
            gameOrientation = j.optInt("gameOrientation", d.gameOrientation).coerceIn(0, 2),
            portraitLayoutMode = j.optInt("portraitLayoutMode", d.portraitLayoutMode).coerceIn(0, 1),
            targetFps = j.optInt("targetFps", d.targetFps),
            vsyncEnabled = j.optBoolean("vsyncEnabled", d.vsyncEnabled),
            gbaColorCorrection = j.optBoolean("gbaColorCorrection", d.gbaColorCorrection),
            screenFilterEnabled = j.optBoolean("screenFilterEnabled", d.screenFilterEnabled),
            screenFilterPreset = j.optInt("screenFilterPreset", d.screenFilterPreset).coerceIn(0, 6),
            screenFilterIntensity = j.optFloat("screenFilterIntensity", d.screenFilterIntensity).coerceIn(0f, 1.5f),
            screenFilterScanlines = j.optFloat("screenFilterScanlines", d.screenFilterScanlines).coerceIn(0f, 1f),
            screenFilterCurvature = j.optFloat("screenFilterCurvature", d.screenFilterCurvature).coerceIn(0f, 0.35f),
            screenFilterLcdGrid = j.optFloat("screenFilterLcdGrid", d.screenFilterLcdGrid).coerceIn(0f, 1f),
            screenFilterSharpness = j.optFloat("screenFilterSharpness", d.screenFilterSharpness).coerceIn(0f, 1f),
            audioMasterVolume = j.optFloat("audioMasterVolume", d.audioMasterVolume).coerceIn(0f, 1f),
            touchMode = j.optInt("touchMode", d.touchMode).coerceIn(0, 2),
            touchOpacity = j.optFloat("touchOpacity", d.touchOpacity).coerceIn(0.25f, 1f),
            touchScale = j.optFloat("touchScale", d.touchScale).coerceIn(0.75f, 1.35f),
            touchGlassGlow = j.optFloat("touchGlassGlow", d.touchGlassGlow).coerceIn(0.20f, 1.40f),
            touchBottomOffsetDp = j.optFloat("touchBottomOffsetDp", d.touchBottomOffsetDp).coerceIn(4f, 48f),
            hapticsEnabled = j.optBoolean("hapticsEnabled", d.hapticsEnabled),
            buttonLayout = j.optInt("buttonLayout", d.buttonLayout).coerceIn(0, 1),
            showFpsPill = j.optBoolean("showFpsPill", d.showFpsPill),
            dpadOffsetX = j.optFloat("dpadOffsetX", d.dpadOffsetX).coerceIn(-220f, 260f),
            dpadOffsetY = j.optFloat("dpadOffsetY", d.dpadOffsetY).coerceIn(-220f, 120f),
            actionOffsetX = j.optFloat("actionOffsetX", d.actionOffsetX).coerceIn(-260f, 220f),
            actionOffsetY = j.optFloat("actionOffsetY", d.actionOffsetY).coerceIn(-220f, 120f),
            menuOffsetX = j.optFloat("menuOffsetX", d.menuOffsetX).coerceIn(-300f, 120f),
            menuOffsetY = j.optFloat("menuOffsetY", d.menuOffsetY).coerceIn(-40f, 260f),
            shortcutsOffsetX = j.optFloat("shortcutsOffsetX", d.shortcutsOffsetX).coerceIn(-260f, 260f),
            shortcutsOffsetY = j.optFloat("shortcutsOffsetY", d.shortcutsOffsetY).coerceIn(-220f, 220f),
            fastForwardMultiplier = j.optInt("fastForwardMultiplier", d.fastForwardMultiplier).coerceIn(2, 3),
            fastForwardHoldMode = j.optBoolean("fastForwardHoldMode", d.fastForwardHoldMode),
            showTouchFastForward = j.optBoolean("showTouchFastForward", d.showTouchFastForward),
            showTouchQuickSaveLoad = j.optBoolean("showTouchQuickSaveLoad", d.showTouchQuickSaveLoad),
            quickStateSlot = j.optInt("quickStateSlot", d.quickStateSlot).coerceIn(1, 3),
            hotkeyFastForward = j.optInt("hotkeyFastForward", d.hotkeyFastForward),
            hotkeyQuickSave = j.optInt("hotkeyQuickSave", d.hotkeyQuickSave),
            hotkeyQuickLoad = j.optInt("hotkeyQuickLoad", d.hotkeyQuickLoad),
            hotkeyOverlay = j.optInt("hotkeyOverlay", d.hotkeyOverlay),
            hotkeyToggleHd2d = j.optInt("hotkeyToggleHd2d", d.hotkeyToggleHd2d),
            languageTag = j.optString("languageTag", d.languageTag),
            gameLanguage = j.optString("gameLanguage", d.gameLanguage),
            useTranslatedRom = j.optBoolean("useTranslatedRom", d.useTranslatedRom),
            autoCheckUpdates = j.optBoolean("autoCheckUpdates", d.autoCheckUpdates),
            ignoredUpdateVersion = j.optString("ignoredUpdateVersion", d.ignoredUpdateVersion),
            lastUpdateCheckMs = j.optLong("lastUpdateCheckMs", d.lastUpdateCheckMs)
        )
    }

    private fun encode(s: Hd2dSettings): JSONObject = JSONObject().apply {
        put("renderMode", s.renderMode)
        put("qualityPreset", s.qualityPreset)
        put("internalScale", s.internalScale)
        put("shadowsEnabled", s.shadowsEnabled)
        put("shadowQuality", s.shadowQuality)
        put("contactAoEnabled", s.contactAoEnabled)
        put("lightingEnabled", s.lightingEnabled)
        put("bloomEnabled", s.bloomEnabled)
        put("normalStrengthObj", s.normalStrengthObj.toDouble())
        put("waterIntensity", s.waterIntensity.toDouble())
        put("vignetteIntensity", s.vignetteIntensity.toDouble())
        put("particleLimit", s.particleLimit)
        put("interiorRemasterEnabled", s.interiorRemasterEnabled)
        put("interiorDarkness", s.interiorDarkness.toDouble())
        put("interiorLightStrength", s.interiorLightStrength.toDouble())
        put("splitCompareEnabled", s.splitCompareEnabled)
        put("splitDivider", s.splitDivider.toDouble())
        put("cameraPitchDeg", s.cameraPitchDeg.toDouble())
        put("cameraFovDeg", s.cameraFovDeg.toDouble())
        put("cameraZoom", s.cameraZoom.toDouble())
        put("tiltShiftEnabled", s.tiltShiftEnabled)
        put("tiltShiftStrength", s.tiltShiftStrength.toDouble())
        put("focusBandWidth", s.focusBandWidth.toDouble())
        put("shadowStrength", s.shadowStrength.toDouble())
        put("shadowSoftness", s.shadowSoftness.toDouble())
        put("sunAzimuthDeg", s.sunAzimuthDeg.toDouble())
        put("sunElevationDeg", s.sunElevationDeg.toDouble())
        put("mirageHeightScale", s.mirageHeightScale.toDouble())
        put("contactAoStrength", s.contactAoStrength.toDouble())
        put("sunBloomIntensity", s.sunBloomIntensity.toDouble())
        put("daylightGradingStrength", s.daylightGradingStrength.toDouble())
        put("ambientIntensity", s.ambientIntensity.toDouble())
        put("dynamicLightIntensity", s.dynamicLightIntensity.toDouble())
        put("cloudShadowStrength", s.cloudShadowStrength.toDouble())
        put("cloudDriftSpeed", s.cloudDriftSpeed.toDouble())
        put("sunRaysIntensity", s.sunRaysIntensity.toDouble())
        put("lowFogIntensity", s.lowFogIntensity.toDouble())
        put("waterEffectEnabled", s.waterEffectEnabled)
        put("particlesEnabled", s.particlesEnabled)
        put("microTextureStrength", s.microTextureStrength.toDouble())
        put("normalStrength", s.normalStrength.toDouble())
        put("windEnabled", s.windEnabled)
        put("windIntensity", s.windIntensity)
        put("dayNightEnabled", s.dayNightEnabled)
        put("dayNightMode", s.dayNightMode)
        put("dayNightHour", s.dayNightHour.toDouble())
        put("widescreenMode", s.widescreenMode)
        put("gameOrientation", s.gameOrientation)
        put("portraitLayoutMode", s.portraitLayoutMode)
        put("targetFps", s.targetFps)
        put("vsyncEnabled", s.vsyncEnabled)
        put("gbaColorCorrection", s.gbaColorCorrection)
        put("screenFilterEnabled", s.screenFilterEnabled)
        put("screenFilterPreset", s.screenFilterPreset)
        put("screenFilterIntensity", s.screenFilterIntensity.toDouble())
        put("screenFilterScanlines", s.screenFilterScanlines.toDouble())
        put("screenFilterCurvature", s.screenFilterCurvature.toDouble())
        put("screenFilterLcdGrid", s.screenFilterLcdGrid.toDouble())
        put("screenFilterSharpness", s.screenFilterSharpness.toDouble())
        put("audioMasterVolume", s.audioMasterVolume.toDouble())
        put("touchMode", s.touchMode)
        put("touchOpacity", s.touchOpacity.toDouble())
        put("touchScale", s.touchScale.toDouble())
        put("touchGlassGlow", s.touchGlassGlow.toDouble())
        put("touchBottomOffsetDp", s.touchBottomOffsetDp.toDouble())
        put("hapticsEnabled", s.hapticsEnabled)
        put("buttonLayout", s.buttonLayout)
        put("showFpsPill", s.showFpsPill)
        put("dpadOffsetX", s.dpadOffsetX.toDouble())
        put("dpadOffsetY", s.dpadOffsetY.toDouble())
        put("actionOffsetX", s.actionOffsetX.toDouble())
        put("actionOffsetY", s.actionOffsetY.toDouble())
        put("menuOffsetX", s.menuOffsetX.toDouble())
        put("menuOffsetY", s.menuOffsetY.toDouble())
        put("shortcutsOffsetX", s.shortcutsOffsetX.toDouble())
        put("shortcutsOffsetY", s.shortcutsOffsetY.toDouble())
        put("fastForwardMultiplier", s.fastForwardMultiplier)
        put("fastForwardHoldMode", s.fastForwardHoldMode)
        put("showTouchFastForward", s.showTouchFastForward)
        put("showTouchQuickSaveLoad", s.showTouchQuickSaveLoad)
        put("quickStateSlot", s.quickStateSlot)
        put("hotkeyFastForward", s.hotkeyFastForward)
        put("hotkeyQuickSave", s.hotkeyQuickSave)
        put("hotkeyQuickLoad", s.hotkeyQuickLoad)
        put("hotkeyOverlay", s.hotkeyOverlay)
        put("hotkeyToggleHd2d", s.hotkeyToggleHd2d)
        put("languageTag", s.languageTag)
        put("gameLanguage", s.gameLanguage)
        put("useTranslatedRom", s.useTranslatedRom)
        put("autoCheckUpdates", s.autoCheckUpdates)
        put("ignoredUpdateVersion", s.ignoredUpdateVersion)
        put("lastUpdateCheckMs", s.lastUpdateCheckMs)
    }
}

class SettingsRepository private constructor(private val dataStore: DataStore<Hd2dSettings>) {

    val settingsFlow: Flow<Hd2dSettings> = dataStore.data
        .catch { err ->
            if (err is IOException) emit(Hd2dSettings()) else throw err
        }

    suspend fun current(): Hd2dSettings = settingsFlow.first()

    suspend fun save(settings: Hd2dSettings) {
        dataStore.updateData { settings }
    }

    suspend fun update(transform: (Hd2dSettings) -> Hd2dSettings): Hd2dSettings {
        return dataStore.updateData { current -> transform(current) }
    }

    companion object {
        @Volatile
        private var instance: SettingsRepository? = null

        fun getInstance(context: Context): SettingsRepository {
            return instance ?: synchronized(this) {
                instance ?: run {
                    val appCtx = context.applicationContext
                    val storeDir = File(appCtx.filesDir, "datastore").apply { mkdirs() }
                    val store = MultiProcessDataStoreFactory.create(
                        serializer = Hd2dSettingsJsonSerializer,
                        corruptionHandler = ReplaceFileCorruptionHandler { Hd2dSettings() },
                        scope = CoroutineScope(Dispatchers.IO + SupervisorJob()),
                        produceFile = { File(storeDir, "minish_hd2d_settings.json") }
                    )
                    SettingsRepository(store)
                }.also { instance = it }
            }
        }
    }
}
