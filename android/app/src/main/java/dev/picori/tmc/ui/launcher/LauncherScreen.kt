// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.ui.launcher

import android.content.Intent
import android.content.res.Configuration
import android.net.Uri
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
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
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.sp
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.OpenInNew
import androidx.compose.material.icons.automirrored.rounded.Send
import androidx.compose.material.icons.rounded.AutoAwesome
import androidx.compose.material.icons.rounded.CheckCircle
import androidx.compose.material.icons.rounded.Code
import androidx.compose.material.icons.rounded.DeleteOutline
import androidx.compose.material.icons.rounded.FileDownload
import androidx.compose.material.icons.rounded.FileUpload
import androidx.compose.material.icons.rounded.FolderOpen
import androidx.compose.material.icons.rounded.Info
import androidx.compose.material.icons.rounded.Language
import androidx.compose.material.icons.rounded.NewReleases
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material.icons.rounded.SdStorage
import androidx.compose.material.icons.rounded.SportsEsports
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
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import dev.picori.tmc.BuildConfig
import dev.picori.tmc.R
import dev.picori.tmc.data.AuthorLinks
import dev.picori.tmc.data.Hd2dSettings
import dev.picori.tmc.rom.RomStatus
import dev.picori.tmc.ui.components.AnimatedHyrulePlayButton
import dev.picori.tmc.ui.components.CommunityHomeCard
import dev.picori.tmc.ui.components.Hd2dGraphicsControlsList
import dev.picori.tmc.ui.components.MinishHeroBanner
import dev.picori.tmc.ui.components.TouchAndGamepadControlsList
import dev.picori.tmc.ui.components.ZeldaChoiceRow
import dev.picori.tmc.ui.components.ZeldaLabeledSwitch
import dev.picori.tmc.ui.components.ZeldaSectionCard
import dev.picori.tmc.ui.ingame.LiquidGlassControlsPreview
import dev.picori.tmc.ui.theme.ZeldaColors
import dev.picori.tmc.ui.theme.safeAlpha
import dev.picori.tmc.update.ReleaseUpdateInfo

