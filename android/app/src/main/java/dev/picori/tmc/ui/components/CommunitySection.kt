// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.ui.components

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.path
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import dev.picori.tmc.R
import dev.picori.tmc.data.AuthorLinks
import dev.picori.tmc.ui.theme.ZeldaColors
import dev.picori.tmc.ui.theme.safeAlpha

/** Dedicated crisp vector brand icons for the Launcher Home Community section. */
object CommunityBrandIcons {

    val GitHub: ImageVector by lazy {
        ImageVector.Builder(
            name = "GitHub",
            defaultWidth = 24.dp,
            defaultHeight = 24.dp,
            viewportWidth = 24f,
            viewportHeight = 24f
        ).apply {
            path(fill = SolidColor(Color.White)) {
                moveTo(12f, 2f)
                curveTo(6.48f, 2f, 2f, 6.58f, 2f, 12.26f)
                curveTo(2f, 16.8f, 4.87f, 20.64f, 8.84f, 22f)
                curveTo(9.34f, 22.09f, 9.52f, 21.78f, 9.52f, 21.51f)
                curveTo(9.52f, 21.27f, 9.51f, 20.47f, 9.51f, 19.62f)
                curveTo(6.73f, 20.23f, 6.14f, 18.41f, 6.14f, 18.41f)
                curveTo(5.68f, 17.24f, 5.03f, 16.93f, 5.03f, 16.93f)
                curveTo(4.12f, 16.3f, 5.1f, 16.31f, 5.1f, 16.31f)
                curveTo(6.1f, 16.38f, 6.63f, 17.36f, 6.63f, 17.36f)
                curveTo(7.52f, 18.92f, 8.97f, 18.47f, 9.54f, 18.21f)
                curveTo(9.63f, 17.55f, 9.89f, 17.1f, 10.17f, 16.84f)
                curveTo(7.95f, 16.58f, 5.62f, 15.71f, 5.62f, 11.8f)
                curveTo(5.62f, 10.69f, 6.01f, 9.78f, 6.65f, 9.07f)
                curveTo(6.55f, 8.81f, 6.2f, 7.77f, 6.75f, 6.37f)
                curveTo(6.75f, 6.37f, 7.59f, 6.09f, 9.5f, 7.41f)
                curveTo(10.3f, 7.18f, 11.15f, 7.07f, 12f, 7.07f)
                curveTo(12.85f, 7.07f, 13.7f, 7.18f, 14.5f, 7.41f)
                curveTo(16.41f, 6.09f, 17.25f, 6.37f, 17.25f, 6.37f)
                curveTo(17.8f, 7.77f, 17.45f, 8.81f, 17.35f, 9.07f)
                curveTo(17.99f, 9.78f, 18.38f, 10.69f, 18.38f, 11.8f)
                curveTo(18.38f, 15.72f, 16.04f, 16.58f, 13.81f, 16.83f)
                curveTo(14.17f, 17.15f, 14.49f, 17.77f, 14.49f, 18.73f)
                curveTo(14.49f, 20.1f, 14.48f, 21.19f, 14.48f, 21.51f)
                curveTo(14.48f, 21.78f, 14.66f, 22.1f, 15.17f, 22f)
                curveTo(19.14f, 20.64f, 22f, 16.8f, 22f, 12.26f)
                curveTo(22f, 6.58f, 17.52f, 2f, 12f, 2f)
                close()
            }
        }.build()
    }

