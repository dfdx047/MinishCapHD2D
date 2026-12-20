package dev.picori.tmc.ui.ingame

import android.view.HapticFeedbackConstants
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.displayCutoutPadding
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import dev.picori.tmc.NativeBridge
import dev.picori.tmc.R
import dev.picori.tmc.data.Hd2dSettings
import dev.picori.tmc.ui.theme.ZeldaColors
import dev.picori.tmc.ui.theme.safeAlpha
import kotlin.math.atan2
import kotlin.math.hypot

/**
 * Custom Liquid Glass multi-touch GBA controls crafted specifically for
 * The Legend of Zelda: The Minish Cap.
 *
 * Features curved glass specular reflections, iridescent Picori Gold & Hyrule Emerald rims,
 * smooth 8-way diagonal D-Pad, ergonomic height offset, and zero-lag atomic bitmask publishing.
 */
@Composable
fun ZeldaTouchControls(
    settings: Hd2dSettings,
    onMaskChanged: (Int) -> Unit,
    modifier: Modifier = Modifier
) {
    val view = LocalView.current
    var dpadMask by remember { mutableIntStateOf(0) }
    var btnAMask by remember { mutableIntStateOf(0) }
    var btnBMask by remember { mutableIntStateOf(0) }
    var btnLMask by remember { mutableIntStateOf(0) }
    var btnRMask by remember { mutableIntStateOf(0) }
    var btnStartMask by remember { mutableIntStateOf(0) }
    var btnSelectMask by remember { mutableIntStateOf(0) }

    fun publishMask() {
        val total = dpadMask or btnAMask or btnBMask or btnLMask or btnRMask or btnStartMask or btnSelectMask
        onMaskChanged(total)
    }

    fun hapticTap() {
        if (settings.hapticsEnabled) {
            view.performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP)
        }
    }

    DisposableEffect(Unit) {
        onDispose { onMaskChanged(0) }
    }

    val scale = settings.touchScale.coerceIn(0.75f, 1.35f)
    val opacity = settings.touchOpacity.coerceIn(0.25f, 1.0f)
    val glassGlow = settings.touchGlassGlow.coerceIn(0.20f, 1.40f)
    val bottomOffset = settings.touchBottomOffsetDp.coerceIn(4f, 48f).dp
    val dpadSize = (152f * scale).dp
    val faceBtnSize = (68f * scale).dp

    Box(
        modifier = modifier
            .fillMaxSize()
            .displayCutoutPadding()
            .padding(horizontal = 16.dp, vertical = 12.dp)
            .alpha(opacity)
    ) {
        // Top-Left: L shoulder (Kinstone / Secondary)
        LiquidGlassShoulderButton(
            label = stringResource(R.string.btn_l),
            hint = stringResource(R.string.touch_hint_l),
            pressed = btnLMask != 0,
            accent = ZeldaColors.PicoriGoldBright,
            glassGlow = glassGlow,
            modifier = Modifier.align(Alignment.TopStart).padding(top = 34.dp),
            onPressChange = { down ->
                if (down && btnLMask == 0) hapticTap()
                btnLMask = if (down) NativeBridge.GBA_MASK_L else 0
                publishMask()
            }
        )

        // Top-Right: R shoulder (Roll / Interact / Grab)
        LiquidGlassShoulderButton(
            label = stringResource(R.string.btn_r),
            hint = stringResource(R.string.touch_hint_r),
            pressed = btnRMask != 0,
            accent = ZeldaColors.HyruleEmerald,
            glassGlow = glassGlow,
            modifier = Modifier.align(Alignment.TopEnd).padding(top = 34.dp, end = 48.dp),
            onPressChange = { down ->
                if (down && btnRMask == 0) hapticTap()
                btnRMask = if (down) NativeBridge.GBA_MASK_R else 0
                publishMask()
            }
        )

        // Bottom-Left: Liquid Glass 8-way D-Pad
        LiquidGlassDpad(
            size = dpadSize,
            activeMask = dpadMask,
            glassGlow = glassGlow,
            modifier = Modifier
                .align(Alignment.BottomStart)
                .padding(bottom = bottomOffset, start = 6.dp),
            onMaskChange = { nextMask ->
                if (nextMask != dpadMask) {
                    if (nextMask != 0 && dpadMask == 0) hapticTap()
                    dpadMask = nextMask
                    publishMask()
                }
            }
        )

        // Bottom-Center: SELECT (Ezlo) & START (Menu)
        Row(
            modifier = Modifier
                .align(Alignment.BottomCenter)
                .padding(bottom = (bottomOffset.value * 0.45f).dp),
            horizontalArrangement = Arrangement.spacedBy(16.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            LiquidGlassPillButton(
                label = stringResource(R.string.btn_select),
                subLabel = stringResource(R.string.touch_hint_select),
                pressed = btnSelectMask != 0,
                glassGlow = glassGlow,
                onPressChange = { down ->
                    if (down && btnSelectMask == 0) hapticTap()
                    btnSelectMask = if (down) NativeBridge.GBA_MASK_SELECT else 0
                    publishMask()
                }
            )
            LiquidGlassPillButton(
                label = stringResource(R.string.btn_start),
                subLabel = stringResource(R.string.touch_hint_start),
                pressed = btnStartMask != 0,
                glassGlow = glassGlow,
                onPressChange = { down ->
                    if (down && btnStartMask == 0) hapticTap()
                    btnStartMask = if (down) NativeBridge.GBA_MASK_START else 0
                    publishMask()
                }
            )
        }

        // Bottom-Right: B (Item) & A (Sword / Action) Liquid Glass orbs
        val isXbox = settings.buttonLayout == Hd2dSettings.LAYOUT_XBOX
        Box(
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(bottom = bottomOffset, end = 8.dp)
                .size(width = faceBtnSize * 2.30f, height = faceBtnSize * 1.72f)
        ) {
            val leftIsA = isXbox
            LiquidGlassFaceButton(
                label = stringResource(if (leftIsA) R.string.btn_a else R.string.btn_b),
                roleHint = stringResource(if (leftIsA) R.string.touch_hint_a else R.string.touch_hint_b),
                size = faceBtnSize,
                pressed = if (leftIsA) btnAMask != 0 else btnBMask != 0,
                accent = if (leftIsA) ZeldaColors.HyruleEmerald else ZeldaColors.PicoriGoldBright,
                glassGlow = glassGlow,
                modifier = Modifier.align(Alignment.BottomStart),
                onPressChange = { down ->
                    if (leftIsA) {
                        if (down && btnAMask == 0) hapticTap()
                        btnAMask = if (down) NativeBridge.GBA_MASK_A else 0
                    } else {
                        if (down && btnBMask == 0) hapticTap()
                        btnBMask = if (down) NativeBridge.GBA_MASK_B else 0
                    }
                    publishMask()
                }
            )
            LiquidGlassFaceButton(
                label = stringResource(if (leftIsA) R.string.btn_b else R.string.btn_a),
                roleHint = stringResource(if (leftIsA) R.string.touch_hint_b else R.string.touch_hint_a),
                size = faceBtnSize,
                pressed = if (leftIsA) btnBMask != 0 else btnAMask != 0,
                accent = if (leftIsA) ZeldaColors.PicoriGoldBright else ZeldaColors.HyruleEmerald,
                glassGlow = glassGlow,
                modifier = Modifier.align(Alignment.TopEnd),
                onPressChange = { down ->
                    if (leftIsA) {
                        if (down && btnBMask == 0) hapticTap()
                        btnBMask = if (down) NativeBridge.GBA_MASK_B else 0
                    } else {
                        if (down && btnAMask == 0) hapticTap()
                        btnAMask = if (down) NativeBridge.GBA_MASK_A else 0
                    }
                    publishMask()
                }
            )
        }
    }
}

