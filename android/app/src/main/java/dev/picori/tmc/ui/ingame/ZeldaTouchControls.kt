package dev.picori.tmc.ui.ingame

import android.view.HapticFeedbackConstants
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.defaultMinSize
import androidx.compose.foundation.layout.displayCutoutPadding
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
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
import androidx.compose.runtime.mutableStateOf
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
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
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

private enum class MinishGlyph {
    SWORD_SLASH,
    ITEM_BOOMERANG,
    ROLL_DASH,
    KINSTONE,
    MENU_PAUSE,
    EZLO_CAP,
    CONFIRM_CHECK,
    BACK_ARROW,
    TAB_PREV,
    TAB_NEXT,
    MENU_CLOSE
}

/**
 * Context-aware, mobile-native Liquid Glass controls custom-designed for
 * The Legend of Zelda: The Minish Cap.
 *
 * - ZERO text labels under buttons: crisp game-styled custom vector icons inside Liquid Glass orbs.
 * - ZERO bulky top L/R shoulder bars: Roll (R) and Kinstone (L) sit ergonomics-first in the thumb arc!
 * - Automatically morphs between **Gameplay** (Sword Slash, Item, Roll Dash, Kinstone) and
 *   **Compact Menu** (Confirm ✓, Back ↩, Tab ‹ / ›, Close Menu ×) based on live engine state `inMenu`.
 */
@Composable
fun ZeldaTouchControls(
    settings: Hd2dSettings,
    inMenu: Boolean,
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
    val dpadSize = ((if (inMenu) 124f else 146f) * scale).dp
    val isXbox = settings.buttonLayout == Hd2dSettings.LAYOUT_XBOX

    Box(
        modifier = modifier
            .fillMaxSize()
            .displayCutoutPadding()
            .padding(horizontal = 16.dp, vertical = 10.dp)
            .alpha(opacity)
    ) {
        // Top-Right Compact Utility Pair: Ezlo (SELECT) + Menu/Close (START)
        // Small unobtrusive mobile buttons that never cover gameplay or menu cards.
        Row(
            modifier = Modifier
                .align(Alignment.TopEnd)
                .padding(top = 6.dp, end = 48.dp),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            LiquidGlassIconOrb(
                glyph = MinishGlyph.EZLO_CAP,
                size = (42f * scale).coerceIn(38f, 52f).dp,
                pressed = btnSelectMask != 0,
                accent = ZeldaColors.HyruleEmerald,
                glassGlow = glassGlow,
                onPressChange = { down ->
                    if (down && btnSelectMask == 0) hapticTap()
                    btnSelectMask = if (down) NativeBridge.GBA_MASK_SELECT else 0
                    publishMask()
                }
            )
            LiquidGlassIconOrb(
                glyph = if (inMenu) MinishGlyph.MENU_CLOSE else MinishGlyph.MENU_PAUSE,
                size = (44f * scale).coerceIn(40f, 54f).dp,
                pressed = btnStartMask != 0,
                accent = if (inMenu) ZeldaColors.PicoriGoldBright else ZeldaColors.TextPrimary,
                glassGlow = glassGlow,
                onPressChange = { down ->
                    if (down && btnStartMask == 0) hapticTap()
                    btnStartMask = if (down) NativeBridge.GBA_MASK_START else 0
                    publishMask()
                }
            )
        }

        // Bottom-Left: Liquid Glass 8-way D-Pad (compact in menus, full ergonomic size in gameplay)
        LiquidGlassDpad(
            size = dpadSize,
            activeMask = dpadMask,
            glassGlow = glassGlow,
            modifier = Modifier
                .align(Alignment.BottomStart)
                .padding(bottom = bottomOffset, start = 4.dp),
            onMaskChange = { nextMask ->
                if (nextMask != dpadMask) {
                    if (nextMask != 0 && dpadMask == 0) hapticTap()
                    dpadMask = nextMask
                    publishMask()
                }
            }
        )

        // Bottom-Right: Context-Aware Action Cluster (smoothly crossfades Gameplay <-> Compact Menu)
        AnimatedContent(
            targetState = inMenu,
            transitionSpec = { fadeIn(tween(180)) togetherWith fadeOut(tween(150)) },
            label = "touchContextMorph",
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(bottom = bottomOffset, end = 6.dp)
        ) { menuMode ->
            if (!menuMode) {
                GameplayActionCluster(
                    scale = scale,
                    glassGlow = glassGlow,
                    isXbox = isXbox,
                    aPressed = btnAMask != 0,
                    bPressed = btnBMask != 0,
                    rPressed = btnRMask != 0,
                    lPressed = btnLMask != 0,
                    onA = { down ->
                        if (down && btnAMask == 0) hapticTap()
                        btnAMask = if (down) NativeBridge.GBA_MASK_A else 0
                        publishMask()
                    },
                    onB = { down ->
                        if (down && btnBMask == 0) hapticTap()
                        btnBMask = if (down) NativeBridge.GBA_MASK_B else 0
                        publishMask()
                    },
                    onR = { down ->
                        if (down && btnRMask == 0) hapticTap()
                        btnRMask = if (down) NativeBridge.GBA_MASK_R else 0
                        publishMask()
                    },
                    onL = { down ->
                        if (down && btnLMask == 0) hapticTap()
                        btnLMask = if (down) NativeBridge.GBA_MASK_L else 0
                        publishMask()
                    }
                )
            } else {
                CompactMenuActionCluster(
                    scale = scale,
                    glassGlow = glassGlow,
                    isXbox = isXbox,
                    aPressed = btnAMask != 0,
                    bPressed = btnBMask != 0,
                    lPressed = btnLMask != 0,
                    rPressed = btnRMask != 0,
                    onA = { down ->
                        if (down && btnAMask == 0) hapticTap()
                        btnAMask = if (down) NativeBridge.GBA_MASK_A else 0
                        publishMask()
                    },
                    onB = { down ->
                        if (down && btnBMask == 0) hapticTap()
                        btnBMask = if (down) NativeBridge.GBA_MASK_B else 0
                        publishMask()
                    },
                    onL = { down ->
                        if (down && btnLMask == 0) hapticTap()
                        btnLMask = if (down) NativeBridge.GBA_MASK_L else 0
                        publishMask()
                    },
                    onR = { down ->
                        if (down && btnRMask == 0) hapticTap()
                        btnRMask = if (down) NativeBridge.GBA_MASK_R else 0
                        publishMask()
                    }
                )
            }
        }
    }
}

