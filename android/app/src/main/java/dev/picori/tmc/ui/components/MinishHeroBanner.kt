// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.ui.components

import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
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
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.PlayArrow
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
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.draw.drawWithCache
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import dev.picori.tmc.R
import dev.picori.tmc.ui.theme.ZeldaColors
import dev.picori.tmc.ui.theme.safeAlpha
import kotlin.math.PI
import kotlin.math.sin

private data class SporeSeed(
    val xFrac: Float,
    val yPhase: Float,
    val radius: Float,
    val driftAmp: Float,
    val speedMul: Float,
    val isEmerald: Boolean
)

private val HERO_SPORES = listOf(
    SporeSeed(0.11f, 0.12f, 2.7f, 12f, 1.0f, false),
    SporeSeed(0.22f, 0.58f, 2.1f, 9f, 1.3f, true),
    SporeSeed(0.35f, 0.34f, 3.1f, 14f, 0.9f, false),
    SporeSeed(0.47f, 0.80f, 2.3f, 10f, 1.15f, false),
    SporeSeed(0.58f, 0.22f, 2.8f, 11f, 1.05f, true),
    SporeSeed(0.68f, 0.66f, 2.2f, 8f, 1.25f, false),
    SporeSeed(0.77f, 0.41f, 3.0f, 10f, 0.95f, false),
    SporeSeed(0.88f, 0.18f, 2.5f, 9f, 1.2f, true),
    SporeSeed(0.93f, 0.74f, 2.6f, 8f, 1.1f, false),
    SporeSeed(0.17f, 0.91f, 1.9f, 7f, 1.4f, false)
)

/**
 * Animated illustrated Hyrule / Minish Woods hero banner:
 * - Static forest hills, canopy, and Four Sword crest cached in `Modifier.drawWithCache`
 * - Smooth diagonal light shimmer sweeping across the banner & emblem
 * - Floating golden & emerald Minish Woods spores with gentle sinusoidal sway and sparkle
 */