/**
 * Interactive live preview card shown in the Launcher's dedicated Controls tab so the player
 * can see and test the Liquid Glass styling, scale, opacity, glow, and Nintendo/Xbox layout.
 */
@Composable
fun LiquidGlassControlsPreview(
    settings: Hd2dSettings,
    modifier: Modifier = Modifier
) {
    var previewDpad by remember { mutableIntStateOf(0) }
    var previewA by remember { mutableIntStateOf(0) }
    var previewB by remember { mutableIntStateOf(0) }

    val opacity = settings.touchOpacity.coerceIn(0.25f, 1.0f)
    val glassGlow = settings.touchGlassGlow.coerceIn(0.20f, 1.40f)
    val scale = (settings.touchScale * 0.72f).coerceIn(0.55f, 0.96f)
    val isXbox = settings.buttonLayout == Hd2dSettings.LAYOUT_XBOX

    val shape = RoundedCornerShape(18.dp)
    Surface(
        modifier = modifier
            .fillMaxWidth()
            .height(188.dp),
        shape = shape,
        color = Color(0xFF0B251B),
        border = BorderStroke(1.2.dp, ZeldaColors.PicoriGold.safeAlpha(0.38f))
    ) {
        Box(
            modifier = Modifier
                .fillMaxSize()
                .clip(shape)
                .drawBehind {
                    // Miniature sunlit Hyrule backdrop behind the Liquid Glass preview
                    drawRect(
                        brush = Brush.linearGradient(
                            colors = listOf(Color(0xFF153E2A), Color(0xFF215B3C), Color(0xFF0E291D))
                        )
                    )
                    drawCircle(
                        brush = Brush.radialGradient(
                            colors = listOf(ZeldaColors.PicoriGoldBright.safeAlpha(0.24f), Color.Transparent),
                            center = Offset(size.width * 0.5f, size.height * 0.25f),
                            radius = size.width * 0.55f
                        )
                    )
                }
                .padding(horizontal = 14.dp, vertical = 10.dp)
        ) {
            Text(
                text = stringResource(R.string.controls_preview_badge),
                style = MaterialTheme.typography.labelMedium,
                color = ZeldaColors.PicoriGoldBright.safeAlpha(0.9f),
                modifier = Modifier.align(Alignment.TopCenter)
            )

            Row(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(top = 18.dp)
                    .alpha(opacity),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                LiquidGlassDpad(
                    size = (124f * scale).dp,
                    activeMask = previewDpad,
                    glassGlow = glassGlow,
                    onMaskChange = { previewDpad = it }
                )

                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    LiquidGlassPillButton(
                        label = stringResource(R.string.btn_select),
                        subLabel = stringResource(R.string.touch_hint_select),
                        pressed = false,
                        glassGlow = glassGlow,
                        onPressChange = {}
                    )
                    LiquidGlassPillButton(
                        label = stringResource(R.string.btn_start),
                        subLabel = stringResource(R.string.touch_hint_start),
                        pressed = false,
                        glassGlow = glassGlow,
                        onPressChange = {}
                    )
                }

                val btnDp = (58f * scale).dp
                Box(modifier = Modifier.size(width = btnDp * 2.15f, height = btnDp * 1.55f)) {
                    val leftIsA = isXbox
                    LiquidGlassFaceButton(
                        label = stringResource(if (leftIsA) R.string.btn_a else R.string.btn_b),
                        roleHint = stringResource(if (leftIsA) R.string.touch_hint_a else R.string.touch_hint_b),
                        size = btnDp,
                        pressed = if (leftIsA) previewA != 0 else previewB != 0,
                        accent = if (leftIsA) ZeldaColors.HyruleEmerald else ZeldaColors.PicoriGoldBright,
                        glassGlow = glassGlow,
                        modifier = Modifier.align(Alignment.BottomStart),
                        onPressChange = { d -> if (leftIsA) previewA = if (d) 1 else 0 else previewB = if (d) 1 else 0 }
                    )
                    LiquidGlassFaceButton(
                        label = stringResource(if (leftIsA) R.string.btn_b else R.string.btn_a),
                        roleHint = stringResource(if (leftIsA) R.string.touch_hint_b else R.string.touch_hint_a),
                        size = btnDp,
                        pressed = if (leftIsA) previewB != 0 else previewA != 0,
                        accent = if (leftIsA) ZeldaColors.PicoriGoldBright else ZeldaColors.HyruleEmerald,
                        glassGlow = glassGlow,
                        modifier = Modifier.align(Alignment.TopEnd),
                        onPressChange = { d -> if (leftIsA) previewB = if (d) 1 else 0 else previewA = if (d) 1 else 0 }
                    )
                }
            }
        }
    }
}

