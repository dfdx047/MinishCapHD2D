// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc

import android.content.Intent
import android.content.pm.ActivityInfo
import android.os.Build
import android.os.Bundle
import android.view.KeyEvent
import android.view.Surface
import android.view.SurfaceView
import android.view.View
import android.view.ViewGroup
import android.view.WindowManager
import android.widget.FrameLayout
import android.widget.RelativeLayout
import androidx.core.view.ViewCompat
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.platform.ComposeView
import androidx.compose.ui.platform.ViewCompositionStrategy
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.LifecycleRegistry
import androidx.lifecycle.setViewTreeLifecycleOwner
import androidx.savedstate.SavedStateRegistry
import androidx.savedstate.SavedStateRegistryController
import androidx.savedstate.SavedStateRegistryOwner
import androidx.savedstate.setViewTreeSavedStateRegistryOwner
import dev.picori.tmc.data.Hd2dSettings
import dev.picori.tmc.data.SettingsRepository
import dev.picori.tmc.rom.RomManager
import dev.picori.tmc.ui.ingame.InGameHudAndSideOverlay
import dev.picori.tmc.ui.theme.MinishZeldaTheme
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import org.libsdl.app.SDLActivity

/**
 * Native SDL3 + Vulkan 1.1 Game Activity for Minish Cap HD-2D.
 *
 * Hosts a Jetpack Compose overlay (`InGameHudAndSideOverlay`) directly atop SDL's surface
 * without a full-screen scrim, allowing live slider previews, multi-touch controls with
 * automatic gamepad hiding, and non-destructive Back/chord handling.
 */
class GameActivity : SDLActivity() {

    private lateinit var settingsRepo: SettingsRepository
    private val uiScope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val settingsWriteMutex = Mutex()
    private lateinit var initialSettingsSnapshot: Hd2dSettings

    private val overlayOpenState = mutableStateOf(false)
    private val editLayoutModeState = mutableStateOf(false)
    private val pausedState = mutableStateOf(false)
    private val telemetryState = mutableStateOf(TelemetrySnapshot())
    private val inMenuState = mutableStateOf(false)
    private val gamepadActiveState = mutableStateOf(false)
    private val ffSpeedState = mutableIntStateOf(1)
    private val toastState = mutableStateOf<String?>(null)
    private var showFpsPillEnabled: Boolean = true
    private var pendingSaveJob: kotlinx.coroutines.Job? = null

    private var lastChordSeq: Int = 0
    private var lastToastSeq: Int = 0
    private var activeQuickSlot: Int = 1
    private var currentOrientationMode: Int = Hd2dSettings.ORIENTATION_AUTO
    private var composeOwner: OverlayLifecycleOwner? = null
    private var overlayContainer: FrameLayout? = null
    private var overlayComposeView: ComposeView? = null

    /* Java-side chord tracker so L3+R3 and Select+L1 can ALSO close the Side Overlay
     * while the Compose overlay holds input focus on physical gamepads (AYN Odin 3). */
    private var javaL3Down = false
    private var javaR3Down = false
    private var javaSelDown = false
    private var javaL1Down = false
    private var javaChordConsumed = false

    override fun getLibraries(): Array<String> = arrayOf("main")

    private fun applyGameOrientation(mode: Int) {
        currentOrientationMode = mode
        val desired = when (mode) {
            Hd2dSettings.ORIENTATION_LANDSCAPE -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
            Hd2dSettings.ORIENTATION_PORTRAIT -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
            else -> ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR
        }
        if (requestedOrientation != desired) {
            requestedOrientation = desired
        }
    }

    override fun setOrientationBis(w: Int, h: Int, resizable: Boolean, hint: String?) {
        // Respect user's selected in-game orientation (Auto / Landscape / Portrait) without restart.
        applyGameOrientation(currentOrientationMode)
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        settingsRepo = SettingsRepository.getInstance(this)
        val initialSettings = runBlocking { settingsRepo.current() }
        initialSettingsSnapshot = initialSettings

        val romPath = intent?.getStringExtra(EXTRA_ROM_PATH).orEmpty().ifBlank {
            val patched = RomManager.patchedRomFile(this)
            val base = RomManager.baseRomFile(this)
            if (initialSettings.useTranslatedRom && patched.exists()) patched.absolutePath else base.absolutePath
        }
        val isTranslated = intent?.getBooleanExtra(EXTRA_IS_TRANSLATED, false) ?: false
        val gameLanguage = intent?.getStringExtra(EXTRA_GAME_LANGUAGE).orEmpty().ifBlank {
            initialSettings.gameLanguage
        }

        if (NativeBridge.ensureLoaded()) {
            NativeBridge.nativeConfigureLaunch(filesDir.absolutePath, romPath, isTranslated, gameLanguage)
            activeQuickSlot = initialSettings.quickStateSlot.coerceIn(1, 3)
            NativeBridge.setOverlayOpen(false)
            NativeBridge.setFastForward(1)
            NativeBridge.nativeSetPaused(false)
            NativeBridge.clearTouchState()
        }

        super.onCreate(savedInstanceState)
        applyGameOrientation(initialSettings.gameOrientation)
        configureImmersiveWindow()
        hideSystemBars()
        applyDisplayRefreshRate(initialSettings.targetFps)
        if (NativeBridge.ensureLoaded()) {
            NativeBridge.applySettings(initialSettings)
        }
        attachComposeOverlay()
        updateOverlayFocusMode(false)
        startTelemetryAndChordLoop()
    }