@Composable
fun MinishHeroBanner(
    modifier: Modifier = Modifier,
    compact: Boolean = false
) {
    val infinite = rememberInfiniteTransition(label = "minishHeroAnim")
    val shimmer by infinite.animateFloat(
        initialValue = -0.35f,
        targetValue = 1.45f,
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 4400, easing = LinearEasing),
            repeatMode = RepeatMode.Restart
        ),
        label = "heroShimmer"
    )
    val sporeClock by infinite.animateFloat(
        initialValue = 0f,
        targetValue = 1f,
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 7200, easing = LinearEasing),
            repeatMode = RepeatMode.Restart
        ),
        label = "heroSpores"
    )
    val crestGlow by infinite.animateFloat(
        initialValue = 0.55f,
        targetValue = 1.0f,
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 2800, easing = FastOutSlowInEasing),
            repeatMode = RepeatMode.Reverse
        ),
        label = "heroCrestGlow"
    )

    val shape = RoundedCornerShape(22.dp)
    Surface(
        modifier = modifier
            .fillMaxWidth()
            .height(if (compact) 142.dp else 182.dp),
        shape = shape,
        color = ZeldaColors.SurfaceCard,
        border = BorderStroke(1.3.dp, ZeldaColors.PicoriGold.safeAlpha(0.42f + 0.22f * crestGlow))
    ) {
        Box(
            modifier = Modifier
                .fillMaxSize()
                .clip(shape)
                .drawWithCache {
                    val w = size.width
                    val h = size.height

                    val skyBrush = Brush.linearGradient(
                        colors = listOf(
                            Color(0xFF071E15),
                            Color(0xFF144732),
                            Color(0xFF081B14)
                        ),
                        start = Offset(0f, 0f),
                        end = Offset(w, h)
                    )

                    val sunGlow = Brush.radialGradient(
                        colors = listOf(
                            ZeldaColors.PicoriGoldBright.safeAlpha(0.34f),
                            ZeldaColors.HyruleEmerald.safeAlpha(0.14f),
                            Color.Transparent
                        ),
                        center = Offset(w * 0.84f, h * 0.26f),
                        radius = maxOf(w, h) * 0.65f
                    )

                    val ray1 = Path().apply {
                        moveTo(w * 0.62f, 0f)
                        lineTo(w * 0.76f, 0f)
                        lineTo(w * 0.46f, h)
                        lineTo(w * 0.30f, h)
                        close()
                    }
                    val ray2 = Path().apply {
                        moveTo(w * 0.82f, 0f)
                        lineTo(w * 0.94f, 0f)
                        lineTo(w * 0.68f, h)
                        lineTo(w * 0.56f, h)
                        close()
                    }

                    val farHills = Path().apply {
                        moveTo(0f, h)
                        lineTo(0f, h * 0.72f)
                        cubicTo(w * 0.18f, h * 0.54f, w * 0.34f, h * 0.76f, w * 0.54f, h * 0.60f)
                        cubicTo(w * 0.72f, h * 0.45f, w * 0.86f, h * 0.68f, w, h * 0.56f)
                        lineTo(w, h)
                        close()
                    }
                    val nearCanopy = Path().apply {
                        moveTo(0f, h)
                        lineTo(0f, h * 0.84f)
                        cubicTo(w * 0.16f, h * 0.76f, w * 0.30f, h * 0.92f, w * 0.48f, h * 0.80f)
                        cubicTo(w * 0.68f, h * 0.68f, w * 0.84f, h * 0.88f, w, h * 0.78f)
                        lineTo(w, h)
                        close()
                    }

                    val cx = w * 0.85f
                    val cy = h * 0.50f
                    val r = minOf(w * 0.105f, h * 0.36f)
                    val crestPath = Path().apply {
                        moveTo(cx, cy - r)
                        lineTo(cx + r * 0.78f, cy - r * 0.45f)
                        lineTo(cx + r * 0.78f, cy + r * 0.45f)
                        lineTo(cx, cy + r)
                        lineTo(cx - r * 0.78f, cy + r * 0.45f)
                        lineTo(cx - r * 0.78f, cy - r * 0.45f)
                        close()
                    }
                    val bladePath = Path().apply {
                        moveTo(cx, cy - r * 0.78f)
                        lineTo(cx + r * 0.13f, cy - r * 0.48f)
                        lineTo(cx + r * 0.10f, cy + r * 0.34f)
                        lineTo(cx - r * 0.10f, cy + r * 0.34f)
                        lineTo(cx - r * 0.13f, cy - r * 0.48f)
                        close()
                    }
                    val guardPath = Path().apply {
                        moveTo(cx - r * 0.38f, cy + r * 0.30f)
                        lineTo(cx + r * 0.38f, cy + r * 0.30f)
                        lineTo(cx + r * 0.28f, cy + r * 0.46f)
                        lineTo(cx - r * 0.28f, cy + r * 0.46f)
                        close()
                    }
                    val glassTopEdge = Brush.verticalGradient(
                        colors = listOf(Color.White.safeAlpha(0.14f), Color.Transparent),
                        startY = 0f,
                        endY = h * 0.28f
                    )

                    onDrawBehind {
                        drawRect(brush = skyBrush)
                        drawRect(brush = sunGlow)
                        drawPath(ray1, color = ZeldaColors.PicoriGoldBright.safeAlpha(0.07f + 0.03f * crestGlow))
                        drawPath(ray2, color = ZeldaColors.PicoriGoldBright.safeAlpha(0.10f + 0.04f * crestGlow))
                        drawPath(farHills, color = Color(0xFF0A241A).safeAlpha(0.82f))
                        drawPath(nearCanopy, color = ZeldaColors.ForestDeep.safeAlpha(0.88f))

                        // Animated diagonal liquid-light shimmer sweeping across the banner
                        val sweepX = w * shimmer
                        val sheenBrush = Brush.linearGradient(
                            colors = listOf(
                                Color.Transparent,
                                ZeldaColors.PicoriGoldBright.safeAlpha(0.13f),
                                Color.White.safeAlpha(0.16f),
                                ZeldaColors.HyruleEmerald.safeAlpha(0.09f),
                                Color.Transparent
                            ),
                            start = Offset(sweepX - w * 0.22f, 0f),
                            end = Offset(sweepX + w * 0.18f, h)
                        )
                        drawRect(brush = sheenBrush)

                        // Pulsing aura behind Four Sword crest
                        drawCircle(
                            brush = Brush.radialGradient(
                                colors = listOf(
                                    ZeldaColors.HyruleEmerald.safeAlpha(0.28f * crestGlow),
                                    ZeldaColors.PicoriGoldBright.safeAlpha(0.14f * crestGlow),
                                    Color.Transparent
                                ),
                                center = Offset(cx, cy),
                                radius = r * 1.45f
                            ),
                            radius = r * 1.45f,
                            center = Offset(cx, cy)
                        )

                        // Crest emblem
                        drawPath(crestPath, color = ZeldaColors.ForestDeep.safeAlpha(0.76f))
                        drawPath(
                            crestPath,
                            color = ZeldaColors.PicoriGold.safeAlpha(0.72f + 0.22f * crestGlow),
                            style = Stroke(width = 2.5f)
                        )
                        drawPath(bladePath, color = ZeldaColors.TextPrimary.safeAlpha(0.95f))
                        drawPath(guardPath, color = ZeldaColors.PicoriGoldBright)
                        drawCircle(
                            color = ZeldaColors.HyruleEmerald,
                            radius = r * (0.12f + 0.025f * crestGlow),
                            center = Offset(cx, cy + r * 0.62f)
                        )

                        // Animated floating Minish Woods spores & sparkles
                        for (seed in HERO_SPORES) {
                            val t = (sporeClock * seed.speedMul + seed.yPhase) % 1.0f
                            val py = h * (1.06f - t * 1.12f)
                            val sway = sin((t * 2.0 * PI) + seed.xFrac * 10.0).toFloat() * seed.driftAmp
                            val px = (w * seed.xFrac + sway).coerceIn(4f, w - 4f)
                            val twinkle = (0.35f + 0.65f * (0.5f + 0.5f * sin(t * 6.0 * PI).toFloat()))
                            val fadeEdge = sin(t.coerceIn(0f, 1f) * PI).toFloat().coerceIn(0f, 1f)
                            val alpha = (twinkle * fadeEdge * 0.88f).coerceIn(0f, 1f)
                            val baseColor = if (seed.isEmerald) ZeldaColors.HyruleEmerald else ZeldaColors.PicoriGoldBright

                            drawCircle(
                                color = baseColor.safeAlpha(alpha * 0.28f),
                                radius = seed.radius * 2.8f,
                                center = Offset(px, py)
                            )
                            drawCircle(
                                color = baseColor.safeAlpha(alpha),
                                radius = seed.radius,
                                center = Offset(px, py)
                            )
                        }

                        // Subtle Liquid Glass specular reflection along top edge
                        drawRect(brush = glassTopEdge)
                    }
                }
        ) {
            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(horizontal = 18.dp, vertical = 14.dp),
                verticalArrangement = Arrangement.SpaceBetween
            ) {
                Row(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Surface(
                        shape = RoundedCornerShape(50),
                        color = ZeldaColors.ForestDeep.safeAlpha(0.76f),
                        border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.58f))
                    ) {
                        Text(
                            text = stringResource(R.string.hero_badge),
                            style = MaterialTheme.typography.labelMedium,
                            color = ZeldaColors.PicoriGoldBright,
                            modifier = Modifier.padding(horizontal = 10.dp, vertical = 4.dp)
                        )
                    }
                }

                Column(modifier = Modifier.fillMaxWidth(0.74f)) {
                    Text(
                        text = stringResource(R.string.app_name),
                        style = MaterialTheme.typography.headlineMedium,
                        color = ZeldaColors.TextPrimary
                    )
                    Text(
                        text = stringResource(R.string.app_subtitle),
                        style = MaterialTheme.typography.labelLarge,
                        color = ZeldaColors.HyruleEmerald
                    )
                    if (!compact) {
                        Spacer(modifier = Modifier.height(4.dp))
                        Text(
                            text = stringResource(R.string.hero_tagline),
                            style = MaterialTheme.typography.bodyMedium,
                            color = ZeldaColors.TextSecondary,
                            maxLines = 2
                        )
                    }
                }
            }
        }
    }
}