private fun DrawScope.drawLiquidGlassOrb(
    center: Offset,
    radius: Float,
    accent: Color,
    pressed: Boolean,
    glassGlow: Float
) {
    val g = glassGlow.coerceIn(0.20f, 1.40f)
    // Soft outer halo on press
    if (pressed) {
        drawCircle(
            brush = Brush.radialGradient(
                colors = listOf(accent.safeAlpha(0.55f), accent.safeAlpha(0.16f), Color.Transparent),
                center = center,
                radius = radius * 1.25f
            ),
            radius = radius * 1.25f,
            center = center
        )
    }

    // Frosted dark emerald glass body
    drawCircle(
        brush = Brush.radialGradient(
            colors = listOf(
                if (pressed) accent.safeAlpha(0.46f) else Color(0xFF173629).safeAlpha(0.62f),
                Color(0xFF071610).safeAlpha(0.74f)
            ),
            center = Offset(center.x - radius * 0.18f, center.y - radius * 0.22f),
            radius = radius * 1.15f
        ),
        radius = radius,
        center = center
    )

    // Upper curved Liquid Glass specular dome highlight
    drawOval(
        brush = Brush.verticalGradient(
            colors = listOf(
                Color.White.safeAlpha((0.36f * g).coerceIn(0f, 0.55f)),
                Color.White.safeAlpha((0.06f * g).coerceIn(0f, 0.18f)),
                Color.Transparent
            ),
            startY = center.y - radius * 0.92f,
            endY = center.y + radius * 0.12f
        ),
        topLeft = Offset(center.x - radius * 0.72f, center.y - radius * 0.88f),
        size = Size(radius * 1.44f, radius * 0.92f)
    )

    // Bottom refracted caustic crescent
    drawArc(
        color = accent.safeAlpha((0.42f * g).coerceIn(0f, 0.75f)),
        startAngle = 25f,
        sweepAngle = 130f,
        useCenter = false,
        topLeft = Offset(center.x - radius * 0.86f, center.y - radius * 0.86f),
        size = Size(radius * 1.72f, radius * 1.72f),
        style = Stroke(width = 2.6f)
    )

    // Iridescent Liquid Glass rim
    drawCircle(
        brush = Brush.linearGradient(
            colors = listOf(
                Color.White.safeAlpha((0.62f * g).coerceIn(0f, 0.88f)),
                accent.safeAlpha(if (pressed) 0.95f else (0.68f * g).coerceIn(0f, 0.9f)),
                ZeldaColors.PicoriGoldBright.safeAlpha((0.35f * g).coerceIn(0f, 0.65f))
            ),
            start = Offset(center.x - radius, center.y - radius),
            end = Offset(center.x + radius, center.y + radius)
        ),
        radius = radius - 1.5f,
        center = center,
        style = Stroke(width = if (pressed) 3.4f else 2.2f)
    )
}

