package dev.picori.tmc.ui.ingame

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.systemGestureExclusion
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
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ExitToApp
import androidx.compose.material.icons.rounded.Close
import androidx.compose.material.icons.rounded.FastForward
import androidx.compose.material.icons.rounded.Gamepad
import androidx.compose.material.icons.rounded.OpenWith
import androidx.compose.material.icons.rounded.Pause
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.State
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import kotlinx.coroutines.delay
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import dev.picori.tmc.R
import dev.picori.tmc.TelemetrySnapshot
import dev.picori.tmc.data.Hd2dSettings
import dev.picori.tmc.ui.components.Hd2dAllControlsList
import dev.picori.tmc.ui.components.ZeldaSectionCard
import dev.picori.tmc.ui.theme.ZeldaColors
import dev.picori.tmc.ui.theme.safeAlpha
import java.util.Locale

/**
 * Full In-Game HUD + Translucent Live Side Overlay.
 *
 * CRITICAL DESIGN PRINCIPLE:
 * - NO dark full-screen scrim when the Side Overlay opens! The game continues rendering
 *   unobstructed on the left ~60% of the screen so the player sees every shader/slider
 *   adjustment in real time.
 */
@Composable
fun InGameHudAndSideOverlay(
    settings: Hd2dSettings,
    telemetryState: State<TelemetrySnapshot>,
    inMenu: Boolean,
    gamepadActive: Boolean,
    ffSpeed: Int,
    overlayOpen: Boolean,
    editLayoutMode: Boolean,
    isPaused: Boolean,
    toastMessage: String?,
    onToggleOverlay: () -> Unit,
    onTogglePause: () -> Unit,
    onEnterEditLayout: () -> Unit,
    onFinishEditLayout: () -> Unit,
    onSetFastForward: (Int) -> Unit,
    onUpdateSettings: (Hd2dSettings) -> Unit,
    onResetVisualDefaults: () -> Unit,
    onSaveState: (Int) -> Unit,
    onLoadState: (Int) -> Unit,
    onExitToLauncher: () -> Unit,
    onTouchMaskChanged: (Int) -> Unit
) {
    val showTouch = editLayoutMode || (!overlayOpen && when (settings.touchMode) {
        Hd2dSettings.TOUCH_ALWAYS -> true
        Hd2dSettings.TOUCH_HIDDEN -> false
        else -> !gamepadActive
    })

    Box(modifier = Modifier.fillMaxSize()) {
        // 1. Touch controls layer (isolated from telemetryState so FPS ticks NEVER trigger
        //    recomposition of the touch controls during gameplay!)
        if (showTouch) {
            ZeldaTouchControls(
                settings = settings,
                inMenu = inMenu,
                ffActiveSpeed = ffSpeed,
                editLayoutMode = editLayoutMode,
                onMaskChanged = onTouchMaskChanged,
                onSetFastForward = onSetFastForward,
                onQuickSave = { onSaveState(settings.quickStateSlot.coerceIn(1, 3)) },
                onQuickLoad = { onLoadState(settings.quickStateSlot.coerceIn(1, 3)) },
                onUpdateLayout = onUpdateSettings,
                onFinishEditLayout = onFinishEditLayout
            )
        }

        // 2. Discreet Top-Center FPS, Frametime & Active Fast-Forward badge (isolated recomposition scope)
        if ((settings.showFpsPill || ffSpeed > 1) && !editLayoutMode) {
            FpsTelemetryPill(
                telemetryState = telemetryState,
                showFpsPill = settings.showFpsPill,
                ffSpeed = ffSpeed,
                gamepadActive = gamepadActive,
                modifier = Modifier
                    .align(Alignment.TopCenter)
                    .padding(top = 6.dp)
            )
        }

        // 3. Subtle right-edge pull handle when overlay is closed (>= 48dp touch target)
        if (!overlayOpen && !editLayoutMode) {
            val handleShape = RoundedCornerShape(topStart = 14.dp, bottomStart = 14.dp)
            Box(
                modifier = Modifier
                    .align(Alignment.CenterEnd)
                    .displayCutoutPadding()
                    .systemGestureExclusion()
                    .defaultMinSize(minWidth = 48.dp, minHeight = 56.dp)
                    .clip(handleShape)
                    .background(ZeldaColors.SurfaceCard.safeAlpha(0.72f))
                    .clickable(onClick = onToggleOverlay)
                    .padding(horizontal = 10.dp, vertical = 14.dp),
                contentAlignment = Alignment.Center
            ) {
                Icon(
                    imageVector = Icons.Rounded.Tune,
                    contentDescription = stringResource(R.string.overlay_handle_cd),
                    tint = ZeldaColors.PicoriGoldBright
                )
            }
        }

        // 4. Transient status toast at top-center
        AnimatedVisibility(
            visible = toastMessage != null,
            enter = fadeIn(),
            exit = fadeOut(),
            modifier = Modifier
                .align(Alignment.TopCenter)
                .displayCutoutPadding()
                .padding(top = 12.dp)
        ) {
            if (toastMessage != null) {
                Surface(
                    shape = RoundedCornerShape(50),
                    color = ZeldaColors.SurfaceElevated.safeAlpha(0.92f),
                    border = BorderStroke(1.dp, ZeldaColors.PicoriGold)
                ) {
                    Text(
                        text = toastMessage,
                        style = MaterialTheme.typography.labelLarge,
                        color = ZeldaColors.PicoriGoldBright,
                        modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp)
                    )
                }
            }
        }

        // 5. Live Translucent Right Side Overlay (~38% width, NO full-screen dark scrim!)
        AnimatedVisibility(
            visible = overlayOpen && !editLayoutMode,
            enter = slideInHorizontally(initialOffsetX = { it }) + fadeIn(),
            exit = slideOutHorizontally(targetOffsetX = { it }) + fadeOut(),
            modifier = Modifier.align(Alignment.CenterEnd)
        ) {
            val closeBtnFocus = remember { FocusRequester() }
            LaunchedEffect(overlayOpen) {
                if (overlayOpen) {
                    delay(80L)
                    runCatching { closeBtnFocus.requestFocus() }
                }
            }
            Surface(
                modifier = Modifier
                    .fillMaxHeight()
                    .fillMaxWidth(0.40f)
                    .widthIn(min = 296.dp, max = 420.dp)
                    .displayCutoutPadding(),
                shape = RoundedCornerShape(topStart = 20.dp, bottomStart = 20.dp),
                color = ZeldaColors.SurfaceGlass.safeAlpha(0.80f),
                border = BorderStroke(1.2.dp, ZeldaColors.PicoriGold.safeAlpha(0.55f))
            ) {
                Column(modifier = Modifier.fillMaxSize()) {
                    // Overlay header
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(start = 14.dp, end = 6.dp, top = 10.dp, bottom = 6.dp),
                        horizontalArrangement = Arrangement.SpaceBetween,
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Column(modifier = Modifier.weight(1f)) {
                            Text(
                                text = stringResource(R.string.overlay_title),
                                style = MaterialTheme.typography.titleMedium,
                                color = ZeldaColors.PicoriGoldBright
                            )
                            OverlayHeaderTelemetryLine(telemetryState = telemetryState)
                        }
                        var closeFocused by remember { mutableStateOf(false) }
                        IconButton(
                            onClick = onToggleOverlay,
                            modifier = Modifier
                                .defaultMinSize(minWidth = 48.dp, minHeight = 48.dp)
                                .focusRequester(closeBtnFocus)
                                .onFocusChanged { closeFocused = it.isFocused }
                                .clip(RoundedCornerShape(12.dp))
                                .border(
                                    width = if (closeFocused) 2.dp else 0.dp,
                                    color = if (closeFocused) ZeldaColors.PicoriGoldBright else Color.Transparent,
                                    shape = RoundedCornerShape(12.dp)
                                )
                        ) {
                            Icon(
                                imageVector = Icons.Rounded.Close,
                                contentDescription = stringResource(R.string.action_close_overlay),
                                tint = if (closeFocused) ZeldaColors.PicoriGoldBright else ZeldaColors.TextPrimary
                            )
                        }
                    }

                    // Quick Session Actions: Pause/Resume & Exit to Launcher
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(horizontal = 12.dp, vertical = 4.dp),
                        horizontalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        var pauseFocused by remember { mutableStateOf(false) }
                        OutlinedButton(
                            onClick = onTogglePause,
                            modifier = Modifier
                                .weight(1f)
                                .defaultMinSize(minHeight = 48.dp)
                                .onFocusChanged { pauseFocused = it.isFocused },
                            shape = RoundedCornerShape(10.dp),
                            border = BorderStroke(
                                width = if (pauseFocused) 2.2.dp else 1.dp,
                                color = if (pauseFocused) ZeldaColors.PicoriGoldBright else ZeldaColors.HyruleEmerald.safeAlpha(0.6f)
                            ),
                            colors = ButtonDefaults.outlinedButtonColors(
                                containerColor = if (pauseFocused) ZeldaColors.PicoriGold.safeAlpha(0.18f) else Color.Transparent,
                                contentColor = if (pauseFocused) ZeldaColors.PicoriGoldBright else ZeldaColors.HyruleEmerald
                            )
                        ) {
                            Icon(
                                imageVector = if (isPaused) Icons.Rounded.PlayArrow else Icons.Rounded.Pause,
                                contentDescription = null
                            )
                            Spacer(modifier = Modifier.width(4.dp))
                            Text(
                                text = stringResource(if (isPaused) R.string.action_resume else R.string.action_pause),
                                maxLines = 1
                            )
                        }
                        var exitFocused by remember { mutableStateOf(false) }
                        OutlinedButton(
                            onClick = onExitToLauncher,
                            modifier = Modifier
                                .weight(1f)
                                .defaultMinSize(minHeight = 48.dp)
                                .onFocusChanged { exitFocused = it.isFocused },
                            shape = RoundedCornerShape(10.dp),
                            border = BorderStroke(
                                width = if (exitFocused) 2.2.dp else 1.dp,
                                color = if (exitFocused) ZeldaColors.PicoriGoldBright else ZeldaColors.DangerRed.safeAlpha(0.55f)
                            ),
                            colors = ButtonDefaults.outlinedButtonColors(
                                containerColor = if (exitFocused) ZeldaColors.DangerRed.safeAlpha(0.20f) else Color.Transparent,
                                contentColor = ZeldaColors.DangerRed
                            )
                        ) {
                            Icon(imageVector = Icons.AutoMirrored.Rounded.ExitToApp, contentDescription = null)
                            Spacer(modifier = Modifier.width(4.dp))
                            Text(
                                text = stringResource(R.string.action_exit_launcher),
                                maxLines = 1,
                                softWrap = false,
                                overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis
                            )
                        }
                    }

                    // Quick Action: Live On-Screen Touch Position Editor
                    var editFocused by remember { mutableStateOf(false) }
                    OutlinedButton(
                        onClick = onEnterEditLayout,
                        modifier = Modifier
                            .fillMaxWidth()
                            .padding(horizontal = 12.dp, vertical = 2.dp)
                            .defaultMinSize(minHeight = 44.dp)
                            .onFocusChanged { editFocused = it.isFocused },
                        shape = RoundedCornerShape(10.dp),
                        border = BorderStroke(
                            width = if (editFocused) 2.2.dp else 1.dp,
                            color = if (editFocused) ZeldaColors.PicoriGoldBright else ZeldaColors.PicoriGold.safeAlpha(0.65f)
                        ),
                        colors = ButtonDefaults.outlinedButtonColors(
                            containerColor = if (editFocused) ZeldaColors.PicoriGold.safeAlpha(0.18f) else Color.Transparent,
                            contentColor = ZeldaColors.PicoriGoldBright
                        )
                    ) {
                        Icon(imageVector = Icons.Rounded.OpenWith, contentDescription = null)
                        Spacer(modifier = Modifier.width(6.dp))
                        Text(
                            text = stringResource(R.string.action_edit_layout),
                            maxLines = 1
                        )
                    }

                    // Scrollable live sliders & save states
                    val scroll = rememberScrollState()
                    Column(
                        modifier = Modifier
                            .weight(1f)
                            .verticalScroll(scroll)
                            .padding(horizontal = 12.dp, vertical = 8.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        // Save States (Slots 1..3)
                        ZeldaSectionCard(
                            title = stringResource(R.string.sec_states),
                            initiallyExpanded = false,
                            compact = true
                        ) {
                            for (slot in 1..3) {
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    Text(
                                        text = stringResource(R.string.slot_label, slot),
                                        style = MaterialTheme.typography.labelLarge,
                                        color = ZeldaColors.PicoriGoldBright,
                                        modifier = Modifier.width(64.dp)
                                    )
                                    OutlinedButton(
                                        onClick = { onSaveState(slot) },
                                        modifier = Modifier.weight(1f).defaultMinSize(minHeight = 48.dp),
                                        shape = RoundedCornerShape(10.dp),
                                        border = BorderStroke(1.dp, ZeldaColors.HyruleEmerald.safeAlpha(0.55f)),
                                        colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.HyruleEmerald)
                                    ) {
                                        Text(stringResource(R.string.slot_save))
                                    }
                                    OutlinedButton(
                                        onClick = { onLoadState(slot) },
                                        modifier = Modifier.weight(1f).defaultMinSize(minHeight = 48.dp),
                                        shape = RoundedCornerShape(10.dp),
                                        border = BorderStroke(1.dp, ZeldaColors.PicoriGold.safeAlpha(0.55f)),
                                        colors = ButtonDefaults.outlinedButtonColors(contentColor = ZeldaColors.PicoriGoldBright)
                                    ) {
                                        Text(stringResource(R.string.slot_load))
                                    }
                                }
                            }
                        }

                        // Full live HD-2D & Diorama Mirage sliders
                        Hd2dAllControlsList(
                            settings = settings,
                            compact = true,
                            onEnterLayoutEditor = onEnterEditLayout,
                            onUpdate = onUpdateSettings,
                            onResetVisualDefaults = onResetVisualDefaults
                        )
                        Spacer(modifier = Modifier.height(14.dp))
                    }
                }
            }
        }
    }
}

