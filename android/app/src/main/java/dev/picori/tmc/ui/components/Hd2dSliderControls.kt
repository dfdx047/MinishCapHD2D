// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.ui.components

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.ExpandLess
import androidx.compose.material.icons.rounded.ExpandMore
import androidx.compose.material.icons.rounded.OpenWith
import androidx.compose.material.icons.rounded.RestartAlt
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import dev.picori.tmc.NativeBridge
import dev.picori.tmc.R
import dev.picori.tmc.data.Hd2dSettings
import dev.picori.tmc.ui.theme.ZeldaColors
import dev.picori.tmc.ui.theme.safeAlpha
import java.util.Locale

@Composable
fun ZeldaSectionCard(
    title: String,
    initiallyExpanded: Boolean = true,
    compact: Boolean = false,
    content: @Composable () -> Unit
) {
    var expanded by rememberSaveable(title) { mutableStateOf(initiallyExpanded) }
    val cardShape = RoundedCornerShape(14.dp)

    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = cardShape,
        color = ZeldaColors.SurfaceCard.safeAlpha(if (compact) 0.78f else 0.94f),
        border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.28f))
    ) {
        Column(modifier = Modifier.fillMaxWidth()) {
            val headerShape = RoundedCornerShape(topStart = 14.dp, topEnd = 14.dp)
            var headerFocused by remember { mutableStateOf(false) }
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .defaultMinSize(minHeight = 48.dp)
                    .clip(headerShape)
                    .then(
                        if (headerFocused) Modifier.border(1.8.dp, ZeldaColors.PicoriGoldBright, headerShape)
                        else Modifier
                    )
                    .onFocusChanged { headerFocused = it.isFocused }
                    .clickable { expanded = !expanded }
                    .padding(horizontal = 14.dp, vertical = 10.dp),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(
                    text = title,
                    style = MaterialTheme.typography.titleMedium,
                    color = ZeldaColors.PicoriGoldBright
                )
                Icon(
                    imageVector = if (expanded) Icons.Rounded.ExpandLess else Icons.Rounded.ExpandMore,
                    contentDescription = null,
                    tint = ZeldaColors.PicoriGold
                )
            }
            AnimatedVisibility(visible = expanded) {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(start = 14.dp, end = 14.dp, bottom = 12.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    content()
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun ZeldaChoiceRow(
    options: List<Pair<Int, String>>,
    selectedValue: Int,
    onSelected: (Int) -> Unit
) {
    FlowRow(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp)
    ) {
        options.forEach { (id, label) ->
            val selected = id == selectedValue
            val pillShape = RoundedCornerShape(10.dp)
            var focused by remember { mutableStateOf(false) }
            Box(
                modifier = Modifier
                    .defaultMinSize(minHeight = 48.dp)
                    .clip(pillShape)
                    .background(
                        if (selected) ZeldaColors.HyruleEmerald.safeAlpha(0.22f)
                        else ZeldaColors.ForestDeep.safeAlpha(0.75f)
                    )
                    .border(
                        BorderStroke(
                            width = if (focused) 2.dp else if (selected) 1.dp else 0.dp,
                            color = when {
                                focused -> ZeldaColors.PicoriGoldBright
                                selected -> ZeldaColors.HyruleEmerald.safeAlpha(0.55f)
                                else -> Color.Transparent
                            }
                        ),
                        pillShape
                    )
                    .onFocusChanged { focused = it.isFocused }
                    .clickable { onSelected(id) }
                    .padding(horizontal = 12.dp, vertical = 10.dp),
                contentAlignment = Alignment.Center
            ) {
                Text(
                    text = label,
                    style = MaterialTheme.typography.labelLarge,
                    color = if (selected) ZeldaColors.HyruleEmerald else ZeldaColors.TextSecondary
                )
            }
        }
    }
}

@Composable
fun ZeldaLabeledSlider(
    label: String,
    value: Float,
    valueRange: ClosedFloatingPointRange<Float>,
    valueFormat: String = "%.2f",
    displayMultiplier: Float = 1f,
    enabled: Boolean = true,
    onValueChange: (Float) -> Unit
) {
    Column(modifier = Modifier.fillMaxWidth()) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = label,
                style = MaterialTheme.typography.bodyMedium,
                color = if (enabled) ZeldaColors.TextPrimary else ZeldaColors.TextSecondary.safeAlpha(0.55f)
            )
            Text(
                text = String.format(Locale.US, valueFormat, value * displayMultiplier),
                style = MaterialTheme.typography.labelLarge,
                color = if (enabled) ZeldaColors.PicoriGoldBright else ZeldaColors.TextSecondary.safeAlpha(0.55f)
            )
        }
        Slider(
            value = value.coerceIn(valueRange.start, valueRange.endInclusive),
            onValueChange = onValueChange,
            valueRange = valueRange,
            enabled = enabled,
            colors = SliderDefaults.colors(
                thumbColor = ZeldaColors.PicoriGoldBright,
                activeTrackColor = ZeldaColors.HyruleEmerald,
                inactiveTrackColor = ZeldaColors.ForestDeep
            )
        )
    }
}

