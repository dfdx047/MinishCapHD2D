package dev.picori.tmc.ui.launcher

import android.content.res.Configuration
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.displayCutoutPadding
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.AutoAwesome
import androidx.compose.material.icons.rounded.CheckCircle
import androidx.compose.material.icons.rounded.DeleteOutline
import androidx.compose.material.icons.rounded.FileDownload
import androidx.compose.material.icons.rounded.FileUpload
import androidx.compose.material.icons.rounded.FolderOpen
import androidx.compose.material.icons.rounded.Language
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.SdStorage
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material.icons.rounded.WarningAmber
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.NavigationBarItemDefaults
import androidx.compose.material3.NavigationRail
import androidx.compose.material3.NavigationRailItem
import androidx.compose.material3.NavigationRailItemDefaults
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import dev.picori.tmc.R
import dev.picori.tmc.data.Hd2dSettings
import dev.picori.tmc.rom.RomStatus
import dev.picori.tmc.ui.components.Hd2dAllControlsList
import dev.picori.tmc.ui.components.MinishHeroBanner
import dev.picori.tmc.ui.components.ZeldaChoiceRow
import dev.picori.tmc.ui.components.ZeldaLabeledSwitch
import dev.picori.tmc.ui.components.ZeldaSectionCard
import dev.picori.tmc.ui.theme.ZeldaColors
import dev.picori.tmc.ui.theme.safeAlpha

