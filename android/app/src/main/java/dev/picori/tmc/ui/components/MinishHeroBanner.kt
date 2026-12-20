package dev.picori.tmc.ui.components

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithCache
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

/**
 * Custom illustrated Hyrule / Minish Woods hero banner rendered with `Modifier.drawWithCache`
 * (zero per-frame allocations): layered sunlit forest silhouettes, diagonal Picori sun shafts,
 * stylized Four Sword crest, and floating golden forest spores.
 */
@Composable
fun MinishHeroBanner(
    modifier: Modifier = Modifier,
    compact: Boolean = false
) {
    val shape = RoundedCornerShape(20.dp)
    Surface(
        modifier = modifier
            .fillMaxWidth()
            .height(if (compact) 136.dp else 172.dp),
        shape = shape,
        color = ZeldaColors.SurfaceCard,
        border = BorderStroke(1.2.dp, ZeldaColors.PicoriGold.safeAlpha(0.45f))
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
                            Color(0xFF0A2419),
                            Color(0xFF13422E),
                            Color(0xFF091B14)
                        ),
                        start = Offset(0f, 0f),
                        end = Offset(w, h)
                    )

                    val sunGlow = Brush.radialGradient(
                        colors = listOf(
                            ZeldaColors.PicoriGoldBright.safeAlpha(0.32f),
                            ZeldaColors.HyruleEmerald.safeAlpha(0.12f),
                            Color.Transparent
                        ),
                        center = Offset(w * 0.84f, h * 0.24f),
                        radius = maxOf(w, h) * 0.65f
                    )

                    val ray1 = Path().apply {
                        moveTo(w * 0.64f, 0f)
                        lineTo(w * 0.78f, 0f)
                        lineTo(w * 0.48f, h)
                        lineTo(w * 0.32f, h)
                        close()
                    }
                    val ray2 = Path().apply {
                        moveTo(w * 0.83f, 0f)
                        lineTo(w * 0.94f, 0f)
                        lineTo(w * 0.68f, h)
                        lineTo(w * 0.56f, h)
                        close()
                    }

                    // Distant Hyrule Hills & Minish Woods silhouettes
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

                    // Right-side stylized Four Sword + Octagon Crest
                    val cx = w * 0.85f
                    val cy = h * 0.50f
                    val r = minOf(w * 0.10f, h * 0.36f)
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

                    val spores = listOf(
                        Triple(w * 0.14f, h * 0.24f, 2.6f),
                        Triple(w * 0.28f, h * 0.62f, 2.0f),
                        Triple(w * 0.46f, h * 0.30f, 3.0f),
                        Triple(w * 0.58f, h * 0.70f, 2.2f),
                        Triple(w * 0.71f, h * 0.22f, 2.8f),
                        Triple(w * 0.92f, h * 0.68f, 2.4f)
                    )

                    onDrawBehind {
                        drawRect(brush = skyBrush)
                        drawRect(brush = sunGlow)
                        drawPath(ray1, color = ZeldaColors.PicoriGoldBright.safeAlpha(0.08f))
                        drawPath(ray2, color = ZeldaColors.PicoriGoldBright.safeAlpha(0.11f))
                        drawPath(farHills, color = Color(0xFF0A241A).safeAlpha(0.82f))
                        drawPath(nearCanopy, color = ZeldaColors.ForestDeep.safeAlpha(0.88f))

                        // Crest emblem
                        drawPath(crestPath, color = ZeldaColors.ForestDeep.safeAlpha(0.75f))
                        drawPath(
                            crestPath,
                            color = ZeldaColors.PicoriGold.safeAlpha(0.75f),
                            style = Stroke(width = 2.4f)
                        )
                        drawPath(bladePath, color = ZeldaColors.TextPrimary.safeAlpha(0.92f))
                        drawPath(guardPath, color = ZeldaColors.PicoriGoldBright)
                        drawCircle(
                            color = ZeldaColors.HyruleEmerald,
                            radius = r * 0.13f,
                            center = Offset(cx, cy + r * 0.62f)
                        )

                        // Golden forest spores
                        for ((sx, sy, sr) in spores) {
                            drawCircle(
                                color = ZeldaColors.PicoriGoldBright.safeAlpha(0.62f),
                                radius = sr,
                                center = Offset(sx, sy)
                            )
                        }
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
                        color = ZeldaColors.ForestDeep.safeAlpha(0.78f),
                        border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.55f))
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
