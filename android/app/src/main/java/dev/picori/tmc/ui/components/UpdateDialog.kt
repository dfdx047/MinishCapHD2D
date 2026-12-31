// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.ui.components

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Download
import androidx.compose.material.icons.rounded.NewReleases
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import androidx.core.graphics.drawable.toBitmap
import dev.picori.tmc.BuildConfig
import dev.picori.tmc.R
import dev.picori.tmc.ui.theme.ZeldaColors
import dev.picori.tmc.ui.theme.safeAlpha
import dev.picori.tmc.update.DownloadProgress
import dev.picori.tmc.update.ReleaseUpdateInfo
import java.util.Locale

/**
 * Rich visual in-app Update Pop-up showing the project PNG icon, version badge,
 * APK size, trilingual changelog (PT-BR / EN / ES with live chips), live download
 * progress bar (MB + %), and Update Now / Later / Ignore This Version actions.
 */
@Composable
fun UpdateAvailableDialog(
    release: ReleaseUpdateInfo,
    initialLanguage: String,
    downloadProgress: DownloadProgress?,
    downloadError: String?,
    onUpdateNow: () -> Unit,
    onLater: () -> Unit,
    onIgnoreVersion: () -> Unit
) {
    val context = LocalContext.current
    val appIconBitmap = remember(context) {
        runCatching {
            context.packageManager.getApplicationIcon(context.packageName).toBitmap(128, 128).asImageBitmap()
        }.getOrNull()
    }

    var selectedLang by remember(release.tagName, initialLanguage) {
        val norm = initialLanguage.ifBlank { Locale.getDefault().language }.lowercase()
        mutableStateOf(
            when {
                norm.startsWith("pt") -> "pt"
                norm.startsWith("es") -> "es"
                else -> "en"
            }
        )
    }

    val isDownloading = downloadProgress != null
    val apkSizeMb = if (release.apkSizeBytes > 0L) {
        String.format(Locale.US, "%.1f MB", release.apkSizeBytes.toDouble() / (1024.0 * 1024.0))
    } else {
        ""
    }

    Dialog(
        onDismissRequest = { if (!isDownloading) onLater() },
        properties = DialogProperties(usePlatformDefaultWidth = false)
    ) {
        Surface(
            modifier = Modifier
                .fillMaxWidth(0.92f)
                .padding(vertical = 12.dp),
            shape = RoundedCornerShape(20.dp),
            color = ZeldaColors.SurfaceCard,
            border = BorderStroke(1.5.dp, ZeldaColors.PicoriGold.safeAlpha(0.65f))
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(18.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                // Header: Project PNG Icon + Title + Version Transition + APK Size
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(14.dp)
                ) {
                    if (appIconBitmap != null) {
                        Image(
                            bitmap = appIconBitmap,
                            contentDescription = stringResource(R.string.app_name),
                            modifier = Modifier
                                .size(54.dp)
                                .clip(RoundedCornerShape(14.dp))
                                .border(1.2.dp, ZeldaColors.PicoriGold.safeAlpha(0.55f), RoundedCornerShape(14.dp))
                        )
                    } else {
                        Box(
                            modifier = Modifier
                                .size(54.dp)
                                .clip(RoundedCornerShape(14.dp))
                                .background(ZeldaColors.ForestDeep),
                            contentAlignment = Alignment.Center
                        ) {
                            Icon(
                                imageVector = Icons.Rounded.NewReleases,
                                contentDescription = null,
                                tint = ZeldaColors.PicoriGoldBright,
                                modifier = Modifier.size(30.dp)
                            )
                        }
                    }

                    Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                        Text(
                            text = stringResource(R.string.update_dialog_title),
                            style = MaterialTheme.typography.titleLarge,
                            color = ZeldaColors.PicoriGoldBright,
                            fontWeight = FontWeight.Bold
                        )
                        val versionLine = "v${BuildConfig.ENGINE_VERSION}  →  ${release.tagName}" +
                            if (apkSizeMb.isNotEmpty()) "  •  $apkSizeMb" else ""
                        Text(
                            text = versionLine,
                            style = MaterialTheme.typography.labelLarge,
                            color = ZeldaColors.HyruleEmerald
                        )
                    }
                }

                // Trilingual Changelog Language Chips (PT-BR / EN / ES)
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Text(
                        text = stringResource(R.string.update_changelog_label),
                        style = MaterialTheme.typography.labelMedium,
                        color = ZeldaColors.TextSecondary,
                        modifier = Modifier.weight(1f)
                    )
                    listOf("pt" to "PT-BR", "en" to "EN", "es" to "ES").forEach { (code, label) ->
                        val active = selectedLang == code
                        val chipShape = RoundedCornerShape(8.dp)
                        Box(
                            modifier = Modifier
                                .clip(chipShape)
                                .background(
                                    if (active) ZeldaColors.HyruleEmerald.safeAlpha(0.24f)
                                    else ZeldaColors.ForestDeep
                                )
                                .border(
                                    1.dp,
                                    if (active) ZeldaColors.HyruleEmerald else ZeldaColors.PicoriGold.safeAlpha(0.28f),
                                    chipShape
                                )
                                .clickable { selectedLang = code }
                                .padding(horizontal = 10.dp, vertical = 5.dp)
                        ) {
                            Text(
                                text = label,
                                style = MaterialTheme.typography.labelMedium,
                                color = if (active) ZeldaColors.HyruleEmerald else ZeldaColors.TextSecondary
                            )
                        }
                    }
                }

                // Scrollable Changelog Body
                val changelogText = release.changelog.forLanguage(selectedLang)
                    .ifBlank { stringResource(R.string.update_changelog_empty) }
                Surface(
                    modifier = Modifier
                        .fillMaxWidth()
                        .heightIn(min = 110.dp, max = 230.dp),
                    shape = RoundedCornerShape(12.dp),
                    color = ZeldaColors.ForestDeep.safeAlpha(0.88f),
                    border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.22f))
                ) {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .verticalScroll(rememberScrollState())
                            .padding(12.dp)
                    ) {
                        Text(
                            text = changelogText,
                            style = MaterialTheme.typography.bodySmall,
                            color = ZeldaColors.TextPrimary
                        )
                    }
                }

                // Live Download Progress Bar (MB + %)
                if (downloadProgress != null) {
                    val dlMb = downloadProgress.downloadedBytes.toDouble() / (1024.0 * 1024.0)
                    val totMb = downloadProgress.totalBytes.toDouble() / (1024.0 * 1024.0)
                    val pct = (downloadProgress.fraction * 100f).toInt()
                    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween
                        ) {
                            Text(
                                text = stringResource(R.string.update_downloading),
                                style = MaterialTheme.typography.labelMedium,
                                color = ZeldaColors.HyruleEmerald
                            )
                            Text(
                                text = if (totMb > 0.01) {
                                    String.format(Locale.US, "%.1f / %.1f MB (%d%%)", dlMb, totMb, pct)
                                } else {
                                    String.format(Locale.US, "%.1f MB", dlMb)
                                },
                                style = MaterialTheme.typography.labelMedium,
                                color = ZeldaColors.PicoriGoldBright
                            )
                        }
                        LinearProgressIndicator(
                            progress = { downloadProgress.fraction },
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(8.dp)
                                .clip(RoundedCornerShape(4.dp)),
                            color = ZeldaColors.HyruleEmerald,
                            trackColor = ZeldaColors.ForestDeep
                        )
                    }
                }

                if (!downloadError.isNullOrBlank()) {
                    Text(
                        text = stringResource(R.string.update_download_error, downloadError),
                        style = MaterialTheme.typography.labelMedium,
                        color = ZeldaColors.DangerRed
                    )
                }

                // Preserves saves/ROM notice
                Text(
                    text = stringResource(R.string.update_preserves_data_hint),
                    style = MaterialTheme.typography.labelSmall,
                    color = ZeldaColors.TextSecondary
                )

                // Action Buttons
                Button(
                    onClick = onUpdateNow,
                    enabled = !isDownloading,
                    modifier = Modifier
                        .fillMaxWidth()
                        .defaultMinSize(minHeight = 48.dp),
                    shape = RoundedCornerShape(12.dp),
                    colors = ButtonDefaults.buttonColors(
                        containerColor = ZeldaColors.HyruleEmerald,
                        contentColor = ZeldaColors.ForestDeep
                    )
                ) {
                    Icon(Icons.Rounded.Download, contentDescription = null)
                    Spacer(modifier = Modifier.width(8.dp))
                    Text(
                        text = stringResource(R.string.update_action_now),
                        style = MaterialTheme.typography.labelLarge
                    )
                }

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    OutlinedButton(
                        onClick = onLater,
                        enabled = !isDownloading,
                        modifier = Modifier
                            .weight(1f)
                            .defaultMinSize(minHeight = 44.dp),
                        shape = RoundedCornerShape(10.dp),
                        border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.45f)),
                        colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.PicoriGoldBright)
                    ) {
                        Text(stringResource(R.string.update_action_later))
                    }
                    TextButton(
                        onClick = onIgnoreVersion,
                        enabled = !isDownloading,
                        modifier = Modifier
                            .weight(1f)
                            .defaultMinSize(minHeight = 44.dp)
                    ) {
                        Text(
                            text = stringResource(R.string.update_action_ignore),
                            color = ZeldaColors.TextSecondary
                        )
                    }
                }
            }
        }
    }
}