@Composable
fun LauncherScreen(
    settings: Hd2dSettings,
    romStatus: RomStatus,
    selectedTab: Int,
    onSelectTab: (Int) -> Unit,
    busyMessage: String?,
    availableUpdate: ReleaseUpdateInfo?,
    checkingUpdates: Boolean,
    snackbarHostState: SnackbarHostState,
    onPlayClick: () -> Unit,
    onImportRomClick: () -> Unit,
    onImportPatchClick: () -> Unit,
    onRemovePatchClick: () -> Unit,
    onExportSramClick: () -> Unit,
    onImportSramClick: () -> Unit,
    onUpdateSettings: (Hd2dSettings) -> Unit,
    onResetVisualDefaults: () -> Unit,
    onLanguageSelected: (String) -> Unit,
    onCheckUpdatesClick: () -> Unit,
    onOpenUpdateDialog: () -> Unit
) {
    val isLandscape = LocalConfiguration.current.orientation == Configuration.ORIENTATION_LANDSCAPE

    val tabs = listOf(
        Triple(0, stringResource(R.string.tab_play), Icons.Rounded.PlayArrow),
        Triple(1, stringResource(R.string.tab_graphics), Icons.Rounded.AutoAwesome),
        Triple(2, stringResource(R.string.tab_controls), Icons.Rounded.SportsEsports),
        Triple(3, stringResource(R.string.tab_rom), Icons.Rounded.SdStorage),
        Triple(4, stringResource(R.string.tab_about), Icons.Rounded.Info)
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
                            onClick = { onSelectTab(idx) },
                            icon = { Icon(icon, contentDescription = label) },
                            label = {
                                Text(
                                    text = label,
                                    maxLines = 1,
                                    softWrap = false,
                                    fontSize = 11.sp,
                                    overflow = TextOverflow.Ellipsis
                                )
                            },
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
                .then(if (isLandscape) Modifier.displayCutoutPadding() else Modifier)
        ) {
            if (isLandscape) {
                NavigationRail(
                    containerColor = ZeldaColors.SurfaceCard,
                    modifier = Modifier.fillMaxHeight()
                ) {
                    Spacer(modifier = Modifier.height(6.dp))
                    tabs.forEach { (idx, label, icon) ->
                        NavigationRailItem(
                            selected = selectedTab == idx,
                            onClick = { onSelectTab(idx) },
                            icon = { Icon(icon, contentDescription = label) },
                            label = {
                                Text(
                                    text = label,
                                    maxLines = 1,
                                    softWrap = false,
                                    overflow = TextOverflow.Ellipsis
                                )
                            },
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
                key(selectedTab) {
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
                                availableUpdate = availableUpdate,
                                onPlayClick = onPlayClick,
                                onImportRomClick = onImportRomClick,
                                onOpenRomTab = { onSelectTab(3) },
                                onSelectGameLanguage = { lang ->
                                    onUpdateSettings(settings.copy(gameLanguage = lang))
                                },
                                onOpenUpdateDialog = onOpenUpdateDialog
                            )
                            1 -> Hd2dGraphicsControlsList(
                                settings = settings,
                                compact = false,
                                onUpdate = onUpdateSettings,
                                onResetVisualDefaults = onResetVisualDefaults
                            )
                            2 -> ControlsTabContent(
                                settings = settings,
                                onUpdateSettings = onUpdateSettings
                            )
                            3 -> RomAndTranslationTabContent(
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
                            4 -> AboutTabContent(
                                settings = settings,
                                checkingUpdates = checkingUpdates,
                                availableUpdate = availableUpdate,
                                onToggleAutoCheck = { enabled ->
                                    onUpdateSettings(settings.copy(autoCheckUpdates = enabled))
                                },
                                onCheckUpdatesClick = onCheckUpdatesClick,
                                onOpenUpdateDialog = onOpenUpdateDialog
                            )
                        }
                        Spacer(modifier = Modifier.height(16.dp))
                    }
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
    availableUpdate: ReleaseUpdateInfo?,
    onPlayClick: () -> Unit,
    onImportRomClick: () -> Unit,
    onOpenRomTab: () -> Unit,
    onSelectGameLanguage: (String) -> Unit,
    onOpenUpdateDialog: () -> Unit
) {
    val context = LocalContext.current
    fun openExternal(url: String) {
        runCatching { context.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url))) }
    }

    MinishHeroBanner(compact = compactHero)

    if (availableUpdate != null) {
        Surface(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(14.dp))
                .clickable(onClick = onOpenUpdateDialog),
            shape = RoundedCornerShape(14.dp),
            color = ZeldaColors.HyruleEmerald.safeAlpha(0.16f),
            border = BorderStroke(1.2.dp, ZeldaColors.HyruleEmerald.safeAlpha(0.65f))
        ) {
            Row(
                modifier = Modifier.padding(horizontal = 14.dp, vertical = 12.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Icon(
                    imageVector = Icons.Rounded.NewReleases,
                    contentDescription = null,
                    tint = ZeldaColors.PicoriGoldBright
                )
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = stringResource(R.string.update_banner_title, availableUpdate.tagName),
                        style = MaterialTheme.typography.titleSmall,
                        color = ZeldaColors.HyruleEmerald
                    )
                    Text(
                        text = stringResource(R.string.update_banner_subtitle),
                        style = MaterialTheme.typography.labelMedium,
                        color = ZeldaColors.TextSecondary
                    )
                }
            }
        }
    }

    if (!romStatus.hasValidUsaRom) {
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

    // Animated Liquid-Glass + Shimmer Primary Play CTA
    AnimatedHyrulePlayButton(
        text = stringResource(
            if (romStatus.hasValidUsaRom) R.string.cta_play else R.string.cta_play_disabled
        ),
        enabled = romStatus.hasValidUsaRom,
        onClick = { if (romStatus.hasValidUsaRom) onPlayClick() else onImportRomClick() }
    )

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
                Hd2dSettings.PRESET_CUSTOM -> stringResource(R.string.preset_custom)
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
        val embeddedPtBr = !patchActive && settings.gameLanguage == Hd2dSettings.GAME_LANG_PT_BR
        StatusMiniCard(
            modifier = Modifier.weight(1f),
            label = stringResource(
                if (romStatus.hasValidUsaRom) R.string.status_rom_ready else R.string.status_rom_missing
            ),
            value = when {
                patchActive -> stringResource(R.string.status_patch_active)
                embeddedPtBr -> stringResource(R.string.status_lang_ptbr_embedded)
                else -> stringResource(R.string.status_patch_original)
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

    // Direct Game Language Selector (Original USA English vs Complete Embedded PT-BR)
    ZeldaSectionCard(
        title = stringResource(R.string.game_lang_section_title)
    ) {
        Text(
            text = if (romStatus.hasPatchedRom && settings.useTranslatedRom) {
                stringResource(R.string.game_lang_external_patch_priority)
            } else {
                stringResource(R.string.game_lang_section_subtitle)
            },
            style = MaterialTheme.typography.bodySmall,
            color = ZeldaColors.TextSecondary
        )
        val isPtBr = settings.gameLanguage == Hd2dSettings.GAME_LANG_PT_BR
        ZeldaChoiceRow(
            options = listOf(
                0 to stringResource(R.string.game_lang_original),
                1 to stringResource(R.string.game_lang_ptbr)
            ),
            selectedValue = if (isPtBr) 1 else 0,
            onSelected = { idx ->
                onSelectGameLanguage(
                    if (idx == 1) Hd2dSettings.GAME_LANG_PT_BR else Hd2dSettings.GAME_LANG_ORIGINAL
                )
            }
        )
    }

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

    // Official Community footer card (GitHub, Discord, Ko-fi, YouTube)
    CommunityHomeCard(
        isLandscape = compactHero,
        onOpenUrl = { url -> openExternal(url) }
    )
}

@Composable
private fun ControlsTabContent(
    settings: Hd2dSettings,
    onUpdateSettings: (Hd2dSettings) -> Unit
) {
    LiquidGlassControlsPreview(settings = settings)
    TouchAndGamepadControlsList(
        settings = settings,
        compact = false,
        initiallyExpanded = true,
        onUpdate = onUpdateSettings
    )
}

@Composable
private fun AboutTabContent(
    settings: Hd2dSettings,
    checkingUpdates: Boolean,
    availableUpdate: ReleaseUpdateInfo?,
    onToggleAutoCheck: (Boolean) -> Unit,
    onCheckUpdatesClick: () -> Unit,
    onOpenUpdateDialog: () -> Unit
) {
    val context = LocalContext.current

    fun openExternal(url: String) {
        runCatching {
            context.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)))
        }
    }

    // Author & Port Identity Card
    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(18.dp),
        color = ZeldaColors.SurfaceCard,
        border = BorderStroke(1.2.dp, ZeldaColors.PicoriGold.safeAlpha(0.42f))
    ) {
        Column(
            modifier = Modifier.padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Text(
                text = stringResource(R.string.app_name),
                style = MaterialTheme.typography.headlineMedium,
                color = ZeldaColors.PicoriGoldBright
            )
            Text(
                text = stringResource(R.string.about_author_line, AuthorLinks.AUTHOR_NAME),
                style = MaterialTheme.typography.titleMedium,
                color = ZeldaColors.HyruleEmerald
            )
            Text(
                text = stringResource(R.string.about_bio),
                style = MaterialTheme.typography.bodyMedium,
                color = ZeldaColors.TextSecondary
            )
            Surface(
                shape = RoundedCornerShape(50),
                color = ZeldaColors.ForestDeep,
                border = BorderStroke(1.dp, ZeldaColors.HyruleEmerald.safeAlpha(0.40f))
            ) {
                Text(
                    text = stringResource(
                        R.string.about_version_badge,
                        BuildConfig.VERSION_NAME
                    ),
                    style = MaterialTheme.typography.labelMedium,
                    color = ZeldaColors.PicoriGoldBright,
                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 5.dp)
                )
            }
        }
    }

    // In-App Auto-Updater Section
    ZeldaSectionCard(
        title = stringResource(R.string.update_section_title),
        initiallyExpanded = true
    ) {
        ZeldaLabeledSwitch(
            label = stringResource(R.string.update_auto_check_label),
            subtitle = stringResource(R.string.update_auto_check_sub),
            checked = settings.autoCheckUpdates,
            onCheckedChange = onToggleAutoCheck
        )
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Button(
                onClick = onCheckUpdatesClick,
                enabled = !checkingUpdates,
                modifier = Modifier
                    .weight(1f)
                    .defaultMinSize(minHeight = 48.dp),
                shape = RoundedCornerShape(12.dp),
                colors = ButtonDefaults.buttonColors(
                    containerColor = ZeldaColors.HyruleEmerald,
                    contentColor = ZeldaColors.ForestDeep
                )
            ) {
                if (checkingUpdates) {
                    CircularProgressIndicator(
                        color = ZeldaColors.ForestDeep,
                        strokeWidth = 2.dp,
                        modifier = Modifier.size(18.dp)
                    )
                } else {
                    Icon(Icons.Rounded.Refresh, contentDescription = null)
                }
                Spacer(modifier = Modifier.width(8.dp))
                Text(
                    text = stringResource(
                        if (checkingUpdates) R.string.update_checking else R.string.update_check_now
                    )
                )
            }
            if (availableUpdate != null) {
                OutlinedButton(
                    onClick = onOpenUpdateDialog,
                    modifier = Modifier.defaultMinSize(minHeight = 48.dp),
                    shape = RoundedCornerShape(12.dp),
                    border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.65f)),
                    colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.PicoriGoldBright)
                ) {
                    Text(availableUpdate.tagName)
                }
            }
        }
    }

    // Open-Source Credits
    ZeldaSectionCard(
        title = stringResource(R.string.about_credits_title),
        initiallyExpanded = true
    ) {
        Text(
            text = stringResource(R.string.about_credits_body),
            style = MaterialTheme.typography.bodyMedium,
            color = ZeldaColors.TextSecondary
        )
        AboutLinkRow(
            icon = Icons.Rounded.Code,
            accent = ZeldaColors.HyruleEmerald,
            title = stringResource(R.string.about_upstream_title),
            subtitle = "github.com/999sian/tmc",
            onClick = { openExternal(AuthorLinks.UPSTREAM_PICORI_URL) }
        )
    }
}