@Composable
fun ZeldaLabeledSwitch(
    label: String,
    checked: Boolean,
    subtitle: String? = null,
    onCheckedChange: (Boolean) -> Unit
) {
    val shape = RoundedCornerShape(10.dp)
    var focused by remember { mutableStateOf(false) }
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .defaultMinSize(minHeight = 48.dp)
            .clip(shape)
            .then(
                if (focused) Modifier.border(1.8.dp, ZeldaColors.PicoriGoldBright, shape)
                else Modifier
            )
            .onFocusChanged { focused = it.isFocused }
            .clickable { onCheckedChange(!checked) }
            .padding(horizontal = 4.dp, vertical = 4.dp),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically
    ) {
        Column(modifier = Modifier.weight(1f).padding(end = 10.dp)) {
            Text(
                text = label,
                style = MaterialTheme.typography.bodyMedium,
                color = ZeldaColors.TextPrimary
            )
            if (subtitle != null) {
                Text(
                    text = subtitle,
                    style = MaterialTheme.typography.labelMedium,
                    color = ZeldaColors.TextSecondary
                )
            }
        }
        Switch(
            checked = checked,
            onCheckedChange = onCheckedChange,
            colors = SwitchDefaults.colors(
                checkedThumbColor = ZeldaColors.ForestDeep,
                checkedTrackColor = ZeldaColors.HyruleEmerald,
                uncheckedThumbColor = ZeldaColors.TextSecondary,
                uncheckedTrackColor = ZeldaColors.ForestDeep
            )
        )
    }
}

@Composable
private fun SectionResetLink(onClick: () -> Unit) {
    OutlinedButton(
        onClick = onClick,
        modifier = Modifier.defaultMinSize(minHeight = 36.dp),
        shape = RoundedCornerShape(8.dp),
        border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.35f)),
        colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.PicoriGold)
    ) {
        Icon(
            imageVector = Icons.Rounded.RestartAlt,
            contentDescription = null,
            modifier = Modifier.padding(end = 6.dp)
        )
        Text(
            text = stringResource(R.string.action_reset_section),
            style = MaterialTheme.typography.labelMedium
        )
    }
}

/**
 * Full suite of HD-2D & Diorama Mirage graphics + display/audio sliders and toggles.
 * Any manual visual edit automatically switches qualityPreset to PRESET_CUSTOM while
 * selecting Light / Balanced / Maximum populates every calibrated knob atomically.
 */