@Composable
fun LauncherScreen(
    settings: Hd2dSettings,
    romStatus: RomStatus,
    busyMessage: String?,
    snackbarHostState: SnackbarHostState,
    onPlayClick: () -> Unit,
    onImportRomClick: () -> Unit,
    onImportPatchClick: () -> Unit,
    onRemovePatchClick: () -> Unit,
    onExportSramClick: () -> Unit,
    onImportSramClick: () -> Unit,
    onUpdateSettings: (Hd2dSettings) -> Unit,
    onResetVisualDefaults: () -> Unit,
    onLanguageSelected: (String) -> Unit
) {
    var selectedTab by rememberSaveable { mutableIntStateOf(0) }
    val isLandscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE

    val tabs = listOf(
        Triple(0, stringResource(R.string.tab_play), Icons.Rounded.PlayArrow),
        Triple(1, stringResource(R.string.tab_visual), Icons.Rounded.Tune),
        Triple(2, stringResource(R.string.tab_rom), Icons.Rounded.SdStorage)
    )

    val bgBrush = Brush.verticalGradient(
        colors = listOf(ZeldaColors.ForestBg, ZeldaColors.ForestDeep)
    )

    Scaffold(
        modifier = Modifier
            .fillMaxSize()
            .background(bgBrush),
        containerColor = ZeldaColors.ForestBg,
        snackbarHost = { SnackbarHost(snackbarHostState) },
        bottomBar = {
            if (!isLandscape) {
                NavigationBar(
                    containerColor = ZeldaColors.SurfaceCard,
                    tonalElevation = 0.dp
                ) {
                    tabs.forEach { (idx, label, icon) ->
                        NavigationBarItem(
                            selected = selectedTab == idx,
                            onClick = { selectedTab = idx },
                            icon = { Icon(icon, contentDescription = label) },
                            label = { Text(label, maxLines = 1) },
                            colors = NavigationBarItemDefaults.colors(
                                selectedIconColor = ZeldaColors.ForestDeep,
                                selectedTextColor = ZeldaColors.PicoriGoldBright,
                                indicatorColor = ZeldaColors.HyruleEmerald,
                                unselectedIconColor = ZeldaColors.TextSecondary,
                                unselectedTextColor = ZeldaColors.TextSecondary
                            )
                        )
                    }
                }
            }
        }
    ) { innerPadding ->
        Row(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding)
                .statusBarsPadding()
                .navigationBarsPadding()
                .displayCutoutPadding()
        ) {
            if (isLandscape) {
                NavigationRail(
                    containerColor = ZeldaColors.SurfaceCard,
                    modifier = Modifier.fillMaxHeight()
                ) {
                    Spacer(modifier = Modifier.height(12.dp))
                    tabs.forEach { (idx, label, icon) ->
                        NavigationRailItem(
                            selected = selectedTab == idx,
                            onClick = { selectedTab = idx },
                            icon = { Icon(icon, contentDescription = label) },
                            label = { Text(label, maxLines = 1) },
                            colors = NavigationRailItemDefaults.colors(
                                selectedIconColor = ZeldaColors.ForestDeep,
                                selectedTextColor = ZeldaColors.PicoriGoldBright,
                                indicatorColor = ZeldaColors.HyruleEmerald,
                                unselectedIconColor = ZeldaColors.TextSecondary,
                                unselectedTextColor = ZeldaColors.TextSecondary
                            )
                        )
                    }
                }
            }

            Box(modifier = Modifier.weight(1f).fillMaxHeight()) {
                val scrollState = rememberScrollState()
                Column(
                    modifier = Modifier
                        .fillMaxSize()
                        .verticalScroll(scrollState)
                        .padding(horizontal = 16.dp, vertical = 12.dp),
                    verticalArrangement = Arrangement.spacedBy(12.dp)
                ) {
                    when (selectedTab) {
                        0 -> PlayTabContent(
                            settings = settings,
                            romStatus = romStatus,
                            compactHero = isLandscape,
                            onPlayClick = onPlayClick,
                            onImportRomClick = onImportRomClick,
                            onOpenRomTab = { selectedTab = 2 }
                        )
                        1 -> Hd2dAllControlsList(
                            settings = settings,
                            compact = false,
                            onUpdate = onUpdateSettings,
                            onResetVisualDefaults = onResetVisualDefaults
                        )
                        2 -> RomAndTranslationTabContent(
                            settings = settings,
                            romStatus = romStatus,
                            onImportRomClick = onImportRomClick,
                            onImportPatchClick = onImportPatchClick,
                            onRemovePatchClick = onRemovePatchClick,
                            onToggleUsePatched = { enabled ->
                                onUpdateSettings(settings.copy(useTranslatedRom = enabled))
                            },
                            onExportSramClick = onExportSramClick,
                            onImportSramClick = onImportSramClick,
                            onLanguageSelected = onLanguageSelected
                        )
                    }
                    Spacer(modifier = Modifier.height(16.dp))
                }

                if (busyMessage != null) {
                    Surface(
                        modifier = Modifier
                            .align(Alignment.BottomCenter)
                            .padding(16.dp),
                        shape = RoundedCornerShape(14.dp),
                        color = ZeldaColors.SurfaceElevated,
                        border = BorderStroke(1.dp, ZeldaColors.PicoriGold)
                    ) {
                        Row(
                            modifier = Modifier.padding(horizontal = 16.dp, vertical = 12.dp),
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(12.dp)
                        ) {
                            CircularProgressIndicator(
                                color = ZeldaColors.HyruleEmerald,
                                strokeWidth = 2.5.dp,
                                modifier = Modifier.width(20.dp).height(20.dp)
                            )
                            Text(
                                text = busyMessage,
                                style = MaterialTheme.typography.bodyMedium,
                                color = ZeldaColors.TextPrimary
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun PlayTabContent(
    settings: Hd2dSettings,
    romStatus: RomStatus,
    compactHero: Boolean,
    onPlayClick: () -> Unit,
    onImportRomClick: () -> Unit,
    onOpenRomTab: () -> Unit
) {
    MinishHeroBanner(compact = compactHero)

    if (!romStatus.hasValidUsaRom) {
        // Prominent Zelda-themed USA ROM requirement banner
        Surface(
            modifier = Modifier.fillMaxWidth(),
            shape = RoundedCornerShape(16.dp),
            color = ZeldaColors.SurfaceElevated,
            border = BorderStroke(1.4.dp, ZeldaColors.WarningAmber.safeAlpha(0.75f))
        ) {
            Column(
                modifier = Modifier.padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Icon(
                        imageVector = Icons.Rounded.WarningAmber,
                        contentDescription = null,
                        tint = ZeldaColors.WarningAmber
                    )
                    Text(
                        text = stringResource(R.string.rom_banner_title),
                        style = MaterialTheme.typography.titleMedium,
                        color = ZeldaColors.PicoriGoldBright
                    )
                }
                Text(
                    text = stringResource(R.string.rom_banner_body),
                    style = MaterialTheme.typography.bodyMedium,
                    color = ZeldaColors.TextSecondary
                )
                Text(
                    text = stringResource(R.string.rom_banner_sha1),
                    style = MaterialTheme.typography.labelMedium,
                    color = ZeldaColors.PicoriGold
                )
                Spacer(modifier = Modifier.height(4.dp))
                Button(
                    onClick = onImportRomClick,
                    modifier = Modifier
                        .fillMaxWidth()
                        .defaultMinSize(minHeight = 52.dp),
                    shape = RoundedCornerShape(12.dp),
                    colors = ButtonDefaults.buttonColors(
                        containerColor = ZeldaColors.PicoriGold,
                        contentColor = ZeldaColors.ForestDeep
                    )
                ) {
                    Icon(Icons.Rounded.FolderOpen, contentDescription = null)
                    Spacer(modifier = Modifier.width(8.dp))
                    Text(
                        text = stringResource(R.string.cta_import_rom),
                        style = MaterialTheme.typography.labelLarge
                    )
                }
            }
        }
    }

    // Primary Play CTA
    Button(
        onClick = { if (romStatus.hasValidUsaRom) onPlayClick() else onImportRomClick() },
        modifier = Modifier
            .fillMaxWidth()
            .defaultMinSize(minHeight = 56.dp),
        shape = RoundedCornerShape(14.dp),
        enabled = romStatus.hasValidUsaRom,
        colors = ButtonDefaults.buttonColors(
            containerColor = ZeldaColors.HyruleEmerald,
            contentColor = ZeldaColors.ForestDeep,
            disabledContainerColor = ZeldaColors.SurfaceElevated,
            disabledContentColor = ZeldaColors.TextMuted
        )
    ) {
        Icon(Icons.Rounded.PlayArrow, contentDescription = null)
        Spacer(modifier = Modifier.width(8.dp))
        Text(
            text = stringResource(
                if (romStatus.hasValidUsaRom) R.string.cta_play else R.string.cta_play_disabled
            ),
            style = MaterialTheme.typography.titleMedium
        )
    }

    // Compact Status Cards Grid
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        StatusMiniCard(
            modifier = Modifier.weight(1f),
            label = stringResource(R.string.status_engine_label),
            value = when (settings.renderMode) {
                Hd2dSettings.RENDER_MODE_MIRAGE -> stringResource(R.string.mode_mirage)
                Hd2dSettings.RENDER_MODE_DIORAMA_25D -> stringResource(R.string.mode_diorama_25d)
                Hd2dSettings.RENDER_MODE_FLAT_HD2D -> stringResource(R.string.mode_flat_hd2d)
                else -> stringResource(R.string.mode_original)
            },
            accent = true
        )
        StatusMiniCard(
            modifier = Modifier.weight(1f),
            label = stringResource(R.string.status_preset_label),
            value = when (settings.qualityPreset) {
                Hd2dSettings.PRESET_LIGHT -> stringResource(R.string.preset_light)
                Hd2dSettings.PRESET_MAXIMUM -> stringResource(R.string.preset_maximum)
                else -> stringResource(R.string.preset_balanced)
            },
            accent = false
        )
    }

    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        val patchActive = romStatus.hasPatchedRom && settings.useTranslatedRom
        StatusMiniCard(
            modifier = Modifier.weight(1f),
            label = stringResource(
                if (romStatus.hasValidUsaRom) R.string.status_rom_ready else R.string.status_rom_missing
            ),
            value = if (patchActive) {
                stringResource(R.string.status_patch_active)
            } else {
                stringResource(R.string.status_patch_original)
            },
            accent = romStatus.hasValidUsaRom
        )
        StatusMiniCard(
            modifier = Modifier.weight(1f),
            label = stringResource(R.string.status_sram_label),
            value = if (romStatus.hasSramSave) {
                stringResource(R.string.status_sram_present, maxOf(1L, romStatus.sramBytes / 1024L).toInt())
            } else {
                stringResource(R.string.status_sram_empty)
            },
            accent = romStatus.hasSramSave
        )
    }

    // Live overlay quick hint
    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(14.dp),
        color = ZeldaColors.SurfaceCard,
        border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.24f))
    ) {
        Row(
            modifier = Modifier.padding(14.dp),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Icon(
                imageVector = Icons.Rounded.AutoAwesome,
                contentDescription = null,
                tint = ZeldaColors.PicoriGoldBright
            )
            Text(
                text = stringResource(R.string.quick_controls_hint),
                style = MaterialTheme.typography.bodyMedium,
                color = ZeldaColors.TextSecondary,
                modifier = Modifier.weight(1f)
            )
        }
    }

    if (romStatus.hasValidUsaRom && !romStatus.hasPatchedRom) {
        OutlinedButton(
            onClick = onOpenRomTab,
            modifier = Modifier
                .fillMaxWidth()
                .defaultMinSize(minHeight = 48.dp),
            shape = RoundedCornerShape(12.dp),
            border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.45f)),
            colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.PicoriGoldBright)
        ) {
            Icon(Icons.Rounded.Language, contentDescription = null)
            Spacer(modifier = Modifier.width(8.dp))
            Text(stringResource(R.string.patch_section_title))
        }
    }
}