@Composable
private fun LiquidGlassDpad(
    size: Dp,
    activeMask: Int,
    glassGlow: Float,
    modifier: Modifier = Modifier,
    onMaskChange: (Int) -> Unit
) {
    val g = glassGlow.coerceIn(0.20f, 1.40f)
    Box(
        modifier = modifier
            .size(size)
            .clip(CircleShape)
            .pointerInput(Unit) {
                awaitEachGesture {
                    while (true) {
                        val event = awaitPointerEvent()
                        val pressed = event.changes.firstOrNull { it.pressed }
                        if (pressed == null) {
                            onMaskChange(0)
                            break
                        }
                        pressed.consume()
                        val cx = this.size.width * 0.5f
                        val cy = this.size.height * 0.5f
                        val dx = pressed.position.x - cx
                        val dy = pressed.position.y - cy
                        val dist = hypot(dx, dy)
                        val deadzone = this.size.width * 0.13f
                        if (dist < deadzone) {
                            onMaskChange(0)
                        } else {
                            val deg = Math.toDegrees(atan2(dy.toDouble(), dx.toDouble()))
                            var mask = 0
                            if (deg in -67.5..67.5) mask = mask or NativeBridge.GBA_MASK_RIGHT
                            if (deg >= 112.5 || deg <= -112.5) mask = mask or NativeBridge.GBA_MASK_LEFT
                            if (deg in 22.5..157.5) mask = mask or NativeBridge.GBA_MASK_DOWN
                            if (deg in -157.5..-22.5) mask = mask or NativeBridge.GBA_MASK_UP
                            onMaskChange(mask)
                        }
                    }
                }
            }
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            val w = this.size.width
            val h = this.size.height
            val cx = w * 0.5f
            val cy = h * 0.5f
            val armW = w * 0.31f
            val centerOff = (w - armW) * 0.5f
            val corner = CornerRadius(w * 0.10f, w * 0.10f)

            // Frosted outer liquid-glass halo disc
            drawCircle(
                brush = Brush.radialGradient(
                    colors = listOf(Color(0xFF123024).safeAlpha(0.46f), Color(0xFF06120D).safeAlpha(0.56f)),
                    center = Offset(cx, cy),
                    radius = w * 0.49f
                ),
                radius = w * 0.49f,
                center = Offset(cx, cy)
            )
            drawCircle(
                brush = Brush.linearGradient(
                    colors = listOf(
                        Color.White.safeAlpha((0.40f * g).coerceIn(0f, 0.70f)),
                        ZeldaColors.HyruleEmerald.safeAlpha((0.35f * g).coerceIn(0f, 0.65f)),
                        ZeldaColors.PicoriGold.safeAlpha((0.35f * g).coerceIn(0f, 0.65f))
                    )
                ),
                radius = w * 0.485f,
                center = Offset(cx, cy),
                style = Stroke(width = 1.8f)
            )

            // Cross glass body
            val crossFill = Brush.verticalGradient(
                colors = listOf(
                    Color(0xFF1F4D3A).safeAlpha(0.70f),
                    Color(0xFF0B2219).safeAlpha(0.78f)
                )
            )
            val crossBorder = Brush.linearGradient(
                colors = listOf(
                    Color.White.safeAlpha((0.55f * g).coerceIn(0f, 0.80f)),
                    ZeldaColors.PicoriGoldBright.safeAlpha((0.45f * g).coerceIn(0f, 0.72f))
                )
            )
            drawRoundRect(crossFill, Offset(centerOff, h * 0.08f), Size(armW, h * 0.84f), corner)
            drawRoundRect(crossFill, Offset(w * 0.08f, centerOff), Size(w * 0.84f, armW), corner)
            drawRoundRect(crossBorder, Offset(centerOff, h * 0.08f), Size(armW, h * 0.84f), corner, style = Stroke(1.6f))
            drawRoundRect(crossBorder, Offset(w * 0.08f, centerOff), Size(w * 0.84f, armW), corner, style = Stroke(1.6f))

            // Specular liquid glass shine on top cross arm
            drawRoundRect(
                brush = Brush.verticalGradient(
                    colors = listOf(Color.White.safeAlpha((0.28f * g).coerceIn(0f, 0.48f)), Color.Transparent),
                    startY = h * 0.09f,
                    endY = h * 0.34f
                ),
                topLeft = Offset(centerOff + 3f, h * 0.09f),
                size = Size(armW - 6f, h * 0.25f),
                cornerRadius = corner
            )

            // Active directional liquid glow
            val hi = Brush.radialGradient(
                colors = listOf(ZeldaColors.HyruleEmerald.safeAlpha(0.88f), ZeldaColors.HyruleEmerald.safeAlpha(0.32f))
            )
            if ((activeMask and NativeBridge.GBA_MASK_UP) != 0) {
                drawRoundRect(hi, Offset(centerOff + 3f, h * 0.09f), Size(armW - 6f, h * 0.30f), corner)
            }
            if ((activeMask and NativeBridge.GBA_MASK_DOWN) != 0) {
                drawRoundRect(hi, Offset(centerOff + 3f, h * 0.61f), Size(armW - 6f, h * 0.30f), corner)
            }
            if ((activeMask and NativeBridge.GBA_MASK_LEFT) != 0) {
                drawRoundRect(hi, Offset(w * 0.09f, centerOff + 3f), Size(w * 0.30f, armW - 6f), corner)
            }
            if ((activeMask and NativeBridge.GBA_MASK_RIGHT) != 0) {
                drawRoundRect(hi, Offset(w * 0.61f, centerOff + 3f), Size(w * 0.30f, armW - 6f), corner)
            }

            // Faceted Picori diamond jewel at D-Pad center
            val jr = armW * 0.28f
            val diamond = Path().apply {
                moveTo(cx, cy - jr)
                lineTo(cx + jr, cy)
                lineTo(cx, cy + jr)
                lineTo(cx - jr, cy)
                close()
            }
            drawPath(diamond, color = ZeldaColors.PicoriGoldBright.safeAlpha(0.75f))
            drawPath(diamond, color = Color.White.safeAlpha(0.55f), style = Stroke(1.3f))
        }
    }
}