@Composable
fun Hd2dGraphicsControlsList(
    settings: Hd2dSettings,
    compact: Boolean,
    onUpdate: (Hd2dSettings) -> Unit,
    onResetVisualDefaults: () -> Unit
) {
    val d = remember { Hd2dSettings() }
    fun customEdit(transform: (Hd2dSettings) -> Hd2dSettings) {
        onUpdate(transform(settings).copy(qualityPreset = Hd2dSettings.PRESET_CUSTOM))
    }

    // 1. Render Mode & Quality Preset (Light / Balanced / Maximum / Custom)
    ZeldaSectionCard(
        title = stringResource(R.string.sec_mode_preset),
        initiallyExpanded = true,
        compact = compact
    ) {
        ZeldaChoiceRow(
            options = listOf(
                Hd2dSettings.RENDER_MODE_MIRAGE to stringResource(R.string.mode_mirage),
                Hd2dSettings.RENDER_MODE_DIORAMA_25D to stringResource(R.string.mode_diorama_25d),
                Hd2dSettings.RENDER_MODE_FLAT_HD2D to stringResource(R.string.mode_flat_hd2d),
                Hd2dSettings.RENDER_MODE_ORIGINAL to stringResource(R.string.mode_original)
            ),
            selectedValue = settings.renderMode,
            onSelected = { onUpdate(settings.copy(renderMode = it)) }
        )
        Spacer(modifier = Modifier.height(4.dp))
        ZeldaChoiceRow(
            options = listOf(
                Hd2dSettings.PRESET_LIGHT to stringResource(R.string.preset_light),
                Hd2dSettings.PRESET_BALANCED to stringResource(R.string.preset_balanced),
                Hd2dSettings.PRESET_MAXIMUM to stringResource(R.string.preset_maximum),
                Hd2dSettings.PRESET_CUSTOM to stringResource(R.string.preset_custom)
            ),
            selectedValue = settings.qualityPreset,
            onSelected = { chosen ->
                if (chosen == Hd2dSettings.PRESET_CUSTOM) {
                    onUpdate(settings.copy(qualityPreset = Hd2dSettings.PRESET_CUSTOM))
                } else {
                    onUpdate(settings.applyQualityPreset(chosen))
                }
            }
        )
    }

    // 1b. Resolution & Crispness (Internal Scale Multiplier)
    ZeldaSectionCard(
        title = stringResource(R.string.sec_resolution_crisp),
        initiallyExpanded = false,
        compact = compact
    ) {
        Text(
            text = stringResource(R.string.internal_scale_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                0 to stringResource(R.string.scale_auto),
                1 to "1×",
                2 to "2×",
                3 to "3×",
                4 to "4×"
            ),
            selectedValue = settings.internalScale,
            onSelected = { scale -> customEdit { it.copy(internalScale = scale) } }
        )
        SectionResetLink { onUpdate(settings.copy(internalScale = d.internalScale)) }
    }

    // 2. Camera & Tilt-Shift
    val has3dCamera = settings.renderMode == Hd2dSettings.RENDER_MODE_MIRAGE ||
        settings.renderMode == Hd2dSettings.RENDER_MODE_DIORAMA_25D
    ZeldaSectionCard(
        title = stringResource(R.string.sec_camera_dof),
        initiallyExpanded = !compact,
        compact = compact
    ) {
        if (!has3dCamera) {
            Surface(
                modifier = Modifier.fillMaxWidth(),
                shape = RoundedCornerShape(10.dp),
                color = ZeldaColors.ForestDeep.safeAlpha(0.85f),
                border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.35f))
            ) {
                Text(
                    text = stringResource(R.string.camera_3d_mode_hint),
                    style = MaterialTheme.typography.labelMedium,
                    color = ZeldaColors.PicoriGoldBright,
                    modifier = Modifier.padding(horizontal = 10.dp, vertical = 8.dp)
                )
            }
        }
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_camera_pitch),
            value = settings.cameraPitchDeg,
            valueRange = 38f..78f,
            valueFormat = "%.0f°",
            enabled = has3dCamera,
            onValueChange = { v -> customEdit { it.copy(cameraPitchDeg = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_camera_fov),
            value = settings.cameraFovDeg,
            valueRange = 12f..48f,
            valueFormat = "%.0f°",
            enabled = has3dCamera,
            onValueChange = { v -> customEdit { it.copy(cameraFovDeg = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_camera_zoom),
            value = settings.cameraZoom,
            valueRange = 0.75f..1.45f,
            valueFormat = "%.2f×",
            enabled = has3dCamera,
            onValueChange = { v -> customEdit { it.copy(cameraZoom = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_mirage_height),
            value = settings.mirageHeightScale,
            valueRange = 0.5f..1.6f,
            enabled = has3dCamera,
            onValueChange = { v -> customEdit { it.copy(mirageHeightScale = v) } }
        )
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_tilt_shift),
            checked = settings.tiltShiftEnabled,
            onCheckedChange = { v -> customEdit { it.copy(tiltShiftEnabled = v) } }
        )
        AnimatedVisibility(visible = settings.tiltShiftEnabled) {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_tilt_shift),
                    value = settings.tiltShiftStrength,
                    valueRange = 0f..2.0f,
                    onValueChange = { v -> customEdit { it.copy(tiltShiftStrength = v) } }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_focus_band),
                    value = settings.focusBandWidth,
                    valueRange = 0.14f..0.44f,
                    onValueChange = { v -> customEdit { it.copy(focusBandWidth = v) } }
                )
            }
        }
        SectionResetLink {
            onUpdate(
                settings.copy(
                    cameraPitchDeg = d.cameraPitchDeg,
                    cameraFovDeg = d.cameraFovDeg,
                    cameraZoom = d.cameraZoom,
                    mirageHeightScale = d.mirageHeightScale,
                    tiltShiftEnabled = d.tiltShiftEnabled,
                    tiltShiftStrength = d.tiltShiftStrength,
                    focusBandWidth = d.focusBandWidth
                )
            )
        }
    }

    // 3. Shadows & Contact AO
    ZeldaSectionCard(
        title = stringResource(R.string.sec_shadows_mirage),
        initiallyExpanded = !compact,
        compact = compact
    ) {
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_shadows),
            checked = settings.shadowsEnabled,
            onCheckedChange = { v -> customEdit { it.copy(shadowsEnabled = v) } }
        )
        AnimatedVisibility(visible = settings.shadowsEnabled) {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(
                    text = stringResource(R.string.shadow_quality_label),
                    style = MaterialTheme.typography.labelLarge,
                    color = ZeldaColors.TextSecondary
                )
                ZeldaChoiceRow(
                    options = listOf(
                        Hd2dSettings.PRESET_LIGHT to "512",
                        Hd2dSettings.PRESET_BALANCED to "1024",
                        Hd2dSettings.PRESET_MAXIMUM to "2048"
                    ),
                    selectedValue = settings.shadowQuality,
                    onSelected = { q -> customEdit { it.copy(shadowQuality = q) } }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_shadow_strength),
                    value = settings.shadowStrength,
                    valueRange = 0f..1.2f,
                    onValueChange = { v -> customEdit { it.copy(shadowStrength = v) } }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_shadow_softness),
                    value = settings.shadowSoftness,
                    valueRange = 0.6f..3.2f,
                    onValueChange = { v -> customEdit { it.copy(shadowSoftness = v) } }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_sun_azimuth),
                    value = settings.sunAzimuthDeg,
                    valueRange = 0f..360f,
                    valueFormat = "%.0f°",
                    onValueChange = { v -> customEdit { it.copy(sunAzimuthDeg = v) } }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_sun_elevation),
                    value = settings.sunElevationDeg,
                    valueRange = 20f..70f,
                    valueFormat = "%.1f°",
                    onValueChange = { v -> customEdit { it.copy(sunElevationDeg = v) } }
                )
            }
        }
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_contact_ao),
            checked = settings.contactAoEnabled,
            onCheckedChange = { v -> customEdit { it.copy(contactAoEnabled = v) } }
        )
        AnimatedVisibility(visible = settings.contactAoEnabled) {
            ZeldaLabeledSlider(
                label = stringResource(R.string.slider_contact_ao),
                value = settings.contactAoStrength,
                valueRange = 0f..1.5f,
                onValueChange = { v -> customEdit { it.copy(contactAoStrength = v) } }
            )
        }
        SectionResetLink {
            onUpdate(
                settings.copy(
                    shadowsEnabled = d.shadowsEnabled,
                    shadowQuality = d.shadowQuality,
                    shadowStrength = d.shadowStrength,
                    shadowSoftness = d.shadowSoftness,
                    sunAzimuthDeg = d.sunAzimuthDeg,
                    sunElevationDeg = d.sunElevationDeg,
                    contactAoEnabled = d.contactAoEnabled,
                    contactAoStrength = d.contactAoStrength
                )
            )
        }
    }

    // 4. Lighting, Reliefs & Selective Bloom
    ZeldaSectionCard(
        title = stringResource(R.string.sec_sun_bloom),
        initiallyExpanded = false,
        compact = compact
    ) {
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_dynamic_lighting),
            checked = settings.lightingEnabled,
            onCheckedChange = { v -> customEdit { it.copy(lightingEnabled = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_ambient),
            value = settings.ambientIntensity,
            valueRange = 0.5f..1.5f,
            onValueChange = { v -> customEdit { it.copy(ambientIntensity = v) } }
        )
        AnimatedVisibility(visible = settings.lightingEnabled) {
            ZeldaLabeledSlider(
                label = stringResource(R.string.slider_dynamic_light),
                value = settings.dynamicLightIntensity,
                valueRange = 0f..1.8f,
                onValueChange = { v -> customEdit { it.copy(dynamicLightIntensity = v) } }
            )
        }
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_bloom),
            checked = settings.bloomEnabled,
            onCheckedChange = { v -> customEdit { it.copy(bloomEnabled = v) } }
        )
        AnimatedVisibility(visible = settings.bloomEnabled) {
            ZeldaLabeledSlider(
                label = stringResource(R.string.slider_sun_bloom),
                value = settings.sunBloomIntensity,
                valueRange = 0f..1.2f,
                onValueChange = { v -> customEdit { it.copy(sunBloomIntensity = v) } }
            )
        }
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_daylight_grading),
            value = settings.daylightGradingStrength,
            valueRange = 0f..1.4f,
            onValueChange = { v -> customEdit { it.copy(daylightGradingStrength = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_micro_tex),
            value = settings.microTextureStrength,
            valueRange = 0f..1.5f,
            onValueChange = { v -> customEdit { it.copy(microTextureStrength = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_normal_strength),
            value = settings.normalStrength,
            valueRange = 0f..1.5f,
            onValueChange = { v -> customEdit { it.copy(normalStrength = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_normal_obj),
            value = settings.normalStrengthObj,
            valueRange = 0f..1.5f,
            onValueChange = { v -> customEdit { it.copy(normalStrengthObj = v) } }
        )
        SectionResetLink {
            onUpdate(
                settings.copy(
                    lightingEnabled = d.lightingEnabled,
                    ambientIntensity = d.ambientIntensity,
                    dynamicLightIntensity = d.dynamicLightIntensity,
                    bloomEnabled = d.bloomEnabled,
                    sunBloomIntensity = d.sunBloomIntensity,
                    daylightGradingStrength = d.daylightGradingStrength,
                    microTextureStrength = d.microTextureStrength,
                    normalStrength = d.normalStrength,
                    normalStrengthObj = d.normalStrengthObj
                )
            )
        }
    }

    // 5. Water, Atmosphere & HD Particles
    ZeldaSectionCard(
        title = stringResource(R.string.sec_water_particles),
        initiallyExpanded = false,
        compact = compact
    ) {
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_water),
            checked = settings.waterEffectEnabled,
            onCheckedChange = { v -> customEdit { it.copy(waterEffectEnabled = v) } }
        )
        AnimatedVisibility(visible = settings.waterEffectEnabled) {
            ZeldaLabeledSlider(
                label = stringResource(R.string.slider_water_intensity),
                value = settings.waterIntensity,
                valueRange = 0f..1.5f,
                onValueChange = { v -> customEdit { it.copy(waterIntensity = v) } }
            )
        }
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_cloud_strength),
            value = settings.cloudShadowStrength,
            valueRange = 0f..0.6f,
            onValueChange = { v -> customEdit { it.copy(cloudShadowStrength = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_cloud_drift),
            value = settings.cloudDriftSpeed,
            valueRange = 0f..2.5f,
            onValueChange = { v -> customEdit { it.copy(cloudDriftSpeed = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_sun_rays),
            value = settings.sunRaysIntensity,
            valueRange = 0f..0.5f,
            onValueChange = { v -> customEdit { it.copy(sunRaysIntensity = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_low_fog),
            value = settings.lowFogIntensity,
            valueRange = 0f..1.5f,
            onValueChange = { v -> customEdit { it.copy(lowFogIntensity = v) } }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_vignette),
            value = settings.vignetteIntensity,
            valueRange = 0f..1.5f,
            onValueChange = { v -> customEdit { it.copy(vignetteIntensity = v) } }
        )
        Text(
            text = stringResource(R.string.particle_limit_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                0 to stringResource(R.string.particles_off),
                32 to "32",
                64 to "64",
                96 to "96",
                128 to "128",
                160 to "160",
                -1 to stringResource(R.string.scale_auto)
            ),
            selectedValue = if (!settings.particlesEnabled) 0 else settings.particleLimit,
            onSelected = { lim ->
                customEdit {
                    it.copy(
                        particlesEnabled = (lim != 0),
                        particleLimit = lim
                    )
                }
            }
        )
        SectionResetLink {
            onUpdate(
                settings.copy(
                    waterEffectEnabled = d.waterEffectEnabled,
                    waterIntensity = d.waterIntensity,
                    cloudShadowStrength = d.cloudShadowStrength,
                    cloudDriftSpeed = d.cloudDriftSpeed,
                    sunRaysIntensity = d.sunRaysIntensity,
                    lowFogIntensity = d.lowFogIntensity,
                    vignetteIntensity = d.vignetteIntensity,
                    particlesEnabled = d.particlesEnabled,
                    particleLimit = d.particleLimit
                )
            )
        }
    }

    // 6b. Living World: Intermittent Gusting Wind & Full 24-min Day/Night Cycle
    ZeldaSectionCard(
        title = stringResource(R.string.sec_living_world),
        initiallyExpanded = false,
        compact = compact
    ) {
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_wind),
            subtitle = stringResource(R.string.toggle_wind_sub),
            checked = settings.windEnabled,
            onCheckedChange = { onUpdate(settings.copy(windEnabled = it)) }
        )
        AnimatedVisibility(visible = settings.windEnabled) {
            Column(
                modifier = Modifier.fillMaxWidth(),
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                Text(
                    text = stringResource(R.string.wind_intensity_label),
                    style = MaterialTheme.typography.labelLarge,
                    color = ZeldaColors.TextSecondary
                )
                ZeldaChoiceRow(
                    options = listOf(
                        Hd2dSettings.WIND_SUBTLE to stringResource(R.string.wind_subtle),
                        Hd2dSettings.WIND_NORMAL to stringResource(R.string.wind_normal),
                        Hd2dSettings.WIND_STRONG to stringResource(R.string.wind_strong)
                    ),
                    selectedValue = settings.windIntensity,
                    onSelected = { onUpdate(settings.copy(windIntensity = it)) }
                )
            }
        }
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_day_night),
            subtitle = stringResource(R.string.toggle_day_night_sub),
            checked = settings.dayNightEnabled,
            onCheckedChange = { onUpdate(settings.copy(dayNightEnabled = it)) }
        )
        AnimatedVisibility(visible = settings.dayNightEnabled) {
            Column(
                modifier = Modifier.fillMaxWidth(),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Text(
                    text = stringResource(R.string.day_duration_label),
                    style = MaterialTheme.typography.labelLarge,
                    color = ZeldaColors.TextSecondary
                )
                ZeldaChoiceRow(
                    options = listOf(
                        Hd2dSettings.DAY_NIGHT_12M to stringResource(R.string.day_dur_12m),
                        Hd2dSettings.DAY_NIGHT_24M to stringResource(R.string.day_dur_24m),
                        Hd2dSettings.DAY_NIGHT_48M to stringResource(R.string.day_dur_48m),
                        Hd2dSettings.DAY_NIGHT_SYSTEM to stringResource(R.string.day_dur_system),
                        Hd2dSettings.DAY_NIGHT_FIXED to stringResource(R.string.day_dur_fixed)
                    ),
                    selectedValue = settings.dayNightMode,
                    onSelected = { onUpdate(settings.copy(dayNightMode = it)) }
                )
                if (settings.dayNightMode == Hd2dSettings.DAY_NIGHT_FIXED) {
                    val hr = settings.dayNightHour.coerceIn(0f, 23.95f)
                    val hh = hr.toInt()
                    val mm = ((hr - hh) * 60f).toInt().coerceIn(0, 59)
                    ZeldaLabeledSlider(
                        label = stringResource(R.string.slider_fixed_hour, String.format(java.util.Locale.US, "%02d:%02d", hh, mm)),
                        value = hr,
                        valueRange = 0f..23.95f,
                        valueFormat = "%.1fh",
                        onValueChange = { onUpdate(settings.copy(dayNightHour = it)) }
                    )
                }
                Text(
                    text = stringResource(R.string.day_presets_label),
                    style = MaterialTheme.typography.labelLarge,
                    color = ZeldaColors.TextSecondary
                )
                ZeldaChoiceRow(
                    options = listOf(
                        6 to stringResource(R.string.time_dawn),
                        12 to stringResource(R.string.time_noon),
                        17 to stringResource(R.string.time_sunset),
                        22 to stringResource(R.string.time_night)
                    ),
                    selectedValue = if (settings.dayNightMode == Hd2dSettings.DAY_NIGHT_FIXED) settings.dayNightHour.toInt() else -1,
                    onSelected = { presetH ->
                        val exactH = when (presetH) {
                            6 -> 6.0f
                            12 -> 12.5f
                            17 -> 17.75f
                            else -> 22.5f
                        }
                        onUpdate(settings.copy(dayNightMode = Hd2dSettings.DAY_NIGHT_FIXED, dayNightHour = exactH))
                    }
                )
            }
        }
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_interior_remaster),
            subtitle = stringResource(R.string.toggle_interior_remaster_sub),
            checked = settings.interiorRemasterEnabled,
            onCheckedChange = { v -> customEdit { it.copy(interiorRemasterEnabled = v) } }
        )
        AnimatedVisibility(visible = settings.interiorRemasterEnabled) {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_interior_darkness),
                    value = settings.interiorDarkness,
                    valueRange = 0f..1.0f,
                    valueFormat = "%.0f%%",
                    displayMultiplier = 100f,
                    onValueChange = { v -> customEdit { it.copy(interiorDarkness = v) } }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_interior_lights),
                    value = settings.interiorLightStrength,
                    valueRange = 0.3f..1.8f,
                    valueFormat = "%.0f%%",
                    displayMultiplier = 100f,
                    onValueChange = { v -> customEdit { it.copy(interiorLightStrength = v) } }
                )
            }
        }
        SectionResetLink {
            onUpdate(
                settings.copy(
                    windEnabled = d.windEnabled,
                    windIntensity = d.windIntensity,
                    dayNightEnabled = d.dayNightEnabled,
                    dayNightMode = d.dayNightMode,
                    interiorRemasterEnabled = d.interiorRemasterEnabled,
                    interiorDarkness = d.interiorDarkness,
                    interiorLightStrength = d.interiorLightStrength
                )
            )
        }
    }

    // 7. Live 50/50 Split Compare
    ZeldaSectionCard(
        title = stringResource(R.string.sec_compare),
        initiallyExpanded = false,
        compact = compact
    ) {
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_split_compare),
            checked = settings.splitCompareEnabled,
            onCheckedChange = { onUpdate(settings.copy(splitCompareEnabled = it)) }
        )
        if (settings.splitCompareEnabled) {
            ZeldaLabeledSlider(
                label = stringResource(R.string.slider_split_divider),
                value = settings.splitDivider,
                valueRange = 0.05f..0.95f,
                valueFormat = "%.0f%%",
                displayMultiplier = 100f,
                onValueChange = { onUpdate(settings.copy(splitDivider = it)) }
            )
        }
    }

    // 7b. Screen Filters & Shaders (PC Port — Live on Original & HD-2D, 100% GPU bypass when off!)
    ZeldaSectionCard(
        title = stringResource(R.string.sec_screen_filters),
        initiallyExpanded = false,
        compact = compact
    ) {
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_screen_filter),
            subtitle = stringResource(R.string.toggle_screen_filter_sub),
            checked = settings.screenFilterEnabled,
            onCheckedChange = { enabled ->
                val nextPreset = if (enabled && settings.screenFilterPreset == Hd2dSettings.FILTER_NONE) {
                    Hd2dSettings.FILTER_LCD_GRID
                } else {
                    settings.screenFilterPreset
                }
                onUpdate(settings.copy(screenFilterEnabled = enabled, screenFilterPreset = nextPreset))
            }
        )
        AnimatedVisibility(visible = settings.screenFilterEnabled) {
            Column(
                modifier = Modifier.fillMaxWidth(),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                ZeldaChoiceRow(
                    options = listOf(
                        Hd2dSettings.FILTER_NONE to stringResource(R.string.filter_none),
                        Hd2dSettings.FILTER_LCD_GRID to stringResource(R.string.filter_lcd_grid),
                        Hd2dSettings.FILTER_HANDHELD to stringResource(R.string.filter_handheld),
                        Hd2dSettings.FILTER_SCANLINES to stringResource(R.string.filter_scanlines),
                        Hd2dSettings.FILTER_CRT_COMPOSITE to stringResource(R.string.filter_crt_composite),
                        Hd2dSettings.FILTER_CRT_RF to stringResource(R.string.filter_crt_rf),
                        Hd2dSettings.FILTER_VIGNETTE to stringResource(R.string.filter_vignette)
                    ),
                    selectedValue = settings.screenFilterPreset,
                    onSelected = { onUpdate(settings.copy(screenFilterPreset = it)) }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_filter_intensity),
                    value = settings.screenFilterIntensity,
                    valueRange = 0f..1.5f,
                    onValueChange = { onUpdate(settings.copy(screenFilterIntensity = it)) }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_filter_scanlines),
                    value = settings.screenFilterScanlines,
                    valueRange = 0f..1f,
                    onValueChange = { onUpdate(settings.copy(screenFilterScanlines = it)) }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_filter_curvature),
                    value = settings.screenFilterCurvature,
                    valueRange = 0f..0.35f,
                    onValueChange = { onUpdate(settings.copy(screenFilterCurvature = it)) }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_filter_lcd_grid),
                    value = settings.screenFilterLcdGrid,
                    valueRange = 0f..1f,
                    onValueChange = { onUpdate(settings.copy(screenFilterLcdGrid = it)) }
                )
                ZeldaLabeledSlider(
                    label = stringResource(R.string.slider_filter_sharpness),
                    value = settings.screenFilterSharpness,
                    valueRange = 0f..1f,
                    onValueChange = { onUpdate(settings.copy(screenFilterSharpness = it)) }
                )
            }
        }
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_gba_color_correction),
            checked = settings.gbaColorCorrection,
            onCheckedChange = { onUpdate(settings.copy(gbaColorCorrection = it)) }
        )
    }

    // 8. Display, Performance (>60 FPS + VSync) & Audio
    ZeldaSectionCard(
        title = stringResource(R.string.sec_display_audio),
        initiallyExpanded = false,
        compact = compact
    ) {
        Text(
            text = stringResource(R.string.fps_limit_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                30 to "30",
                60 to "60",
                90 to "90",
                120 to "120",
                144 to "144",
                Hd2dSettings.FPS_AUTO to stringResource(R.string.fps_auto),
                Hd2dSettings.FPS_UNLIMITED to stringResource(R.string.fps_unlimited)
            ),
            selectedValue = settings.targetFps,
            onSelected = { onUpdate(settings.copy(targetFps = it)) }
        )
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_vsync),
            subtitle = stringResource(R.string.toggle_vsync_sub),
            checked = settings.vsyncEnabled,
            onCheckedChange = { onUpdate(settings.copy(vsyncEnabled = it)) }
        )
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_fps_pill),
            checked = settings.showFpsPill,
            onCheckedChange = { onUpdate(settings.copy(showFpsPill = it)) }
        )
        Text(
            text = stringResource(R.string.ws_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                Hd2dSettings.WIDESCREEN_GBA_3_2 to stringResource(R.string.ws_gba),
                Hd2dSettings.WIDESCREEN_16_9 to stringResource(R.string.ws_16_9),
                Hd2dSettings.WIDESCREEN_FULL to stringResource(R.string.ws_full),
                Hd2dSettings.WIDESCREEN_STRETCH to stringResource(R.string.ws_stretch)
            ),
            selectedValue = settings.widescreenMode,
            onSelected = { onUpdate(settings.copy(widescreenMode = it)) }
        )
        Text(
            text = stringResource(R.string.orientation_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                Hd2dSettings.ORIENTATION_AUTO to stringResource(R.string.orientation_auto),
                Hd2dSettings.ORIENTATION_LANDSCAPE to stringResource(R.string.orientation_landscape),
                Hd2dSettings.ORIENTATION_PORTRAIT to stringResource(R.string.orientation_portrait)
            ),
            selectedValue = settings.gameOrientation,
            onSelected = { onUpdate(settings.copy(gameOrientation = it)) }
        )
        Text(
            text = stringResource(R.string.portrait_layout_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                Hd2dSettings.PORTRAIT_EXPANDED to stringResource(R.string.portrait_layout_expanded),
                Hd2dSettings.PORTRAIT_CLASSIC to stringResource(R.string.portrait_layout_classic)
            ),
            selectedValue = settings.portraitLayoutMode,
            onSelected = { onUpdate(settings.copy(portraitLayoutMode = it)) }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_master_volume),
            value = settings.audioMasterVolume,
            valueRange = 0f..1.0f,
            onValueChange = { onUpdate(settings.copy(audioMasterVolume = it)) }
        )
    }

    // Restore frozen launch calibration button
    OutlinedButton(
        onClick = onResetVisualDefaults,
        modifier = Modifier
            .fillMaxWidth()
            .defaultMinSize(minHeight = 48.dp),
        shape = RoundedCornerShape(12.dp),
        border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.55f)),
        colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.PicoriGoldBright)
    ) {
        Icon(
            imageVector = Icons.Rounded.RestartAlt,
            contentDescription = null,
            modifier = Modifier.padding(end = 8.dp)
        )
        Text(
            text = stringResource(R.string.action_reset_defaults),
            style = MaterialTheme.typography.labelLarge
        )
    }
}