    val Discord: ImageVector by lazy {
        ImageVector.Builder(
            name = "Discord",
            defaultWidth = 24.dp,
            defaultHeight = 24.dp,
            viewportWidth = 24f,
            viewportHeight = 24f
        ).apply {
            path(fill = SolidColor(Color.White)) {
                moveTo(20.32f, 4.37f)
                curveTo(18.8f, 3.66f, 17.17f, 3.15f, 15.47f, 2.86f)
                curveTo(15.26f, 3.24f, 15.02f, 3.74f, 14.85f, 4.14f)
                curveTo(13.04f, 3.87f, 11.24f, 3.87f, 9.46f, 4.14f)
                curveTo(9.29f, 3.74f, 9.04f, 3.24f, 8.83f, 2.86f)
                curveTo(7.13f, 3.15f, 5.5f, 3.66f, 3.98f, 4.37f)
                curveTo(0.91f, 8.97f, 0.08f, 13.45f, 0.49f, 17.87f)
                curveTo(2.53f, 19.38f, 4.51f, 20.3f, 6.45f, 20.9f)
                curveTo(6.93f, 20.24f, 7.36f, 19.54f, 7.72f, 18.8f)
                curveTo(7.02f, 18.54f, 6.35f, 18.21f, 5.72f, 17.83f)
                curveTo(5.89f, 17.71f, 6.05f, 17.58f, 6.21f, 17.44f)
                curveTo(10.07f, 19.23f, 14.26f, 19.23f, 18.08f, 17.44f)
                curveTo(18.24f, 17.58f, 18.4f, 17.71f, 18.57f, 17.83f)
                curveTo(17.94f, 18.21f, 17.27f, 18.54f, 16.57f, 18.8f)
                curveTo(16.93f, 19.54f, 17.36f, 20.24f, 17.84f, 20.9f)
                curveTo(19.78f, 20.3f, 21.76f, 19.38f, 23.8f, 17.87f)
                curveTo(24.28f, 12.75f, 22.97f, 8.31f, 20.32f, 4.37f)
                close()
                moveTo(8.36f, 15.16f)
                curveTo(7.2f, 15.16f, 6.25f, 14.09f, 6.25f, 12.78f)
                curveTo(6.25f, 11.47f, 7.18f, 10.4f, 8.36f, 10.4f)
                curveTo(9.55f, 10.4f, 10.49f, 11.48f, 10.47f, 12.78f)
                curveTo(10.47f, 14.09f, 9.54f, 15.16f, 8.36f, 15.16f)
                close()
                moveTo(15.93f, 15.16f)
                curveTo(14.77f, 15.16f, 13.82f, 14.09f, 13.82f, 12.78f)
                curveTo(13.82f, 11.47f, 14.75f, 10.4f, 15.93f, 10.4f)
                curveTo(17.12f, 10.4f, 18.06f, 11.48f, 18.04f, 12.78f)
                curveTo(18.04f, 14.09f, 17.12f, 15.16f, 15.93f, 15.16f)
                close()
            }
        }.build()
    }

    val Kofi: ImageVector by lazy {
        ImageVector.Builder(
            name = "Kofi",
            defaultWidth = 24.dp,
            defaultHeight = 24.dp,
            viewportWidth = 24f,
            viewportHeight = 24f
        ).apply {
            // Coffee mug body + handle + heart cutout
            path(fill = SolidColor(Color.White)) {
                moveTo(3f, 6f)
                lineTo(17.5f, 6f)
                curveTo(20f, 6f, 22f, 7.9f, 22f, 10.3f)
                curveTo(22f, 12.7f, 20f, 14.6f, 17.5f, 14.6f)
                lineTo(16.7f, 14.6f)
                curveTo(16.4f, 17.5f, 14.1f, 19.5f, 11.1f, 19.5f)
                lineTo(7.4f, 19.5f)
                curveTo(4.6f, 19.5f, 2.5f, 17.3f, 2.5f, 14.5f)
                lineTo(2.5f, 7.2f)
                curveTo(2.5f, 6.5f, 2.7f, 6f, 3f, 6f)
                close()
                moveTo(17.4f, 12.4f)
                curveTo(18.7f, 12.4f, 19.6f, 11.5f, 19.6f, 10.3f)
                curveTo(19.6f, 9.1f, 18.7f, 8.2f, 17.4f, 8.2f)
                lineTo(16.8f, 8.2f)
                lineTo(16.8f, 12.4f)
                close()
            }
            path(fill = SolidColor(Color(0xFFFF5E5B))) {
                moveTo(9.6f, 16.1f)
                lineTo(6.7f, 13.3f)
                curveTo(5.8f, 12.4f, 5.8f, 10.9f, 6.7f, 10f)
                curveTo(7.6f, 9.2f, 8.9f, 9.3f, 9.6f, 10.2f)
                curveTo(10.3f, 9.3f, 11.6f, 9.2f, 12.5f, 10f)
                curveTo(13.4f, 10.9f, 13.4f, 12.4f, 12.5f, 13.3f)
                close()
            }
        }.build()
    }

    val YouTube: ImageVector by lazy {
        ImageVector.Builder(
            name = "YouTube",
            defaultWidth = 24.dp,
            defaultHeight = 24.dp,
            viewportWidth = 24f,
            viewportHeight = 24f
        ).apply {
            path(fill = SolidColor(Color.White)) {
                moveTo(23.5f, 7.2f)
                curveTo(23.2f, 6.1f, 22.4f, 5.2f, 21.3f, 4.9f)
                curveTo(19.4f, 4.4f, 12f, 4.4f, 12f, 4.4f)
                curveTo(12f, 4.4f, 4.6f, 4.4f, 2.7f, 4.9f)
                curveTo(1.6f, 5.2f, 0.8f, 6.1f, 0.5f, 7.2f)
                curveTo(0f, 9.1f, 0f, 12f, 0f, 12f)
                curveTo(0f, 12f, 0f, 14.9f, 0.5f, 16.8f)
                curveTo(0.8f, 17.9f, 1.6f, 18.8f, 2.7f, 19.1f)
                curveTo(4.6f, 19.6f, 12f, 19.6f, 12f, 19.6f)
                curveTo(12f, 19.6f, 19.4f, 19.6f, 21.3f, 19.1f)
                curveTo(22.4f, 18.8f, 23.2f, 17.9f, 23.5f, 16.8f)
                curveTo(24f, 14.9f, 24f, 12f, 24f, 12f)
                curveTo(24f, 12f, 24f, 9.1f, 23.5f, 7.2f)
                close()
                moveTo(9.6f, 15.2f)
                lineTo(9.6f, 8.8f)
                lineTo(15.8f, 12f)
                close()
            }
        }.build()
    }
}

