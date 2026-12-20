package dev.picori.tmc

import android.content.Intent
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
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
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

    private val overlayOpenState = mutableStateOf(false)
    private val editLayoutModeState = mutableStateOf(false)
    private val pausedState = mutableStateOf(false)
    private val telemetryState = mutableStateOf(TelemetrySnapshot())
    private val toastState = mutableStateOf<String?>(null)

    private var lastChordSeq: Int = 0
    private var lastToastSeq: Int = 0
    private var activeQuickSlot: Int = 1
    private var composeOwner: OverlayLifecycleOwner? = null
    private var overlayContainer: FrameLayout? = null

    override fun getLibraries(): Array<String> = arrayOf("main")

    override fun onCreate(savedInstanceState: Bundle?) {
        settingsRepo = SettingsRepository.getInstance(this)
        val initialSettings = runBlocking { settingsRepo.current() }

        val romPath = intent?.getStringExtra(EXTRA_ROM_PATH).orEmpty().ifBlank {
            val patched = RomManager.patchedRomFile(this)
            val base = RomManager.baseRomFile(this)
            if (initialSettings.useTranslatedRom && patched.exists()) patched.absolutePath else base.absolutePath
        }
        val isTranslated = intent?.getBooleanExtra(EXTRA_IS_TRANSLATED, false) ?: false

        if (NativeBridge.ensureLoaded()) {
            NativeBridge.nativeConfigureLaunch(filesDir.absolutePath, romPath, isTranslated)
            activeQuickSlot = initialSettings.quickStateSlot.coerceIn(1, 3)
            NativeBridge.applySettings(initialSettings)
            NativeBridge.setFastForward(1)
            NativeBridge.nativeSetPaused(false)
            NativeBridge.nativeSetTouchMask(0)
        }

        super.onCreate(savedInstanceState)
        configureImmersiveWindow()
        hideSystemBars()
        applyDisplayRefreshRate(initialSettings.targetFps)
        attachComposeOverlay()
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
                val settings by settingsRepo.settingsFlow.collectAsState(initial = Hd2dSettings())
                val telemetry by telemetryState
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
                        telemetry = telemetry,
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
                            overlayOpenState.value = false
                            editLayoutModeState.value = true
                            NativeBridge.nativeSetTouchMask(0)
                            hideSystemBars()
                        },
                        onFinishEditLayout = {
                            editLayoutModeState.value = false
                            toastState.value = getString(R.string.toast_layout_saved)
                            hideSystemBars()
                        },
                        onSetFastForward = { mul ->
                            NativeBridge.setFastForward(mul)
                        },
                        onUpdateSettings = { updated ->
                            activeQuickSlot = updated.quickStateSlot.coerceIn(1, 3)
                            applyDisplayRefreshRate(updated.targetFps)
                            NativeBridge.applySettings(updated)
                            uiScope.launch { settingsRepo.save(updated) }
                        },
                        onResetVisualDefaults = {
                            uiScope.launch {
                                val reset = settingsRepo.update { it.resetVisualToLaunchCalibration() }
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
        uiScope.launch {
            while (isActive) {
                val snap = NativeBridge.readTelemetry()
                telemetryState.value = snap
                if (snap.toastSeq != lastToastSeq) {
                    lastToastSeq = snap.toastSeq
                    when (snap.toastCode) {
                        1 -> toastState.value = getString(R.string.toast_state_saved, activeQuickSlot)
                        2 -> toastState.value = getString(R.string.toast_state_loaded, activeQuickSlot)
                        3 -> toastState.value = getString(R.string.toast_hd2d_toggled)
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
                delay(110L)
            }
        }
    }

    private fun toggleOverlay() {
        if (editLayoutModeState.value) {
            editLayoutModeState.value = false
            toastState.value = getString(R.string.toast_layout_saved)
            hideSystemBars()
            return
        }
        overlayOpenState.value = !overlayOpenState.value
        if (overlayOpenState.value) {
            NativeBridge.nativeSetTouchMask(0)
        }
        hideSystemBars()
    }

    private fun exitToLauncher() {
        overlayOpenState.value = false
        editLayoutModeState.value = false
        pausedState.value = false
        NativeBridge.setFastForward(1)
        NativeBridge.nativeSetTouchMask(0)
        NativeBridge.nativeSetPaused(false)
        NativeBridge.nativeFlushSram()
        NativeBridge.nativeRequestExitToLauncher()
        val intent = Intent(this, LauncherActivity::class.java).apply {
            addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP)
        }
        startActivity(intent)
        finish()
    }

    @Deprecated("Intercepts Android Back so it toggles the live Side Overlay instead of killing gameplay.")
    override fun onBackPressed() {
        toggleOverlay()
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (event.keyCode == KeyEvent.KEYCODE_BACK) {
            if (event.action == KeyEvent.ACTION_UP && event.repeatCount == 0) {
                toggleOverlay()
            }
            return true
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
        NativeBridge.nativeSetTouchMask(0)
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
    }
}