@Composable
private fun AboutLinkRow(
    icon: ImageVector,
    accent: Color,
    title: String,
    subtitle: String,
    onClick: () -> Unit
) {
    val shape = RoundedCornerShape(14.dp)
    var focused by remember { mutableStateOf(false) }
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .defaultMinSize(minHeight = 56.dp)
            .clip(shape)
            .background(ZeldaColors.ForestDeep.safeAlpha(if (focused) 0.94f else 0.76f))
            .border(
                BorderStroke(
                    width = if (focused) 2.dp else 1.dp,
                    color = if (focused) ZeldaColors.PicoriGoldBright else accent.safeAlpha(0.32f)
                ),
                shape
            )
            .onFocusChanged { focused = it.isFocused }
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Box(
            modifier = Modifier
                .size(40.dp)
                .clip(CircleShape)
                .background(accent.safeAlpha(0.16f))
                .border(1.dp, accent.safeAlpha(0.45f), CircleShape),
            contentAlignment = Alignment.Center
        ) {
            Icon(
                imageVector = icon,
                contentDescription = null,
                tint = accent,
                modifier = Modifier.size(20.dp)
            )
        }
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = title,
                style = MaterialTheme.typography.titleMedium,
                color = ZeldaColors.TextPrimary
            )
            Text(
                text = subtitle,
                style = MaterialTheme.typography.labelMedium,
                color = ZeldaColors.TextSecondary
            )
        }
        Icon(
            imageVector = Icons.AutoMirrored.Rounded.OpenInNew,
            contentDescription = null,
            tint = ZeldaColors.PicoriGold.safeAlpha(0.85f),
            modifier = Modifier.size(18.dp)
        )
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