@Composable
private fun StatusMiniCard(
    modifier: Modifier,
    label: String,
    value: String,
    accent: Boolean
) {
    Surface(
        modifier = modifier,
        shape = RoundedCornerShape(14.dp),
        color = ZeldaColors.SurfaceCard,
        border = BorderStroke(
            1.dp,
            if (accent) ZeldaColors.HyruleEmerald.safeAlpha(0.45f)
            else ZeldaColors.PicoriGold.safeAlpha(0.24f)
        )
    ) {
        Column(
            modifier = Modifier.padding(12.dp),
            verticalArrangement = Arrangement.spacedBy(3.dp)
        ) {
            Text(
                text = label,
                style = MaterialTheme.typography.labelMedium,
                color = ZeldaColors.TextSecondary,
                maxLines = 1
            )
            Text(
                text = value,
                style = MaterialTheme.typography.titleMedium,
                color = if (accent) ZeldaColors.HyruleEmerald else ZeldaColors.TextPrimary,
                maxLines = 1
            )
        }
    }
}

@Composable
private fun RomAndTranslationTabContent(
    settings: Hd2dSettings,
    romStatus: RomStatus,
    onImportRomClick: () -> Unit,
    onImportPatchClick: () -> Unit,
    onRemovePatchClick: () -> Unit,
    onToggleUsePatched: (Boolean) -> Unit,
    onExportSramClick: () -> Unit,
    onImportSramClick: () -> Unit,
    onLanguageSelected: (String) -> Unit
) {
    // 1. USA ROM Card
    ZeldaSectionCard(title = stringResource(R.string.rom_banner_title), initiallyExpanded = true) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Icon(
                imageVector = if (romStatus.hasValidUsaRom) Icons.Rounded.CheckCircle else Icons.Rounded.WarningAmber,
                contentDescription = null,
                tint = if (romStatus.hasValidUsaRom) ZeldaColors.HyruleEmerald else ZeldaColors.WarningAmber
            )
            Text(
                text = stringResource(
                    if (romStatus.hasValidUsaRom) R.string.status_rom_ready else R.string.status_rom_missing
                ),
                style = MaterialTheme.typography.titleMedium,
                color = if (romStatus.hasValidUsaRom) ZeldaColors.HyruleEmerald else ZeldaColors.WarningAmber
            )
        }
        Text(
            text = stringResource(R.string.rom_banner_body),
            style = MaterialTheme.typography.bodyMedium,
            color = ZeldaColors.TextSecondary
        )
        Text(
            text = stringResource(R.string.rom_banner_sha1),
            style = MaterialTheme.typography.labelMedium,
            color = ZeldaColors.PicoriGold
        )
        Button(
            onClick = onImportRomClick,
            modifier = Modifier.fillMaxWidth().defaultMinSize(minHeight = 48.dp),
            shape = RoundedCornerShape(12.dp),
            colors = ButtonDefaults.buttonColors(
                containerColor = ZeldaColors.PicoriGold,
                contentColor = ZeldaColors.ForestDeep
            )
        ) {
            Icon(Icons.Rounded.FolderOpen, contentDescription = null)
            Spacer(modifier = Modifier.width(8.dp))
            Text(stringResource(R.string.cta_import_rom))
        }
    }

    // 2. External PT-BR Patcher Card
    ZeldaSectionCard(title = stringResource(R.string.patch_section_title), initiallyExpanded = true) {
        Text(
            text = stringResource(R.string.patch_section_body),
            style = MaterialTheme.typography.bodyMedium,
            color = ZeldaColors.TextSecondary
        )
        if (romStatus.hasPatchedRom) {
            ZeldaLabeledSwitch(
                label = stringResource(R.string.patch_toggle_label),
                subtitle = stringResource(
                    if (settings.useTranslatedRom) R.string.patch_toggle_sub_on else R.string.patch_toggle_sub_off
                ),
                checked = settings.useTranslatedRom,
                onCheckedChange = onToggleUsePatched
            )
            if (romStatus.patchName.isNotBlank()) {
                Text(
                    text = "${romStatus.patchName} (${romStatus.patchFormat})",
                    style = MaterialTheme.typography.labelMedium,
                    color = ZeldaColors.HyruleEmerald
                )
            }
        }
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Button(
                onClick = onImportPatchClick,
                enabled = romStatus.hasValidUsaRom,
                modifier = Modifier.weight(1f).defaultMinSize(minHeight = 48.dp),
                shape = RoundedCornerShape(12.dp),
                colors = ButtonDefaults.buttonColors(
                    containerColor = ZeldaColors.HyruleEmerald,
                    contentColor = ZeldaColors.ForestDeep
                )
            ) {
                Text(stringResource(R.string.patch_import_button))
            }
            if (romStatus.hasPatchedRom) {
                OutlinedButton(
                    onClick = onRemovePatchClick,
                    modifier = Modifier.defaultMinSize(minHeight = 48.dp),
                    shape = RoundedCornerShape(12.dp),
                    border = BorderStroke(1.dp, ZeldaColors.DangerRed.safeAlpha(0.65f)),
                    colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.DangerRed)
                ) {
                    Icon(Icons.Rounded.DeleteOutline, contentDescription = stringResource(R.string.patch_remove_button))
                }
            }
        }
    }

    // 3. SRAM Backup & Restore
    ZeldaSectionCard(title = stringResource(R.string.sram_section_title), initiallyExpanded = true) {
        Text(
            text = stringResource(R.string.sram_section_body),
            style = MaterialTheme.typography.bodyMedium,
            color = ZeldaColors.TextSecondary
        )
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            OutlinedButton(
                onClick = onExportSramClick,
                enabled = romStatus.hasSramSave,
                modifier = Modifier.weight(1f).defaultMinSize(minHeight = 48.dp),
                shape = RoundedCornerShape(12.dp),
                border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.55f)),
                colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.PicoriGoldBright)
            ) {
                Icon(Icons.Rounded.FileUpload, contentDescription = null)
                Spacer(modifier = Modifier.width(6.dp))
                Text(stringResource(R.string.sram_export_button))
            }
            OutlinedButton(
                onClick = onImportSramClick,
                modifier = Modifier.weight(1f).defaultMinSize(minHeight = 48.dp),
                shape = RoundedCornerShape(12.dp),
                border = BorderStroke(1.dp, ZeldaColors.HyruleEmerald.safeAlpha(0.55f)),
                colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.HyruleEmerald)
            ) {
                Icon(Icons.Rounded.FileDownload, contentDescription = null)
                Spacer(modifier = Modifier.width(6.dp))
                Text(stringResource(R.string.sram_import_button))
            }
        }
    }

    // 4. App Language Selector (System / PT-BR / EN / ES)
    ZeldaSectionCard(title = stringResource(R.string.language_section_title), initiallyExpanded = true) {
        val langIdx = when (settings.languageTag) {
            Hd2dSettings.LANG_PT_BR -> 1
            Hd2dSettings.LANG_EN -> 2
            Hd2dSettings.LANG_ES -> 3
            else -> 0
        }
        ZeldaChoiceRow(
            options = listOf(
                0 to stringResource(R.string.language_system),
                1 to stringResource(R.string.language_pt_br),
                2 to stringResource(R.string.language_en),
                3 to stringResource(R.string.language_es)
            ),
            selectedValue = langIdx,
            onSelected = { idx ->
                val tag = when (idx) {
                    1 -> Hd2dSettings.LANG_PT_BR
                    2 -> Hd2dSettings.LANG_EN
                    3 -> Hd2dSettings.LANG_ES
                    else -> Hd2dSettings.LANG_SYSTEM
                }
                onLanguageSelected(tag)
            }
        )
    }
}