/**
 * Dedicated Liquid Glass touch, Fast-Forward, and physical gamepad shortcut configuration.
 */
@Composable
fun TouchAndGamepadControlsList(
    settings: Hd2dSettings,
    compact: Boolean,
    initiallyExpanded: Boolean = true,
    onEnterLayoutEditor: (() -> Unit)? = null,
    onUpdate: (Hd2dSettings) -> Unit
) {
    val hotkeyOptions = listOf(
        NativeBridge.HOTKEY_NONE to stringResource(R.string.hotkey_opt_off),
        NativeBridge.HOTKEY_R2 to "R2",
        NativeBridge.HOTKEY_L2 to "L2",
        NativeBridge.HOTKEY_R3 to "R3",
        NativeBridge.HOTKEY_L3 to "L3",
        NativeBridge.HOTKEY_X to "X",
        NativeBridge.HOTKEY_Y to "Y",
        NativeBridge.HOTKEY_SELECT_R1 to "Sel+R1",
        NativeBridge.HOTKEY_SELECT_L1 to "Sel+L1",
        NativeBridge.HOTKEY_L3_R3 to "L3+R3"
    )

    ZeldaSectionCard(
        title = stringResource(R.string.sec_controls),
        initiallyExpanded = initiallyExpanded,
        compact = compact
    ) {
        if (onEnterLayoutEditor != null) {
            OutlinedButton(
                onClick = onEnterLayoutEditor,
                modifier = Modifier
                    .fillMaxWidth()
                    .defaultMinSize(minHeight = 48.dp),
                shape = RoundedCornerShape(12.dp),
                border = BorderStroke(1.dp, ZeldaColors.HyruleEmerald.safeAlpha(0.75f)),
                colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.HyruleEmerald)
            ) {
                Icon(
                    imageVector = Icons.Rounded.OpenWith,
                    contentDescription = null,
                    modifier = Modifier.padding(end = 8.dp)
                )
                Text(
                    text = stringResource(R.string.action_edit_layout),
                    style = MaterialTheme.typography.labelLarge
                )
            }
        }
        Text(
            text = stringResource(R.string.touch_mode_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                Hd2dSettings.TOUCH_AUTO to stringResource(R.string.touch_mode_auto),
                Hd2dSettings.TOUCH_ALWAYS to stringResource(R.string.touch_mode_always),
                Hd2dSettings.TOUCH_HIDDEN to stringResource(R.string.touch_mode_hidden)
            ),
            selectedValue = settings.touchMode,
            onSelected = { onUpdate(settings.copy(touchMode = it)) }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_touch_opacity),
            value = settings.touchOpacity,
            valueRange = 0.25f..1.0f,
            onValueChange = { onUpdate(settings.copy(touchOpacity = it)) }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_touch_scale),
            value = settings.touchScale,
            valueRange = 0.75f..1.35f,
            onValueChange = { onUpdate(settings.copy(touchScale = it)) }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_touch_glass_glow),
            value = settings.touchGlassGlow,
            valueRange = 0.20f..1.40f,
            onValueChange = { onUpdate(settings.copy(touchGlassGlow = it)) }
        )
        ZeldaLabeledSlider(
            label = stringResource(R.string.slider_touch_bottom_offset),
            value = settings.touchBottomOffsetDp,
            valueRange = 4f..48f,
            valueFormat = "%.0f dp",
            onValueChange = { onUpdate(settings.copy(touchBottomOffsetDp = it)) }
        )
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_haptics),
            checked = settings.hapticsEnabled,
            onCheckedChange = { onUpdate(settings.copy(hapticsEnabled = it)) }
        )
        Text(
            text = stringResource(R.string.button_layout_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                Hd2dSettings.LAYOUT_NINTENDO to stringResource(R.string.layout_nintendo),
                Hd2dSettings.LAYOUT_XBOX to stringResource(R.string.layout_xbox)
            ),
            selectedValue = settings.buttonLayout,
            onSelected = { onUpdate(settings.copy(buttonLayout = it)) }
        )
        OutlinedButton(
            onClick = { onUpdate(settings.resetTouchPositions()) },
            modifier = Modifier
                .fillMaxWidth()
                .defaultMinSize(minHeight = 48.dp),
            shape = RoundedCornerShape(12.dp),
            border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.55f)),
            colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.PicoriGoldBright)
        ) {
            Icon(
                imageVector = Icons.Rounded.RestartAlt,
                contentDescription = null,
                modifier = Modifier.padding(end = 8.dp)
            )
            Text(
                text = stringResource(R.string.action_reset_touch_positions),
                style = MaterialTheme.typography.labelLarge
            )
        }
    }

    // Fast-Forward (2x / 3x) & On-Screen Quick Shortcuts
    ZeldaSectionCard(
        title = stringResource(R.string.sec_fast_forward_shortcuts),
        initiallyExpanded = !compact,
        compact = compact
    ) {
        Text(
            text = stringResource(R.string.ff_speed_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                2 to stringResource(R.string.ff_speed_2x),
                3 to stringResource(R.string.ff_speed_3x)
            ),
            selectedValue = settings.fastForwardMultiplier.coerceIn(2, 3),
            onSelected = { onUpdate(settings.copy(fastForwardMultiplier = it)) }
        )
        Text(
            text = stringResource(R.string.ff_mode_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                0 to stringResource(R.string.ff_mode_toggle),
                1 to stringResource(R.string.ff_mode_hold)
            ),
            selectedValue = if (settings.fastForwardHoldMode) 1 else 0,
            onSelected = { onUpdate(settings.copy(fastForwardHoldMode = it == 1)) }
        )
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_touch_ff),
            checked = settings.showTouchFastForward,
            onCheckedChange = { onUpdate(settings.copy(showTouchFastForward = it)) }
        )
        ZeldaLabeledSwitch(
            label = stringResource(R.string.toggle_touch_quick_states),
            checked = settings.showTouchQuickSaveLoad,
            onCheckedChange = { onUpdate(settings.copy(showTouchQuickSaveLoad = it)) }
        )
        Text(
            text = stringResource(R.string.quick_slot_label),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.TextSecondary
        )
        ZeldaChoiceRow(
            options = listOf(
                1 to stringResource(R.string.slot_label, 1),
                2 to stringResource(R.string.slot_label, 2),
                3 to stringResource(R.string.slot_label, 3)
            ),
            selectedValue = settings.quickStateSlot.coerceIn(1, 3),
            onSelected = { onUpdate(settings.copy(quickStateSlot = it)) }
        )
    }

    // Physical Gamepad Shortcut Mapping
    ZeldaSectionCard(
        title = stringResource(R.string.sec_gamepad_hotkeys),
        initiallyExpanded = false,
        compact = compact
    ) {
        Text(
            text = stringResource(R.string.hotkey_fast_forward),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.PicoriGoldBright
        )
        ZeldaChoiceRow(
            options = hotkeyOptions,
            selectedValue = settings.hotkeyFastForward,
            onSelected = { onUpdate(settings.copy(hotkeyFastForward = it)) }
        )
        Spacer(modifier = Modifier.height(4.dp))
        Text(
            text = stringResource(R.string.hotkey_quick_save),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.PicoriGoldBright
        )
        ZeldaChoiceRow(
            options = hotkeyOptions,
            selectedValue = settings.hotkeyQuickSave,
            onSelected = { onUpdate(settings.copy(hotkeyQuickSave = it)) }
        )
        Spacer(modifier = Modifier.height(4.dp))
        Text(
            text = stringResource(R.string.hotkey_quick_load),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.PicoriGoldBright
        )
        ZeldaChoiceRow(
            options = hotkeyOptions,
            selectedValue = settings.hotkeyQuickLoad,
            onSelected = { onUpdate(settings.copy(hotkeyQuickLoad = it)) }
        )
        Spacer(modifier = Modifier.height(4.dp))
        Text(
            text = stringResource(R.string.hotkey_overlay),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.PicoriGoldBright
        )
        ZeldaChoiceRow(
            options = hotkeyOptions,
            selectedValue = settings.hotkeyOverlay,
            onSelected = { onUpdate(settings.copy(hotkeyOverlay = it)) }
        )
        Spacer(modifier = Modifier.height(4.dp))
        Text(
            text = stringResource(R.string.hotkey_toggle_hd2d),
            style = MaterialTheme.typography.labelLarge,
            color = ZeldaColors.PicoriGoldBright
        )
        ZeldaChoiceRow(
            options = hotkeyOptions,
            selectedValue = settings.hotkeyToggleHd2d,
            onSelected = { onUpdate(settings.copy(hotkeyToggleHd2d = it)) }
        )
    }
}

/**
 * Combined suite used by the In-Game Live Side Overlay (all Graphics + Liquid Glass Controls).
 */
@Composable
fun Hd2dAllControlsList(
    settings: Hd2dSettings,
    compact: Boolean,
    onEnterLayoutEditor: (() -> Unit)? = null,
    onUpdate: (Hd2dSettings) -> Unit,
    onResetVisualDefaults: () -> Unit
) {
    Hd2dGraphicsControlsList(
        settings = settings,
        compact = compact,
        onUpdate = onUpdate,
        onResetVisualDefaults = onResetVisualDefaults
    )
    TouchAndGamepadControlsList(
        settings = settings,
        compact = compact,
        initiallyExpanded = false,
        onEnterLayoutEditor = onEnterLayoutEditor,
        onUpdate = onUpdate
    )
}