@Composable
private fun LiquidGlassFaceButton(
    label: String,
    roleHint: String,
    size: Dp,
    pressed: Boolean,
    accent: Color,
    glassGlow: Float,
    modifier: Modifier = Modifier,
    onPressChange: (Boolean) -> Unit
) {
    Box(
        modifier = modifier
            .size(size)
            .clip(CircleShape)
            .drawBehind {
                drawLiquidGlassOrb(
                    center = Offset(this.size.width * 0.5f, this.size.height * 0.5f),
                    radius = minOf(this.size.width, this.size.height) * 0.47f,
                    accent = accent,
                    pressed = pressed,
                    glassGlow = glassGlow
                )
            }
            .pointerInput(Unit) {
                awaitEachGesture {
                    while (true) {
                        val ev = awaitPointerEvent()
                        val anyDown = ev.changes.any { it.pressed }
                        ev.changes.forEach { it.consume() }
                        onPressChange(anyDown)
                        if (!anyDown) break
                    }
                }
            },
        contentAlignment = Alignment.Center
    ) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Text(
                text = label,
                style = MaterialTheme.typography.titleLarge,
                color = if (pressed) Color.White else accent
            )
            Text(
                text = roleHint,
                fontSize = 8.5.sp,
                lineHeight = 9.sp,
                color = if (pressed) Color.White.safeAlpha(0.92f) else ZeldaColors.TextSecondary.safeAlpha(0.85f),
                maxLines = 1
            )
        }
    }
}

