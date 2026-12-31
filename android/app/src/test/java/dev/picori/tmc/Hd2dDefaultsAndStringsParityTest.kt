// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc

import dev.picori.tmc.data.Hd2dSettings
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import javax.xml.parsers.DocumentBuilderFactory

class Hd2dDefaultsAndStringsParityTest {

    @Test
    fun frozenLaunchCalibrationDefaultsMatchVisualContract() {
        val d = Hd2dSettings()
        assertEquals(Hd2dSettings.RENDER_MODE_MIRAGE, d.renderMode)
        assertEquals(Hd2dSettings.PRESET_BALANCED, d.qualityPreset)
        assertEquals(73.0f, d.cameraPitchDeg, 0.001f)
        assertEquals(14.0f, d.cameraFovDeg, 0.001f)
        assertTrue(d.tiltShiftEnabled)
        assertEquals(0.62f, d.tiltShiftStrength, 0.001f)
        assertEquals(0.34f, d.focusBandWidth, 0.001f)
        assertEquals(0.82f, d.shadowStrength, 0.001f)
        assertEquals(1.45f, d.shadowSoftness, 0.001f)
        assertEquals(33.0f, d.sunAzimuthDeg, 0.001f)
        assertEquals(42.0f, d.sunElevationDeg, 0.001f)
        assertEquals(1.05f, d.mirageHeightScale, 0.001f)
        assertEquals(0.85f, d.contactAoStrength, 0.001f)
        assertEquals(0.28f, d.sunBloomIntensity, 0.001f)
        assertEquals(0.65f, d.daylightGradingStrength, 0.001f)
        assertEquals(Hd2dSettings.FPS_AUTO, d.targetFps)
        assertTrue(d.vsyncEnabled)
        assertTrue(d.gbaColorCorrection)
        assertEquals(false, d.screenFilterEnabled)
        assertEquals(Hd2dSettings.FILTER_NONE, d.screenFilterPreset)
        assertEquals(0.85f, d.screenFilterIntensity, 0.001f)
        assertEquals(0.86f, d.ambientIntensity, 0.001f)
        assertEquals(0.82f, d.dynamicLightIntensity, 0.001f)
        assertEquals(0.34f, d.cloudShadowStrength, 0.001f)
        assertEquals(1.45f, d.cloudDriftSpeed, 0.001f)
        assertEquals(0.18f, d.sunRaysIntensity, 0.001f)
        assertEquals(0.75f, d.lowFogIntensity, 0.001f)
        assertTrue(d.waterEffectEnabled)
        assertTrue(d.particlesEnabled)
        assertEquals(0.85f, d.microTextureStrength, 0.001f)
        assertEquals(0.80f, d.normalStrength, 0.001f)
    }

    @Test
    fun resetVisualToLaunchCalibrationPreservesLanguageAndControls() {
        val customized = Hd2dSettings(
            renderMode = Hd2dSettings.RENDER_MODE_ORIGINAL,
            tiltShiftEnabled = false,
            tiltShiftStrength = 1.75f,
            focusBandWidth = 0.36f,
            cloudShadowStrength = 0.0f,
            sunRaysIntensity = 0.0f,
            cameraPitchDeg = 48.0f,
            targetFps = 120,
            vsyncEnabled = false,
            screenFilterEnabled = true,
            screenFilterPreset = Hd2dSettings.FILTER_CRT_COMPOSITE,
            languageTag = Hd2dSettings.LANG_PT_BR,
            buttonLayout = Hd2dSettings.LAYOUT_XBOX,
            useTranslatedRom = false
        )
        // Disabling Tilt-Shift preserves saved slider values for re-enabling
        assertEquals(1.75f, customized.tiltShiftStrength, 0.001f)
        assertEquals(0.36f, customized.focusBandWidth, 0.001f)

        val restored = customized.resetVisualToLaunchCalibration()

        assertEquals(Hd2dSettings.RENDER_MODE_MIRAGE, restored.renderMode)
        assertTrue(restored.tiltShiftEnabled)
        assertEquals(0.62f, restored.tiltShiftStrength, 0.001f)
        assertEquals(0.34f, restored.focusBandWidth, 0.001f)
        assertEquals(0.34f, restored.cloudShadowStrength, 0.001f)
        assertEquals(0.18f, restored.sunRaysIntensity, 0.001f)
        assertEquals(73.0f, restored.cameraPitchDeg, 0.001f)
        assertEquals(false, restored.screenFilterEnabled)
        assertEquals(Hd2dSettings.FILTER_NONE, restored.screenFilterPreset)
        // Non-visual & performance preferences stay untouched
        assertEquals(120, restored.targetFps)
        assertEquals(false, restored.vsyncEnabled)
        assertEquals(Hd2dSettings.LANG_PT_BR, restored.languageTag)
        assertEquals(Hd2dSettings.LAYOUT_XBOX, restored.buttonLayout)
        assertEquals(false, restored.useTranslatedRom)
    }