/**
 * Mobile Action-RPG thumb arc for Minish Cap gameplay:
 * - Primary big orb: Sword Slash (A)
 * - Secondary orb (lower-left of arc): Equipped Item / Boomerang (B)
 * - Contextual Action orb (upper-left of arc): Roll / Talk / Grab (R)
 * - Compact Kinstone orb (upper-right of arc): Kinstone Fuse (L)
 */
@Composable
private fun GameplayActionCluster(
    scale: Float,
    glassGlow: Float,
    isXbox: Boolean,
    aPressed: Boolean,
    bPressed: Boolean,
    rPressed: Boolean,
    lPressed: Boolean,
    onA: (Boolean) -> Unit,
    onB: (Boolean) -> Unit,
    onR: (Boolean) -> Unit,
    onL: (Boolean) -> Unit
) {
    val primarySize = (70f * scale).dp
    val secondarySize = (56f * scale).dp
    val rollSize = (52f * scale).dp
    val kinstoneSize = (44f * scale).dp

    Box(
        modifier = Modifier.size(width = (176f * scale).dp, height = (154f * scale).dp)
    ) {
        // Upper-right: Compact Kinstone (L)
        LiquidGlassIconOrb(
            glyph = MinishGlyph.KINSTONE,
            size = kinstoneSize,
            pressed = lPressed,
            accent = Color(0xFFF3C969),
            glassGlow = glassGlow,
            modifier = Modifier
                .align(Alignment.TopEnd)
                .offset(x = (-4f * scale).dp, y = (4f * scale).dp),
            onPressChange = onL
        )

        // Upper-left of thumb arc: Roll / Dash / Grab (R)
        LiquidGlassIconOrb(
            glyph = MinishGlyph.ROLL_DASH,
            size = rollSize,
            pressed = rPressed,
            accent = Color(0xFF56E3D0),
            glassGlow = glassGlow,
            modifier = Modifier
                .align(Alignment.TopStart)
                .offset(x = (28f * scale).dp, y = (16f * scale).dp),
            onPressChange = onR
        )

        // Bottom-left & Bottom-right: B (Item) & A (Sword Slash) — respects Nintendo vs Xbox swap
        val leftIsSword = isXbox
        LiquidGlassIconOrb(
            glyph = if (leftIsSword) MinishGlyph.SWORD_SLASH else MinishGlyph.ITEM_BOOMERANG,
            size = if (leftIsSword) primarySize else secondarySize,
            pressed = if (leftIsSword) aPressed else bPressed,
            accent = if (leftIsSword) ZeldaColors.HyruleEmerald else ZeldaColors.PicoriGoldBright,
            glassGlow = glassGlow,
            modifier = Modifier
                .align(Alignment.BottomStart)
                .offset(x = (2f * scale).dp, y = (-6f * scale).dp),
            onPressChange = if (leftIsSword) onA else onB
        )
        LiquidGlassIconOrb(
            glyph = if (leftIsSword) MinishGlyph.ITEM_BOOMERANG else MinishGlyph.SWORD_SLASH,
            size = if (leftIsSword) secondarySize else primarySize,
            pressed = if (leftIsSword) bPressed else aPressed,
            accent = if (leftIsSword) ZeldaColors.PicoriGoldBright else ZeldaColors.HyruleEmerald,
            glassGlow = glassGlow,
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .offset(x = (-2f * scale).dp, y = (-2f * scale).dp),
            onPressChange = if (leftIsSword) onB else onA
        )
    }
}