/**
 * Animated Primary CTA Button ("Enter Hyrule") with sweeping light sheen,
 * pulsing Picori Gold / Hyrule Emerald border glow, and Liquid Glass top specular highlight.
 */
@Composable
fun AnimatedHyrulePlayButton(
    text: String,
    enabled: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier
) {
    val infinite = rememberInfiniteTransition(label = "playCtaAnim")
    val sheen by infinite.animateFloat(
        initialValue = -0.4f,
        targetValue = 1.5f,
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 2700, easing = LinearEasing),
            repeatMode = RepeatMode.Restart
        ),
        label = "ctaSheen"
    )
    val pulse by infinite.animateFloat(
        initialValue = 0.65f,
        targetValue = 1.0f,
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 1900, easing = FastOutSlowInEasing),
            repeatMode = RepeatMode.Reverse
        ),
        label = "ctaPulse"
    )

    val shape = RoundedCornerShape(16.dp)
    val bgBrush = if (enabled) {
        Brush.horizontalGradient(
            colors = listOf(
                Color(0xFF1EB86E),
                ZeldaColors.HyruleEmerald,
                Color(0xFF56E9A3)
            )
        )
    } else {
        Brush.horizontalGradient(
            colors = listOf(ZeldaColors.SurfaceElevated, ZeldaColors.SurfaceCard)
        )
    }

    var focused by remember { mutableStateOf(false) }

    Box(
        modifier = modifier
            .fillMaxWidth()
            .defaultMinSize(minHeight = 58.dp)
            .clip(shape)
            .background(bgBrush)
            .drawBehind {
                if (enabled) {
                    val w = size.width
                    val h = size.height
                    // Soft top glass specular sheen
                    drawRect(
                        brush = Brush.verticalGradient(
                            colors = listOf(Color.White.safeAlpha(0.28f), Color.Transparent),
                            startY = 0f,
                            endY = h * 0.48f
                        )
                    )
                    // Sweeping diagonal light highlight
                    val sx = w * sheen
                    drawRect(
                        brush = Brush.linearGradient(
                            colors = listOf(
                                Color.Transparent,
                                Color.White.safeAlpha(0.32f),
                                ZeldaColors.PicoriGoldBright.safeAlpha(0.36f),
                                Color.Transparent
                            ),
                            start = Offset(sx - w * 0.16f, 0f),
                            end = Offset(sx + w * 0.14f, h)
                        )
                    )
                    // Tiny animated golden sparkles along the CTA
                    val p1x = w * ((sheen * 0.7f + 0.18f).mod(1f))
                    val p2x = w * ((sheen * 0.55f + 0.62f).mod(1f))
                    drawCircle(
                        color = Color.White.safeAlpha(0.55f * pulse),
                        radius = 2.4f,
                        center = Offset(p1x, h * 0.28f)
                    )
                    drawCircle(
                        color = ZeldaColors.PicoriGoldBright.safeAlpha(0.65f * pulse),
                        radius = 2.0f,
                        center = Offset(p2x, h * 0.72f)
                    )
                }
            }
            .border(
                BorderStroke(
                    width = when {
                        focused -> 2.8.dp
                        enabled -> 1.5.dp
                        else -> 1.dp
                    },
                    color = when {
                        focused -> Color.White
                        enabled -> ZeldaColors.PicoriGoldBright.safeAlpha(0.55f + 0.35f * pulse)
                        else -> ZeldaColors.PicoriGold.safeAlpha(0.38f)
                    }
                ),
                shape = shape
            )
            .onFocusChanged { focused = it.isFocused }
            .clickable(onClick = onClick)
            .padding(horizontal = 20.dp, vertical = 14.dp),
        contentAlignment = Alignment.Center
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.Center
        ) {
            Icon(
                imageVector = Icons.Rounded.PlayArrow,
                contentDescription = null,
                tint = if (enabled) ZeldaColors.ForestDeep else ZeldaColors.TextMuted
            )
            Spacer(modifier = Modifier.width(8.dp))
            Text(
                text = text,
                style = MaterialTheme.typography.titleMedium,
                color = if (enabled) ZeldaColors.ForestDeep else ZeldaColors.TextMuted
            )
        }
    }
}