@Composable
private fun LiquidGlassShoulderButton(
    label: String,
    hint: String,
    pressed: Boolean,
    accent: Color,
    glassGlow: Float,
    modifier: Modifier = Modifier,
    onPressChange: (Boolean) -> Unit
) {
    val g = glassGlow.coerceIn(0.20f, 1.40f)
    val shape = RoundedCornerShape(16.dp)
    Box(
        modifier = modifier
            .defaultMinSize(minWidth = 86.dp, minHeight = 48.dp)
            .clip(shape)
            .drawBehind {
                val r = CornerRadius(16.dp.toPx(), 16.dp.toPx())
                drawRoundRect(
                    brush = Brush.verticalGradient(
                        colors = listOf(
                            if (pressed) accent.safeAlpha(0.55f) else Color(0xFF193C2E).safeAlpha(0.64f),
                            Color(0xFF071610).safeAlpha(0.76f)
                        )
                    ),
                    cornerRadius = r
                )
                drawRoundRect(
                    brush = Brush.verticalGradient(
                        colors = listOf(Color.White.safeAlpha((0.30f * g).coerceIn(0f, 0.50f)), Color.Transparent),
                        startY = 0f,
                        endY = this.size.height * 0.48f
                    ),
                    cornerRadius = r
                )
                drawRoundRect(
                    brush = Brush.linearGradient(
                        colors = listOf(
                            Color.White.safeAlpha((0.55f * g).coerceIn(0f, 0.85f)),
                            accent.safeAlpha(if (pressed) 0.95f else (0.62f * g).coerceIn(0f, 0.85f))
                        )
                    ),
                    cornerRadius = r,
                    style = Stroke(width = if (pressed) 2.6f else 1.7f)
                )
            }
            .pointerInput(Unit) {
                awaitEachGesture {
                    while (true) {
                        val ev = awaitPointerEvent()
                        val anyDown = ev.changes.any { it.pressed }
                        ev.changes.forEach { it.consume() }
                        onPressChange(anyDown)
                        if (!anyDown) break
                    }
                }
            }
            .padding(horizontal = 12.dp, vertical = 6.dp),
        contentAlignment = Alignment.Center
    ) {
        Row(
            horizontalArrangement = Arrangement.spacedBy(5.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                text = label,
                style = MaterialTheme.typography.titleMedium,
                color = if (pressed) Color.White else accent
            )
            Text(
                text = hint,
                style = MaterialTheme.typography.labelMedium,
                color = if (pressed) Color.White.safeAlpha(0.92f) else ZeldaColors.TextSecondary
            )
        }
    }
}