    private fun attachComposeOverlay() {
        val root = mLayout ?: return
        val owner = OverlayLifecycleOwner().also {
            it.performRestore(null)
            it.handleLifecycleEvent(Lifecycle.Event.ON_CREATE)
            it.handleLifecycleEvent(Lifecycle.Event.ON_START)
            it.handleLifecycleEvent(Lifecycle.Event.ON_RESUME)
        }
        composeOwner = owner
        // WindowRecomposer resolves ViewTreeLifecycleOwner / SavedStateRegistryOwner on the
        // decorView & content root (mLayout), so register the owner on both!
        window.decorView.setViewTreeLifecycleOwner(owner)
        window.decorView.setViewTreeSavedStateRegistryOwner(owner)
        root.setViewTreeLifecycleOwner(owner)
        root.setViewTreeSavedStateRegistryOwner(owner)

        val composeView = ComposeView(this).apply {
            setViewCompositionStrategy(ViewCompositionStrategy.DisposeOnViewTreeLifecycleDestroyed)
            setViewTreeLifecycleOwner(owner)
            setViewTreeSavedStateRegistryOwner(owner)
            setContent {
                val settings by settingsRepo.settingsFlow.collectAsState(initial = initialSettingsSnapshot)
                val inMenu by inMenuState
                val gamepadActive by gamepadActiveState
                val ffSpeed by ffSpeedState
                val overlayOpen by overlayOpenState
                val editLayoutMode by editLayoutModeState
                val isPaused by pausedState
                val toast by toastState

                LaunchedEffect(toast) {
                    if (toast != null) {
                        delay(1800L)
                        toastState.value = null
                    }
                }

                MinishZeldaTheme {
                    InGameHudAndSideOverlay(
                        settings = settings,
                        telemetryState = telemetryState,
                        inMenu = inMenu,
                        gamepadActive = gamepadActive,
                        ffSpeed = ffSpeed,
                        overlayOpen = overlayOpen,
                        editLayoutMode = editLayoutMode,
                        isPaused = isPaused,
                        toastMessage = toast,
                        onToggleOverlay = { toggleOverlay() },
                        onTogglePause = {
                            val next = !pausedState.value
                            pausedState.value = next
                            NativeBridge.nativeSetPaused(next)
                        },
                        onEnterEditLayout = {
                            setOverlayOpenState(false)
                            editLayoutModeState.value = true
                            NativeBridge.clearTouchState()
                            hideSystemBars()
                        },
                        onFinishEditLayout = {
                            editLayoutModeState.value = false
                            toastState.value = getString(R.string.toast_layout_saved)
                            updateOverlayFocusMode(false)
                            hideSystemBars()
                        },
                        onSetFastForward = { mul ->
                            NativeBridge.setFastForward(mul)
                        },
                        onUpdateSettings = { updated ->
                            activeQuickSlot = updated.quickStateSlot.coerceIn(1, 3)
                            showFpsPillEnabled = updated.showFpsPill
                            applyGameOrientation(updated.gameOrientation)
                            applyDisplayRefreshRate(updated.targetFps)
                            NativeBridge.applySettings(updated)
                            pendingSaveJob?.cancel()
                            pendingSaveJob = uiScope.launch {
                                delay(160L)
                                settingsWriteMutex.withLock {
                                    withContext(NonCancellable) {
                                        settingsRepo.save(updated)
                                    }
                                }
                            }
                        },
                        onResetVisualDefaults = {
                            uiScope.launch {
                                val reset = settingsWriteMutex.withLock {
                                    withContext(NonCancellable) {
                                        settingsRepo.update { it.resetVisualToLaunchCalibration() }
                                    }
                                }
                                NativeBridge.nativeResetHd2dDefaults()
                                NativeBridge.applySettings(reset)
                                toastState.value = getString(R.string.toast_defaults_restored)
                            }
                        },
                        onSaveState = { slot ->
                            NativeBridge.nativeSaveState(slot)
                            toastState.value = getString(R.string.toast_state_saved, slot)
                        },
                        onLoadState = { slot ->
                            NativeBridge.nativeLoadState(slot)
                            toastState.value = getString(R.string.toast_state_loaded, slot)
                        },
                        onExitToLauncher = { exitToLauncher() },
                        onTouchMaskChanged = { mask -> NativeBridge.nativeSetTouchMask(mask) }
                    )
                }
            }
        }

        overlayComposeView = composeView
        val container = FrameLayout(this).apply {
            setViewTreeLifecycleOwner(owner)
            setViewTreeSavedStateRegistryOwner(owner)
            addView(
                composeView,
                FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.MATCH_PARENT
                )
            )
        }
        overlayContainer = container