@Composable
private fun FpsTelemetryPill(
    telemetryState: State<TelemetrySnapshot>,
    showFpsPill: Boolean,
    ffSpeed: Int,
    gamepadActive: Boolean,
    modifier: Modifier = Modifier
) {
    val telemetry = telemetryState.value
    Surface(
        modifier = modifier,
        shape = RoundedCornerShape(50),
        color = ZeldaColors.ForestDeep.safeAlpha(0.68f),
        border = BorderStroke(
            1.dp,
            if (ffSpeed > 1) ZeldaColors.PicoriGoldBright.safeAlpha(0.85f)
            else ZeldaColors.PicoriGold.safeAlpha(0.38f)
        )
    ) {
        Row(
            modifier = Modifier.padding(horizontal = 10.dp, vertical = 4.dp),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            if (showFpsPill) {
                Text(
                    text = String.format(
                        Locale.US,
                        "%.0f FPS • %.1f ms • %s",
                        telemetry.fps,
                        telemetry.frametimeMs,
                        telemetry.hdr
                    ),
                    style = MaterialTheme.typography.labelMedium,
                    color = ZeldaColors.HyruleEmerald
                )
            }
            if (ffSpeed > 1) {
                Row(
                    horizontalArrangement = Arrangement.spacedBy(2.dp),
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Icon(
                        imageVector = Icons.Rounded.FastForward,
                        contentDescription = null,
                        tint = ZeldaColors.PicoriGoldBright,
                        modifier = Modifier.height(14.dp)
                    )
                    Text(
                        text = "${ffSpeed}×",
                        style = MaterialTheme.typography.labelMedium,
                        color = ZeldaColors.PicoriGoldBright
                    )
                }
            }
            if (gamepadActive && showFpsPill) {
                Icon(
                    imageVector = Icons.Rounded.Gamepad,
                    contentDescription = stringResource(R.string.gamepad_connected_badge),
                    tint = ZeldaColors.PicoriGoldBright,
                    modifier = Modifier.height(14.dp)
                )
            }
        }
    }
}

@Composable
private fun OverlayHeaderTelemetryLine(telemetryState: State<TelemetrySnapshot>) {
    val telemetry = telemetryState.value
    Text(
        text = "${telemetry.gpu} • ${String.format(Locale.US, "%.0f FPS", telemetry.fps)}",
        style = MaterialTheme.typography.labelMedium,
        color = ZeldaColors.HyruleEmerald,
        maxLines = 1
    )
}
