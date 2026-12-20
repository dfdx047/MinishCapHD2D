package dev.picori.tmc.ui.ingame

import android.view.HapticFeedbackConstants
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.displayCutoutPadding
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import dev.picori.tmc.NativeBridge
import dev.picori.tmc.R
import dev.picori.tmc.data.Hd2dSettings
import dev.picori.tmc.ui.theme.ZeldaColors
import dev.picori.tmc.ui.theme.safeAlpha
import kotlin.math.atan2
import kotlin.math.hypot

/**
 * Custom Hyrule-styled multi-touch GBA controls (8-way D-Pad with smooth diagonals,
 * A/B, L/R, Start/Select). Automatically hides when a physical gamepad is active
 * in `TOUCH_AUTO` mode, or while the live Side Overlay is open.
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

    // Always clear stuck touch buttons if the overlay hides or unmounts.
    DisposableEffect(Unit) {
        onDispose { onMaskChanged(0) }
    }

    val scale = settings.touchScale.coerceIn(0.75f, 1.35f)
    val opacity = settings.touchOpacity.coerceIn(0.25f, 1.0f)
    val dpadSize = (144f * scale).dp
    val faceBtnSize = (64f * scale).dp

    Box(
        modifier = modifier
            .fillMaxSize()
            .displayCutoutPadding()
            .padding(horizontal = 16.dp, vertical = 14.dp)
            .alpha(opacity)
    ) {
        // Top-Left: L shoulder trigger
        ZeldaShoulderButton(
            label = stringResource(R.string.btn_l),
            pressed = btnLMask != 0,
            modifier = Modifier.align(Alignment.TopStart).padding(top = 34.dp),
            onPressChange = { down ->
                if (down && btnLMask == 0) hapticTap()
                btnLMask = if (down) NativeBridge.GBA_MASK_L else 0
                publishMask()
            }
        )

        // Top-Right: R shoulder trigger
        ZeldaShoulderButton(
            label = stringResource(R.string.btn_r),
            pressed = btnRMask != 0,
            modifier = Modifier.align(Alignment.TopEnd).padding(top = 34.dp, end = 44.dp),
            onPressChange = { down ->
                if (down && btnRMask == 0) hapticTap()
                btnRMask = if (down) NativeBridge.GBA_MASK_R else 0
                publishMask()
            }
        )

        // Bottom-Left: 8-way D-Pad with smooth diagonal detection
        ZeldaDpad(
            size = dpadSize,
            activeMask = dpadMask,
            modifier = Modifier.align(Alignment.BottomStart).padding(bottom = 12.dp, start = 6.dp),
            onMaskChange = { nextMask ->
                if (nextMask != dpadMask) {
                    if (nextMask != 0 && dpadMask == 0) hapticTap()
                    dpadMask = nextMask
                    publishMask()
                }
            }
        )

        // Bottom-Center: SELECT & START pills
        Row(
            modifier = Modifier.align(Alignment.BottomCenter).padding(bottom = 6.dp),
            horizontalArrangement = Arrangement.spacedBy(18.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            ZeldaPillButton(
                label = stringResource(R.string.btn_select),
                pressed = btnSelectMask != 0,
                onPressChange = { down ->
                    if (down && btnSelectMask == 0) hapticTap()
                    btnSelectMask = if (down) NativeBridge.GBA_MASK_SELECT else 0
                    publishMask()
                }
            )
            ZeldaPillButton(
                label = stringResource(R.string.btn_start),
                pressed = btnStartMask != 0,
                onPressChange = { down ->
                    if (down && btnStartMask == 0) hapticTap()
                    btnStartMask = if (down) NativeBridge.GBA_MASK_START else 0
                    publishMask()
                }
            )
        }

        // Bottom-Right: B & A circular face buttons (Nintendo or Xbox layout)
        val isXbox = settings.buttonLayout == Hd2dSettings.LAYOUT_XBOX
        Box(
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(bottom = 14.dp, end = 10.dp)
                .size(width = faceBtnSize * 2.25f, height = faceBtnSize * 1.65f)
        ) {
            val leftIsA = isXbox
            ZeldaFaceButton(
                label = stringResource(if (leftIsA) R.string.btn_a else R.string.btn_b),
                size = faceBtnSize,
                pressed = if (leftIsA) btnAMask != 0 else btnBMask != 0,
                accentGold = !leftIsA,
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
            ZeldaFaceButton(
                label = stringResource(if (leftIsA) R.string.btn_b else R.string.btn_a),
                size = faceBtnSize,
                pressed = if (leftIsA) btnBMask != 0 else btnAMask != 0,
                accentGold = leftIsA,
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

@Composable
private fun ZeldaDpad(
    size: Dp,
    activeMask: Int,
    modifier: Modifier = Modifier,
    onMaskChange: (Int) -> Unit
) {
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
                            // 8-way sector mapping (22.5° boundaries)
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
            val armW = w * 0.32f
            val centerOff = (w - armW) * 0.5f
            val radius = CornerRadius(w * 0.08f, w * 0.08f)

            // Subtle base disc
            drawCircle(
                color = ZeldaColors.ForestDeep.safeAlpha(0.42f),
                radius = w * 0.49f
            )
            // Cross bars
            drawRoundRect(
                color = ZeldaColors.SurfaceElevated.safeAlpha(0.84f),
                topLeft = Offset(centerOff, h * 0.08f),
                size = Size(armW, h * 0.84f),
                cornerRadius = radius
            )
            drawRoundRect(
                color = ZeldaColors.SurfaceElevated.safeAlpha(0.84f),
                topLeft = Offset(w * 0.08f, centerOff),
                size = Size(w * 0.84f, armW),
                cornerRadius = radius
            )

            // Active directional highlights
            val hi = ZeldaColors.HyruleEmerald.safeAlpha(0.75f)
            if ((activeMask and NativeBridge.GBA_MASK_UP) != 0) {
                drawRoundRect(hi, Offset(centerOff + 3f, h * 0.09f), Size(armW - 6f, h * 0.30f), radius)
            }
            if ((activeMask and NativeBridge.GBA_MASK_DOWN) != 0) {
                drawRoundRect(hi, Offset(centerOff + 3f, h * 0.61f), Size(armW - 6f, h * 0.30f), radius)
            }
            if ((activeMask and NativeBridge.GBA_MASK_LEFT) != 0) {
                drawRoundRect(hi, Offset(w * 0.09f, centerOff + 3f), Size(w * 0.30f, armW - 6f), radius)
            }
            if ((activeMask and NativeBridge.GBA_MASK_RIGHT) != 0) {
                drawRoundRect(hi, Offset(w * 0.61f, centerOff + 3f), Size(w * 0.30f, armW - 6f), radius)
            }

            // Center pivot medallion
            drawCircle(
                color = ZeldaColors.PicoriGold.safeAlpha(0.55f),
                radius = armW * 0.24f,
                center = Offset(w * 0.5f, h * 0.5f)
            )
        }
    }
}

@Composable
private fun ZeldaFaceButton(
    label: String,
    size: Dp,
    pressed: Boolean,
    accentGold: Boolean,
    modifier: Modifier = Modifier,
    onPressChange: (Boolean) -> Unit
) {
    val accent = if (accentGold) ZeldaColors.PicoriGoldBright else ZeldaColors.HyruleEmerald
    Box(
        modifier = modifier
            .size(size)
            .clip(CircleShape)
            .background(
                if (pressed) accent.safeAlpha(0.52f)
                else ZeldaColors.SurfaceElevated.safeAlpha(0.80f)
            )
            .border(
                BorderStroke(1.8.dp, accent.safeAlpha(if (pressed) 0.95f else 0.72f)),
                CircleShape
            )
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
        Text(
            text = label,
            style = MaterialTheme.typography.titleLarge,
            color = if (pressed) ZeldaColors.ForestDeep else accent
        )
    }
}

@Composable
private fun ZeldaShoulderButton(
    label: String,
    pressed: Boolean,
    modifier: Modifier = Modifier,
    onPressChange: (Boolean) -> Unit
) {
    val shape = RoundedCornerShape(14.dp)
    Box(
        modifier = modifier
            .defaultMinSize(minWidth = 74.dp, minHeight = 48.dp)
            .clip(shape)
            .background(
                if (pressed) ZeldaColors.PicoriGold.safeAlpha(0.50f)
                else ZeldaColors.SurfaceCard.safeAlpha(0.76f)
            )
            .border(BorderStroke(1.2.dp, ZeldaColors.PicoriGold.safeAlpha(0.65f)), shape)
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
        Text(
            text = label,
            style = MaterialTheme.typography.titleMedium,
            color = if (pressed) ZeldaColors.ForestDeep else ZeldaColors.PicoriGoldBright
        )
    }
}

@Composable
private fun ZeldaPillButton(
    label: String,
    pressed: Boolean,
    onPressChange: (Boolean) -> Unit
) {
    val shape = RoundedCornerShape(50)
    Box(
        modifier = Modifier
            .defaultMinSize(minWidth = 78.dp, minHeight = 48.dp)
            .clip(shape)
            .background(
                if (pressed) ZeldaColors.HyruleEmerald.safeAlpha(0.45f)
                else ZeldaColors.SurfaceCard.safeAlpha(0.72f)
            )
            .border(BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.48f)), shape)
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
            .padding(horizontal = 14.dp, vertical = 10.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelMedium,
            color = ZeldaColors.TextPrimary
        )
    }
}