        val lp = RelativeLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.MATCH_PARENT
        )
        root.addView(container, lp)
    }

    private fun startTelemetryAndChordLoop() {
        showFpsPillEnabled = initialSettingsSnapshot.showFpsPill
        uiScope.launch {
            var lastUiPublishMs = 0L
            var lastShownFps = -1
            var lastShownFtTenth = -1
            var lastShownBiome = -1
            var lastShownMode = -1
            var lastShownHdr = ""
            while (isActive) {
                val snap = NativeBridge.readTelemetry()
                if (inMenuState.value != snap.inMenu) inMenuState.value = snap.inMenu
                if (gamepadActiveState.value != snap.gamepad) gamepadActiveState.value = snap.gamepad
                if (ffSpeedState.intValue != snap.ffSpeed) ffSpeedState.intValue = snap.ffSpeed

                /* Throttle Compose telemetry writes to 2 Hz (500 ms) AND skip completely when
                 * the FPS pill is hidden and overlay is closed — prevents full-screen 2712x1220
                 * transparent Compose queueBuffer stalls (~18 FPS / 110-216ms) on Mali-G615! */
                val needTelemetryUi = showFpsPillEnabled || overlayOpenState.value
                val nowMs = android.os.SystemClock.uptimeMillis()
                if (needTelemetryUi && (nowMs - lastUiPublishMs) >= 500L) {
                    val fpsInt = kotlin.math.round(snap.fps).toInt()
                    val ftTenth = kotlin.math.round(snap.frametimeMs * 2f).toInt() // 0.5 ms granularity
                    if (fpsInt != lastShownFps || ftTenth != lastShownFtTenth ||
                        snap.biome != lastShownBiome || snap.renderMode != lastShownMode ||
                        snap.hdr != lastShownHdr) {
                        lastUiPublishMs = nowMs
                        lastShownFps = fpsInt
                        lastShownFtTenth = ftTenth
                        lastShownBiome = snap.biome
                        lastShownMode = snap.renderMode
                        lastShownHdr = snap.hdr
                        telemetryState.value = snap
                    }
                }
                if (snap.toastSeq != lastToastSeq) {
                    lastToastSeq = snap.toastSeq
                    when (snap.toastCode) {
                        1 -> toastState.value = getString(R.string.toast_state_saved, activeQuickSlot)
                        2 -> toastState.value = getString(R.string.toast_state_loaded, activeQuickSlot)
                        3 -> {
                            toastState.value = getString(R.string.toast_hd2d_toggled)
                            val newMode = snap.renderMode.coerceIn(0, 3)
                            uiScope.launch {
                                settingsWriteMutex.withLock {
                                    withContext(NonCancellable) {
                                        settingsRepo.update { it.copy(renderMode = newMode) }
                                    }
                                }
                            }
                        }
                    }
                }
                val seq = try {
                    NativeBridge.nativeGetOverlayChordSeq()
                } catch (_: Throwable) {
                    lastChordSeq
                }
                if (seq != lastChordSeq) {
                    lastChordSeq = seq
                    toggleOverlay()
                }
                delay(120L)
            }
        }
    }

    private fun updateOverlayFocusMode(open: Boolean) {
        val container = overlayContainer
        val compose = overlayComposeView
        val surface = findSurfaceView(mLayout)
        if (open) {
            surface?.clearFocus()
            surface?.isFocusable = false
            surface?.isFocusableInTouchMode = false
            container?.descendantFocusability = ViewGroup.FOCUS_AFTER_DESCENDANTS
            container?.isFocusable = false
            compose?.isFocusable = true
            compose?.isFocusableInTouchMode = true
            compose?.post { compose.requestFocus() }
        } else {
            container?.clearFocus()
            container?.descendantFocusability = ViewGroup.FOCUS_BLOCK_DESCENDANTS
            surface?.post {
                surface.isFocusable = true
                surface.isFocusableInTouchMode = true
                surface.requestFocus()
            }
        }
    }

    private fun setOverlayOpenState(open: Boolean) {
        overlayOpenState.value = open
        NativeBridge.setOverlayOpen(open)
        NativeBridge.clearTouchState()
        updateOverlayFocusMode(open)
        hideSystemBars()
    }

    private fun toggleOverlay() {
        if (editLayoutModeState.value) {
            editLayoutModeState.value = false
            toastState.value = getString(R.string.toast_layout_saved)
            updateOverlayFocusMode(false)
            hideSystemBars()
            return
        }
        setOverlayOpenState(!overlayOpenState.value)
    }

    private fun exitToLauncher() {
        overlayOpenState.value = false
        editLayoutModeState.value = false
        pausedState.value = false
        NativeBridge.setOverlayOpen(false)
        NativeBridge.setFastForward(1)
        NativeBridge.clearTouchState()
        NativeBridge.nativeSetPaused(false)
        NativeBridge.nativeFlushSram()
        val intent = Intent(this, LauncherActivity::class.java).apply {
            addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP)
        }
        startActivity(intent)
        uiScope.launch {
            delay(100L)
            NativeBridge.nativeRequestExitToLauncher()
            finish()
        }
    }

    @Deprecated("Intercepts Android Back so it toggles the live Side Overlay instead of killing gameplay.")
    override fun onBackPressed() {
        toggleOverlay()
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        val code = event.keyCode
        val isDown = (event.action == KeyEvent.ACTION_DOWN)
        val isUp = (event.action == KeyEvent.ACTION_UP)

        if (code == KeyEvent.KEYCODE_BACK) {
            if (isUp && event.repeatCount == 0) {
                toggleOverlay()
            }
            return true
        }

        // Track physical gamepad chords on Java side so L3+R3 and Select+L1 can cleanly
        // close the Side Overlay while Compose owns focus (AYN Odin 3).
        when (code) {
            KeyEvent.KEYCODE_BUTTON_THUMBL -> javaL3Down = isDown
            KeyEvent.KEYCODE_BUTTON_THUMBR -> javaR3Down = isDown
            KeyEvent.KEYCODE_BUTTON_SELECT -> javaSelDown = isDown
            KeyEvent.KEYCODE_BUTTON_L1 -> javaL1Down = isDown
        }
        val chordActive = (javaL3Down && javaR3Down) || (javaSelDown && javaL1Down)
        if (!chordActive) {
            javaChordConsumed = false
        }

        if (overlayOpenState.value) {
            if (chordActive && !javaChordConsumed) {
                javaChordConsumed = true
                setOverlayOpenState(false)
                return true
            }
            if (code == KeyEvent.KEYCODE_BUTTON_B) {
                if (isUp && event.repeatCount == 0) {
                    setOverlayOpenState(false)
                }
                return true
            }
            // Route D-Pad / A / Enter to Compose overlay; never leak to SDL surface while open!
            val dispatched = if (code == KeyEvent.KEYCODE_BUTTON_A) {
                KeyEvent(
                    event.downTime, event.eventTime, event.action,
                    KeyEvent.KEYCODE_DPAD_CENTER, event.repeatCount, event.metaState,
                    event.deviceId, event.scanCode, event.flags, event.source
                )
            } else {
                event
            }
            val handled = overlayContainer?.dispatchKeyEvent(dispatched) == true
            if (handled) return true
            return super.dispatchKeyEvent(dispatched)
        } else {
            // Ensure SDL surface keeps focus while playing so physical gamepads never stall.
            val surface = findSurfaceView(mLayout)
            if (surface != null && !surface.hasFocus()) {
                surface.requestFocus()
            }
        }
        return super.dispatchKeyEvent(event)
    }

    override fun onStart() {
        super.onStart()
        hideSystemBars()
    }

    override fun onResume() {
        super.onResume()
        hideSystemBars()
        composeOwner?.handleLifecycleEvent(Lifecycle.Event.ON_RESUME)
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) {
            hideSystemBars()
        }
    }

    override fun onPause() {
        NativeBridge.setFastForward(1)
        NativeBridge.clearTouchState()
        NativeBridge.nativeFlushSram()
        composeOwner?.handleLifecycleEvent(Lifecycle.Event.ON_PAUSE)
        super.onPause()
    }

    override fun onDestroy() {
        NativeBridge.setFastForward(1)
        NativeBridge.nativeFlushSram()
        uiScope.cancel()
        composeOwner?.handleLifecycleEvent(Lifecycle.Event.ON_STOP)
        composeOwner?.handleLifecycleEvent(Lifecycle.Event.ON_DESTROY)
        composeOwner = null
        overlayContainer = null
        overlayComposeView = null
        super.onDestroy()
    }

    private fun configureImmersiveWindow() {
        WindowCompat.setDecorFitsSystemWindows(window, false)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        val lp = window.attributes
        lp.layoutInDisplayCutoutMode = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
        } else {
            WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
        }
        window.attributes = lp
        ViewCompat.setOnApplyWindowInsetsListener(window.decorView) { view, insets ->
            if (insets.isVisible(WindowInsetsCompat.Type.statusBars()) ||
                insets.isVisible(WindowInsetsCompat.Type.navigationBars())
            ) {
                view.post { hideSystemBars() }
            }
            insets
        }
    }

    private fun hideSystemBars() {
        val controller = WindowCompat.getInsetsController(window, window.decorView)
        controller.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        controller.hide(WindowInsetsCompat.Type.systemBars())
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = (
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                    or View.SYSTEM_UI_FLAG_FULLSCREEN
                    or View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                    or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    or View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                    or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                )
        }
    }

    private fun findSurfaceView(root: View?): SurfaceView? {
        if (root is SurfaceView) return root
        if (root is ViewGroup) {
            for (i in 0 until root.childCount) {
                val found = findSurfaceView(root.getChildAt(i))
                if (found != null) return found
            }
        }
        return null
    }

    private fun applyDisplayRefreshRate(targetFps: Int) {
        try {
            val disp = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                display
            } else {
                @Suppress("DEPRECATION")
                windowManager.defaultDisplay
            } ?: return

            val curMode = disp.mode
            val sameResModes = disp.supportedModes.filter {
                it.physicalWidth == curMode.physicalWidth && it.physicalHeight == curMode.physicalHeight
            }.ifEmpty { disp.supportedModes.toList() }

            val bestMode = when {
                targetFps <= 0 -> sameResModes.maxByOrNull { it.refreshRate }
                else -> sameResModes
                    .filter { it.refreshRate >= targetFps - 1f }
                    .minByOrNull { it.refreshRate }
                    ?: sameResModes.maxByOrNull { it.refreshRate }
            } ?: curMode

            val lp = window.attributes
            if (lp.preferredDisplayModeId != bestMode.modeId) {
                lp.preferredDisplayModeId = bestMode.modeId
                window.attributes = lp
            }

            val activeHz = bestMode.refreshRate.toInt().coerceIn(30, 360)
            if (NativeBridge.ensureLoaded()) {
                NativeBridge.nativeSetDisplayRefreshHz(activeHz)
            }

            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                val desiredFrameRate = when {
                    targetFps <= 0 -> bestMode.refreshRate
                    else -> targetFps.toFloat().coerceAtMost(bestMode.refreshRate)
                }
                val surface = findSurfaceView(mLayout)?.holder?.surface
                if (surface != null && surface.isValid) {
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
                        surface.setFrameRate(
                            desiredFrameRate,
                            Surface.FRAME_RATE_COMPATIBILITY_DEFAULT,
                            Surface.CHANGE_FRAME_RATE_ALWAYS
                        )
                    } else {
                        surface.setFrameRate(desiredFrameRate, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT)
                    }
                }
            }
        } catch (_: Throwable) {
        }
    }

    private class OverlayLifecycleOwner : LifecycleOwner, SavedStateRegistryOwner {
        private val lifecycleRegistry = LifecycleRegistry(this)
        private val savedStateController = SavedStateRegistryController.create(this)

        override val lifecycle: Lifecycle get() = lifecycleRegistry
        override val savedStateRegistry: SavedStateRegistry get() = savedStateController.savedStateRegistry

        fun performRestore(savedState: Bundle?) {
            savedStateController.performAttach()
            savedStateController.performRestore(savedState)
        }

        fun handleLifecycleEvent(event: Lifecycle.Event) {
            lifecycleRegistry.handleLifecycleEvent(event)
        }
    }

    companion object {
        const val EXTRA_ROM_PATH = "dev.picori.tmc.EXTRA_ROM_PATH"
        const val EXTRA_IS_TRANSLATED = "dev.picori.tmc.EXTRA_IS_TRANSLATED"
        const val EXTRA_GAME_LANGUAGE = "dev.picori.tmc.EXTRA_GAME_LANGUAGE"
    }
}