    @Test
    fun resetTouchPositionsZeroesOffsetsWithoutTouchingHotkeys() {
        val dragged = Hd2dSettings(
            dpadOffsetX = 42f,
            dpadOffsetY = -18f,
            actionOffsetX = -30f,
            actionOffsetY = 12f,
            menuOffsetX = 8f,
            menuOffsetY = 20f,
            shortcutsOffsetX = -14f,
            shortcutsOffsetY = 9f,
            fastForwardMultiplier = 3,
            hotkeyFastForward = NativeBridge.HOTKEY_Y
        )
        val reset = dragged.resetTouchPositions()
        assertEquals(0f, reset.dpadOffsetX, 0.001f)
        assertEquals(0f, reset.dpadOffsetY, 0.001f)
        assertEquals(0f, reset.actionOffsetX, 0.001f)
        assertEquals(0f, reset.actionOffsetY, 0.001f)
        assertEquals(0f, reset.menuOffsetX, 0.001f)
        assertEquals(0f, reset.menuOffsetY, 0.001f)
        assertEquals(0f, reset.shortcutsOffsetX, 0.001f)
        assertEquals(0f, reset.shortcutsOffsetY, 0.001f)
        assertEquals(3, reset.fastForwardMultiplier)
        assertEquals(NativeBridge.HOTKEY_Y, reset.hotkeyFastForward)
    }

    @Test
    fun allFourLocaleStringFilesHave100PercentKeyParity() {
        val resRoot = File("src/main/res")
        assertTrue("Expected resRoot at ${resRoot.absolutePath}", resRoot.isDirectory)

        val enKeys = readStringKeys(File(resRoot, "values/strings.xml"))
        val ptBrKeys = readStringKeys(File(resRoot, "values-pt-rBR/strings.xml"))
        val ptKeys = readStringKeys(File(resRoot, "values-pt/strings.xml"))
        val esKeys = readStringKeys(File(resRoot, "values-es/strings.xml"))

        assertTrue("Expected >= 100 string keys in values/strings.xml", enKeys.size >= 100)
        assertEquals("values-pt-rBR missing/extra keys vs EN", enKeys, ptBrKeys)
        assertEquals("values-pt missing/extra keys vs EN", enKeys, ptKeys)
        assertEquals("values-es missing/extra keys vs EN", enKeys, esKeys)
    }

    private fun readStringKeys(file: File): Set<String> {
        assertTrue("Missing strings file: ${file.absolutePath}", file.isFile)
        val doc = DocumentBuilderFactory.newInstance().newDocumentBuilder().parse(file)
        val nodes = doc.getElementsByTagName("string")
        val keys = linkedSetOf<String>()
        for (i in 0 until nodes.length) {
            val name = nodes.item(i).attributes.getNamedItem("name")?.nodeValue
            if (!name.isNullOrBlank()) keys.add(name)
        }
        return keys
    }
}