@Composable
private fun LiquidGlassPillButton(
    label: String,
    subLabel: String,
    pressed: Boolean,
    glassGlow: Float,
    onPressChange: (Boolean) -> Unit
) {
    val g = glassGlow.coerceIn(0.20f, 1.40f)
    val shape = RoundedCornerShape(50)
    Box(
        modifier = Modifier
            .defaultMinSize(minWidth = 80.dp, minHeight = 48.dp)
            .clip(shape)
            .drawBehind {
                val r = CornerRadius(this.size.height * 0.5f, this.size.height * 0.5f)
                drawRoundRect(
                    brush = Brush.verticalGradient(
                        colors = listOf(
                            if (pressed) ZeldaColors.HyruleEmerald.safeAlpha(0.46f) else Color(0xFF153629).safeAlpha(0.58f),
                            Color(0xFF06130E).safeAlpha(0.74f)
                        )
                    ),
                    cornerRadius = r
                )
                drawRoundRect(
                    brush = Brush.verticalGradient(
                        colors = listOf(Color.White.safeAlpha((0.26f * g).coerceIn(0f, 0.45f)), Color.Transparent),
                        startY = 0f,
                        endY = this.size.height * 0.50f
                    ),
                    cornerRadius = r
                )
                drawRoundRect(
                    brush = Brush.linearGradient(
                        colors = listOf(
                            Color.White.safeAlpha((0.48f * g).coerceIn(0f, 0.78f)),
                            ZeldaColors.PicoriGold.safeAlpha((0.50f * g).coerceIn(0f, 0.78f))
                        )
                    ),
                    cornerRadius = r,
                    style = Stroke(width = if (pressed) 2.2f else 1.4f)
                )
            }
            .pointerInput(Unit) {
                awaitEachGesture {
                    while (true) {
                        val ev = awaitPointerEvent()
                        val anyDown = ev.changes.any { it.pressed }
                        ev.changes.forEach { it.consume() }
                        onPressChange(anyDown)
                        if (!anyDown) break
                    }
                }
            }
            .padding(horizontal = 13.dp, vertical = 7.dp),
        contentAlignment = Alignment.Center
    ) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Text(
                text = label,
                style = MaterialTheme.typography.labelMedium,
                color = if (pressed) Color.White else ZeldaColors.TextPrimary
            )
            Text(
                text = subLabel,
                fontSize = 8.sp,
                lineHeight = 8.5.sp,
                color = ZeldaColors.PicoriGoldBright.safeAlpha(0.85f),
                maxLines = 1
            )
        }
    }
}