/**
 * Compact, unobtrusive mobile controls shown automatically inside Title, File Select,
 * and Pause/Inventory/Map menus so menus stay clean and readable.
 */
@Composable
private fun CompactMenuActionCluster(
    scale: Float,
    glassGlow: Float,
    isXbox: Boolean,
    aPressed: Boolean,
    bPressed: Boolean,
    lPressed: Boolean,
    rPressed: Boolean,
    onA: (Boolean) -> Unit,
    onB: (Boolean) -> Unit,
    onL: (Boolean) -> Unit,
    onR: (Boolean) -> Unit
) {
    val confirmSize = (52f * scale).coerceIn(44f, 64f).dp
    val backSize = (46f * scale).coerceIn(40f, 58f).dp
    val tabSize = (38f * scale).coerceIn(34f, 48f).dp

    Box(
        modifier = Modifier.size(width = (138f * scale).dp, height = (112f * scale).dp)
    ) {
        // Compact Menu Page Switchers (‹ L and › R)
        Row(
            modifier = Modifier.align(Alignment.TopEnd),
            horizontalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            LiquidGlassIconOrb(
                glyph = MinishGlyph.TAB_PREV,
                size = tabSize,
                pressed = lPressed,
                accent = ZeldaColors.TextPrimary,
                glassGlow = glassGlow,
                onPressChange = onL
            )
            LiquidGlassIconOrb(
                glyph = MinishGlyph.TAB_NEXT,
                size = tabSize,
                pressed = rPressed,
                accent = ZeldaColors.TextPrimary,
                glassGlow = glassGlow,
                onPressChange = onR
            )
        }

        // Compact Back (↩) & Confirm (✓)
        val leftIsConfirm = isXbox
        Row(
            modifier = Modifier.align(Alignment.BottomEnd),
            horizontalArrangement = Arrangement.spacedBy(12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            LiquidGlassIconOrb(
                glyph = if (leftIsConfirm) MinishGlyph.CONFIRM_CHECK else MinishGlyph.BACK_ARROW,
                size = if (leftIsConfirm) confirmSize else backSize,
                pressed = if (leftIsConfirm) aPressed else bPressed,
                accent = if (leftIsConfirm) ZeldaColors.HyruleEmerald else Color(0xFFF3A76A),
                glassGlow = glassGlow,
                onPressChange = if (leftIsConfirm) onA else onB
            )
            LiquidGlassIconOrb(
                glyph = if (leftIsConfirm) MinishGlyph.BACK_ARROW else MinishGlyph.CONFIRM_CHECK,
                size = if (leftIsConfirm) backSize else confirmSize,
                pressed = if (leftIsConfirm) bPressed else aPressed,
                accent = if (leftIsConfirm) Color(0xFFF3A76A) else ZeldaColors.HyruleEmerald,
                glassGlow = glassGlow,
                onPressChange = if (leftIsConfirm) onB else onA
            )
        }
    }
}

/**
 * Interactive live preview card shown in the Launcher's dedicated Controls tab.
 * Includes a live Gameplay <-> Menu toggle so the user can inspect both adapted mobile layouts!
 */
@Composable
fun LiquidGlassControlsPreview(
    settings: Hd2dSettings,
    modifier: Modifier = Modifier
) {
    var previewInMenu by remember { mutableStateOf(false) }
    var previewDpad by remember { mutableIntStateOf(0) }
    var previewA by remember { mutableStateOf(false) }
    var previewB by remember { mutableStateOf(false) }
    var previewR by remember { mutableStateOf(false) }
    var previewL by remember { mutableStateOf(false) }

    val opacity = settings.touchOpacity.coerceIn(0.25f, 1.0f)
    val glassGlow = settings.touchGlassGlow.coerceIn(0.20f, 1.40f)
    val scale = (settings.touchScale * 0.72f).coerceIn(0.56f, 0.90f)
    val isXbox = settings.buttonLayout == Hd2dSettings.LAYOUT_XBOX

    val shape = RoundedCornerShape(18.dp)
    Surface(
        modifier = modifier
            .fillMaxWidth()
            .height(206.dp),
        shape = shape,
        color = Color(0xFF0B251B),
        border = BorderStroke(1.2.dp, ZeldaColors.PicoriGold.safeAlpha(0.38f))
    ) {
        Box(
            modifier = Modifier
                .fillMaxSize()
                .clip(shape)
                .drawBehind {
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
            // Live Gameplay <-> Menu preview toggle pill
            Row(
                modifier = Modifier
                    .align(Alignment.TopCenter)
                    .clip(RoundedCornerShape(50))
                    .background(ZeldaColors.ForestDeep.safeAlpha(0.76f))
                    .padding(3.dp),
                horizontalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                PreviewModeChip(
                    label = stringResource(R.string.preview_mode_gameplay),
                    selected = !previewInMenu,
                    onClick = { previewInMenu = false }
                )
                PreviewModeChip(
                    label = stringResource(R.string.preview_mode_menu),
                    selected = previewInMenu,
                    onClick = { previewInMenu = true }
                )
            }

            Row(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(top = 34.dp)
                    .alpha(opacity),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically
            ) {
                LiquidGlassDpad(
                    size = ((if (previewInMenu) 104f else 120f) * scale).dp,
                    activeMask = previewDpad,
                    glassGlow = glassGlow,
                    onMaskChange = { previewDpad = it }
                )

                if (!previewInMenu) {
                    GameplayActionCluster(
                        scale = scale,
                        glassGlow = glassGlow,
                        isXbox = isXbox,
                        aPressed = previewA,
                        bPressed = previewB,
                        rPressed = previewR,
                        lPressed = previewL,
                        onA = { previewA = it },
                        onB = { previewB = it },
                        onR = { previewR = it },
                        onL = { previewL = it }
                    )
                } else {
                    CompactMenuActionCluster(
                        scale = scale,
                        glassGlow = glassGlow,
                        isXbox = isXbox,
                        aPressed = previewA,
                        bPressed = previewB,
                        lPressed = previewL,
                        rPressed = previewR,
                        onA = { previewA = it },
                        onB = { previewB = it },
                        onL = { previewL = it },
                        onR = { previewR = it }
                    )
                }
            }
        }
    }
}

@Composable
private fun PreviewModeChip(
    label: String,
    selected: Boolean,
    onClick: () -> Unit
) {
    val pill = RoundedCornerShape(50)
    Box(
        modifier = Modifier
            .defaultMinSize(minHeight = 32.dp)
            .clip(pill)
            .background(if (selected) ZeldaColors.HyruleEmerald.safeAlpha(0.28f) else Color.Transparent)
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 5.dp),
        contentAlignment = Alignment.Center
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.labelMedium,
            color = if (selected) ZeldaColors.HyruleEmerald else ZeldaColors.TextSecondary
        )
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
    if (pressed) {
        drawCircle(
            brush = Brush.radialGradient(
                colors = listOf(accent.safeAlpha(0.58f), accent.safeAlpha(0.18f), Color.Transparent),
                center = center,
                radius = radius * 1.24f
            ),
            radius = radius * 1.24f,
            center = center
        )
    }

    drawCircle(
        brush = Brush.radialGradient(
            colors = listOf(
                if (pressed) accent.safeAlpha(0.48f) else Color(0xFF17382B).safeAlpha(0.60f),
                Color(0xFF071610).safeAlpha(0.74f)
            ),
            center = Offset(center.x - radius * 0.18f, center.y - radius * 0.22f),
            radius = radius * 1.15f
        ),
        radius = radius,
        center = center
    )

    // Upper curved specular dome reflection
    drawOval(
        brush = Brush.verticalGradient(
            colors = listOf(
                Color.White.safeAlpha((0.38f * g).coerceIn(0f, 0.56f)),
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
        color = accent.safeAlpha((0.44f * g).coerceIn(0f, 0.76f)),
        startAngle = 25f,
        sweepAngle = 130f,
        useCenter = false,
        topLeft = Offset(center.x - radius * 0.86f, center.y - radius * 0.86f),
        size = Size(radius * 1.72f, radius * 1.72f),
        style = Stroke(width = 2.4f)
    )

    // Iridescent Liquid Glass rim
    drawCircle(
        brush = Brush.linearGradient(
            colors = listOf(
                Color.White.safeAlpha((0.64f * g).coerceIn(0f, 0.90f)),
                accent.safeAlpha(if (pressed) 0.96f else (0.70f * g).coerceIn(0f, 0.92f)),
                ZeldaColors.PicoriGoldBright.safeAlpha((0.36f * g).coerceIn(0f, 0.65f))
            ),
            start = Offset(center.x - radius, center.y - radius),
            end = Offset(center.x + radius, center.y + radius)
        ),
        radius = radius - 1.5f,
        center = center,
        style = Stroke(width = if (pressed) 3.2f else 2.1f)
    )
}

/**
 * Custom Minish Cap-inspired vector glyphs drawn crisply at any DPI directly inside the Liquid Glass orbs.
 */
private fun DrawScope.drawMinishGlyph(
    glyph: MinishGlyph,
    center: Offset,
    r: Float,
    accent: Color,
    pressed: Boolean
) {
    val fg = if (pressed) Color.White else accent
    val strokeW = (r * 0.17f).coerceAtLeast(2.2f)
    val cx = center.x
    val cy = center.y

    when (glyph) {
        MinishGlyph.SWORD_SLASH -> {
            // Dynamic glowing sword slash arc behind the blade
            drawArc(
                color = (if (pressed) Color.White else ZeldaColors.PicoriGoldBright).safeAlpha(0.88f),
                startAngle = -148f,
                sweepAngle = 112f,
                useCenter = false,
                topLeft = Offset(cx - r * 0.86f, cy - r * 0.86f),
                size = Size(r * 1.72f, r * 1.72f),
                style = Stroke(width = strokeW * 1.05f, cap = StrokeCap.Round)
            )
            // Crisp diagonal Four Sword blade (bottom-left hilt -> top-right tip)
            val blade = Path().apply {
                moveTo(cx + r * 0.68f, cy - r * 0.68f) // Tip
                lineTo(cx + r * 0.14f, cy - r * 0.34f)
                lineTo(cx - r * 0.24f, cy + r * 0.08f)
                lineTo(cx - r * 0.08f, cy + r * 0.24f)
                lineTo(cx + r * 0.34f, cy - r * 0.14f)
                close()
            }
            drawPath(blade, color = Color.White.safeAlpha(0.95f))
            drawPath(blade, color = fg.safeAlpha(0.55f), style = Stroke(width = 1.4f))
            // Golden Picori winged crossguard
            drawLine(
                color = ZeldaColors.PicoriGoldBright,
                start = Offset(cx - r * 0.44f, cy - r * 0.08f),
                end = Offset(cx + r * 0.08f, cy + r * 0.44f),
                strokeWidth = strokeW * 1.15f,
                cap = StrokeCap.Round
            )
            // Hilt + Emerald pommel
            drawLine(
                color = ZeldaColors.PicoriGold,
                start = Offset(cx - r * 0.18f, cy + r * 0.18f),
                end = Offset(cx - r * 0.50f, cy + r * 0.50f),
                strokeWidth = strokeW * 1.0f,
                cap = StrokeCap.Round
            )
            drawCircle(
                color = ZeldaColors.HyruleEmerald,
                radius = r * 0.14f,
                center = Offset(cx - r * 0.54f, cy + r * 0.54f)
            )
        }

        MinishGlyph.ITEM_BOOMERANG -> {
            // Iconic Minish Cap golden curved Boomerang / Item crest with sparkle
            val boom = Path().apply {
                moveTo(cx - r * 0.58f, cy - r * 0.36f)
                quadraticTo(cx + r * 0.18f, cy - r * 0.62f, cx + r * 0.56f, cy + r * 0.48f)
                lineTo(cx + r * 0.28f, cy + r * 0.56f)
                quadraticTo(cx + r * 0.02f, cy - r * 0.24f, cx - r * 0.54f, cy - r * 0.06f)
                close()
            }
            drawPath(boom, color = fg.safeAlpha(0.94f))
            drawPath(boom, color = Color.White.safeAlpha(0.75f), style = Stroke(width = 1.5f, join = StrokeJoin.Round))
            // Emerald gem inset at bend
            drawCircle(
                color = ZeldaColors.HyruleEmerald,
                radius = r * 0.14f,
                center = Offset(cx + r * 0.12f, cy - r * 0.16f)
            )
        }

        MinishGlyph.ROLL_DASH -> {
            // Dynamic forward roll arc + motion trails
            drawArc(
                color = fg,
                startAngle = -140f,
                sweepAngle = 245f,
                useCenter = false,
                topLeft = Offset(cx - r * 0.56f, cy - r * 0.56f),
                size = Size(r * 1.12f, r * 1.12f),
                style = Stroke(width = strokeW * 1.1f, cap = StrokeCap.Round)
            )
            // Arrowhead at end of roll arc
            val head = Path().apply {
                moveTo(cx + r * 0.34f, cy + r * 0.52f)
                lineTo(cx - r * 0.02f, cy + r * 0.54f)
                lineTo(cx + r * 0.20f, cy + r * 0.22f)
                close()
            }
            drawPath(head, color = fg)
            // Speed streak lines
            drawLine(
                color = Color.White.safeAlpha(0.85f),
                start = Offset(cx - r * 0.72f, cy - r * 0.14f),
                end = Offset(cx - r * 0.24f, cy - r * 0.14f),
                strokeWidth = strokeW * 0.8f,
                cap = StrokeCap.Round
            )
            drawLine(
                color = Color.White.safeAlpha(0.65f),
                start = Offset(cx - r * 0.62f, cy + r * 0.14f),
                end = Offset(cx - r * 0.28f, cy + r * 0.14f),
                strokeWidth = strokeW * 0.75f,
                cap = StrokeCap.Round
            )
        }

        MinishGlyph.KINSTONE -> {
            // Iconic notched Minish Cap Kinstone half-medallion
            val stone = Path().apply {
                moveTo(cx - r * 0.08f, cy - r * 0.64f)
                lineTo(cx + r * 0.22f, cy - r * 0.24f)
                lineTo(cx - r * 0.10f, cy)
                lineTo(cx + r * 0.22f, cy + r * 0.24f)
                lineTo(cx - r * 0.08f, cy + r * 0.64f)
                cubicTo(cx - r * 0.78f, cy + r * 0.56f, cx - r * 0.78f, cy - r * 0.56f, cx - r * 0.08f, cy - r * 0.64f)
                close()
            }
            drawPath(stone, color = fg.safeAlpha(0.95f))
            drawPath(stone, color = Color.White.safeAlpha(0.75f), style = Stroke(width = 1.5f, join = StrokeJoin.Round))
            // Tiny glint on opposite half
            drawCircle(color = ZeldaColors.HyruleEmerald, radius = r * 0.12f, center = Offset(cx + r * 0.42f, cy))
        }

        MinishGlyph.MENU_PAUSE -> {
            // Sleek 3-bar inventory menu icon
            val hw = r * 0.52f
            val dy = r * 0.36f
            for (y in listOf(cy - dy, cy, cy + dy)) {
                drawLine(
                    color = fg,
                    start = Offset(cx - hw, y),
                    end = Offset(cx + hw, y),
                    strokeWidth = strokeW * 1.05f,
                    cap = StrokeCap.Round
                )
            }
        }

        MinishGlyph.MENU_CLOSE -> {
            // Crisp X to exit Pause Menu back to Gameplay
            val d = r * 0.46f
            drawLine(fg, Offset(cx - d, cy - d), Offset(cx + d, cy + d), strokeWidth = strokeW * 1.15f, cap = StrokeCap.Round)
            drawLine(fg, Offset(cx + d, cy - d), Offset(cx - d, cy + d), strokeWidth = strokeW * 1.15f, cap = StrokeCap.Round)
        }

        MinishGlyph.EZLO_CAP -> {
            // Stylized Ezlo Minish Cap silhouette with golden eye & beak
            val cap = Path().apply {
                moveTo(cx - r * 0.54f, cy + r * 0.34f)
                cubicTo(cx - r * 0.46f, cy - r * 0.48f, cx + r * 0.18f, cy - r * 0.62f, cx + r * 0.62f, cy - r * 0.30f)
                quadraticTo(cx + r * 0.24f, cy - r * 0.02f, cx + r * 0.42f, cy + r * 0.34f)
                close()
            }
            drawPath(cap, color = fg.safeAlpha(0.92f))
            drawCircle(color = ZeldaColors.PicoriGoldBright, radius = r * 0.13f, center = Offset(cx + r * 0.18f, cy - r * 0.16f))
        }

        MinishGlyph.CONFIRM_CHECK -> {
            // Crisp mobile Confirm checkmark
            val check = Path().apply {
                moveTo(cx - r * 0.48f, cy + r * 0.02f)
                lineTo(cx - r * 0.12f, cy + r * 0.40f)
                lineTo(cx + r * 0.52f, cy - r * 0.38f)
            }
            drawPath(
                check,
                color = fg,
                style = Stroke(width = strokeW * 1.25f, cap = StrokeCap.Round, join = StrokeJoin.Round)
            )
        }

        MinishGlyph.BACK_ARROW -> {
            // Crisp mobile Back / Cancel U-turn arrow
            val arrow = Path().apply {
                moveTo(cx - r * 0.44f, cy - r * 0.14f)
                lineTo(cx + r * 0.16f, cy - r * 0.14f)
                cubicTo(cx + r * 0.54f, cy - r * 0.14f, cx + r * 0.54f, cy + r * 0.42f, cx + r * 0.16f, cy + r * 0.42f)
                lineTo(cx - r * 0.24f, cy + r * 0.42f)
            }
            drawPath(arrow, color = fg, style = Stroke(width = strokeW * 1.1f, cap = StrokeCap.Round))
            // Left arrowhead
            val tip = Path().apply {
                moveTo(cx - r * 0.20f, cy - r * 0.40f)
                lineTo(cx - r * 0.50f, cy - r * 0.14f)
                lineTo(cx - r * 0.20f, cy + r * 0.12f)
            }
            drawPath(tip, color = fg, style = Stroke(width = strokeW * 1.1f, cap = StrokeCap.Round, join = StrokeJoin.Round))
        }

        MinishGlyph.TAB_PREV -> {
            val chev = Path().apply {
                moveTo(cx + r * 0.22f, cy - r * 0.42f)
                lineTo(cx - r * 0.24f, cy)
                lineTo(cx + r * 0.22f, cy + r * 0.42f)
            }
            drawPath(chev, color = fg, style = Stroke(width = strokeW * 1.2f, cap = StrokeCap.Round, join = StrokeJoin.Round))
        }

        MinishGlyph.TAB_NEXT -> {
            val chev = Path().apply {
                moveTo(cx - r * 0.22f, cy - r * 0.42f)
                lineTo(cx + r * 0.24f, cy)
                lineTo(cx - r * 0.22f, cy + r * 0.42f)
            }
            drawPath(chev, color = fg, style = Stroke(width = strokeW * 1.2f, cap = StrokeCap.Round, join = StrokeJoin.Round))
        }
    }
}

@Composable
private fun LiquidGlassIconOrb(
    glyph: MinishGlyph,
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
                val c = Offset(this.size.width * 0.5f, this.size.height * 0.5f)
                val r = minOf(this.size.width, this.size.height) * 0.47f
                drawLiquidGlassOrb(c, r, accent, pressed, glassGlow)
                drawMinishGlyph(glyph, c, r * 0.62f, accent, pressed)
            }
            .pointerInput(glyph) {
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