private data class CommunityItem(
    val title: String,
    val subtitle: String,
    val url: String,
    val icon: ImageVector,
    val accent: Color
)

/**
 * Official Community footer card placed at the bottom of the Main Play tab.
 * Responsive: 4 columns in Landscape, clean 2x2 grid in Portrait; 100% gamepad focusable.
 */
@Composable
fun CommunityHomeCard(
    isLandscape: Boolean,
    onOpenUrl: (String) -> Unit
) {
    val items = listOf(
        CommunityItem(
            title = "GitHub",
            subtitle = AuthorLinks.GITHUB_HANDLE,
            url = AuthorLinks.GITHUB_URL,
            icon = CommunityBrandIcons.GitHub,
            accent = Color(0xFFE6EDF3)
        ),
        CommunityItem(
            title = "Discord",
            subtitle = AuthorLinks.DISCORD_HANDLE,
            url = AuthorLinks.DISCORD_URL,
            icon = CommunityBrandIcons.Discord,
            accent = Color(0xFF7289FF)
        ),
        CommunityItem(
            title = "Ko-fi",
            subtitle = AuthorLinks.KOFI_HANDLE,
            url = AuthorLinks.KOFI_URL,
            icon = CommunityBrandIcons.Kofi,
            accent = Color(0xFFFF6B6B)
        ),
        CommunityItem(
            title = "YouTube",
            subtitle = AuthorLinks.YOUTUBE_HANDLE,
            url = AuthorLinks.YOUTUBE_URL,
            icon = CommunityBrandIcons.YouTube,
            accent = Color(0xFFFF4E45)
        )
    )

    Surface(
        modifier = Modifier.fillMaxWidth(),
        shape = RoundedCornerShape(16.dp),
        color = ZeldaColors.SurfaceCard,
        border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.32f))
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                Text(
                    text = stringResource(R.string.community_section_title),
                    style = MaterialTheme.typography.titleMedium,
                    color = ZeldaColors.PicoriGoldBright
                )
                Text(
                    text = AuthorLinks.AUTHOR_NAME,
                    style = MaterialTheme.typography.labelMedium,
                    color = ZeldaColors.HyruleEmerald
                )
            }

            if (isLandscape) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    items.forEach { item ->
                        CommunityTileButton(
                            item = item,
                            modifier = Modifier.weight(1f),
                            onClick = { onOpenUrl(item.url) }
                        )
                    }
                }
            } else {
                Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        CommunityTileButton(
                            item = items[0],
                            modifier = Modifier.weight(1f),
                            onClick = { onOpenUrl(items[0].url) }
                        )
                        CommunityTileButton(
                            item = items[1],
                            modifier = Modifier.weight(1f),
                            onClick = { onOpenUrl(items[1].url) }
                        )
                    }
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        CommunityTileButton(
                            item = items[2],
                            modifier = Modifier.weight(1f),
                            onClick = { onOpenUrl(items[2].url) }
                        )
                        CommunityTileButton(
                            item = items[3],
                            modifier = Modifier.weight(1f),
                            onClick = { onOpenUrl(items[3].url) }
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun CommunityTileButton(
    item: CommunityItem,
    modifier: Modifier,
    onClick: () -> Unit
) {
    val shape = RoundedCornerShape(14.dp)
    var focused by remember { mutableStateOf(false) }
    Row(
        modifier = modifier
            .defaultMinSize(minHeight = 56.dp)
            .clip(shape)
            .background(ZeldaColors.ForestDeep.safeAlpha(if (focused) 0.96f else 0.78f))
            .border(
                BorderStroke(
                    width = if (focused) 2.dp else 1.dp,
                    color = if (focused) ZeldaColors.PicoriGoldBright else item.accent.safeAlpha(0.38f)
                ),
                shape
            )
            .onFocusChanged { focused = it.isFocused }
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Box(
            modifier = Modifier
                .size(36.dp)
                .clip(CircleShape)
                .background(item.accent.safeAlpha(0.16f))
                .border(1.dp, item.accent.safeAlpha(0.50f), CircleShape),
            contentAlignment = Alignment.Center
        ) {
            Icon(
                imageVector = item.icon,
                contentDescription = item.title,
                tint = item.accent,
                modifier = Modifier.size(20.dp)
            )
        }
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = item.title,
                style = MaterialTheme.typography.labelLarge,
                color = ZeldaColors.TextPrimary,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
            Text(
                text = item.subtitle,
                style = MaterialTheme.typography.labelSmall,
                color = ZeldaColors.TextSecondary,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
        }
    }
}
