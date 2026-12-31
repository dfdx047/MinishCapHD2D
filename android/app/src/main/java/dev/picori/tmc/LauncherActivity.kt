// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc

import android.Manifest
import android.content.Intent
import android.graphics.Color
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.view.KeyEvent
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.appcompat.app.AppCompatDelegate
import androidx.compose.material3.SnackbarHostState
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.core.os.LocaleListCompat
import androidx.lifecycle.lifecycleScope
import dev.picori.tmc.data.Hd2dSettings
import dev.picori.tmc.data.SettingsRepository
import dev.picori.tmc.rom.PatchApplyOutcome
import dev.picori.tmc.rom.PatchFailure
import dev.picori.tmc.rom.RomImportOutcome
import dev.picori.tmc.rom.RomManager
import dev.picori.tmc.rom.RomStatus
import dev.picori.tmc.ui.components.UpdateAvailableDialog
import dev.picori.tmc.ui.launcher.LauncherScreen
import dev.picori.tmc.ui.theme.MinishZeldaTheme
import dev.picori.tmc.update.DownloadProgress
import dev.picori.tmc.update.ReleaseUpdateInfo
import dev.picori.tmc.update.UpdateCheckOutcome
import dev.picori.tmc.update.UpdateChecker
import dev.picori.tmc.update.UpdateNotifier
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext
import java.io.File

/**
 * Hyrule Emerald & Picori Gold Jetpack Compose Launcher.
 * Extends AppCompatActivity so `AppCompatDelegate.setApplicationLocales` switches
 * cleanly across PT-BR, English, Spanish, and System locales on API 29..37.
 */
class LauncherActivity : AppCompatActivity() {

    private lateinit var settingsRepo: SettingsRepository
    private val settingsWriteMutex = Mutex()
    private val selectedTabState = mutableIntStateOf(0)
    private val romStatusState = mutableStateOf(RomStatus())
    private val busyMessageState = mutableStateOf<String?>(null)
    private val pendingSnackbar = mutableStateOf<String?>(null)

    // In-App Auto-Updater state
    private val availableUpdateState = mutableStateOf<ReleaseUpdateInfo?>(null)
    private val showUpdateDialogState = mutableStateOf(false)
    private val checkingUpdatesState = mutableStateOf(false)
    private val downloadProgressState = mutableStateOf<DownloadProgress?>(null)
    private val downloadErrorState = mutableStateOf<String?>(null)
    private var pendingInstallApkFile: File? = null
    private var pendingNotificationRelease: ReleaseUpdateInfo? = null

    private val requestNotifPermLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { granted ->
        val rel = pendingNotificationRelease
        pendingNotificationRelease = null
        if (granted && rel != null) {
            UpdateNotifier.notifyUpdateAvailable(this, rel)
        }
    }

    private val pickRomLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) handleRomImport(uri)
    }

    private val pickPatchLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) handlePatchImport(uri)
    }

    private val exportSramLauncher = registerForActivityResult(
        ActivityResultContracts.CreateDocument("application/octet-stream")
    ) { uri: Uri? ->
        if (uri != null) {
            lifecycleScope.launch {
                val ok = RomManager.exportSramToUri(this@LauncherActivity, uri)
                pendingSnackbar.value = getString(if (ok) R.string.sram_export_ok else R.string.sram_export_fail)
            }
        }
    }

    private val importSramLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            lifecycleScope.launch {
                val ok = RomManager.importSramFromUri(this@LauncherActivity, uri)
                pendingSnackbar.value = getString(if (ok) R.string.sram_import_ok else R.string.sram_import_fail)
                refreshRomStatus()
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge(
            statusBarStyle = SystemBarStyle.dark(Color.TRANSPARENT),
            navigationBarStyle = SystemBarStyle.dark(Color.TRANSPARENT)
        )
        UpdateNotifier.ensureChannel(this)
        settingsRepo = SettingsRepository.getInstance(this)
        val initialSettings = runBlocking { settingsRepo.current() }
        if (savedInstanceState != null) {
            selectedTabState.intValue = savedInstanceState.getInt(KEY_SELECTED_TAB, 0).coerceIn(0, 4)
        }

        handleUpdateIntentExtras(intent)
        maybeAutoCheckForUpdates(initialSettings)

        setContent {
            val settings by settingsRepo.settingsFlow.collectAsState(initial = initialSettings)
            val romStatus by romStatusState
            val busyMessage by busyMessageState
            val selectedTab by selectedTabState
            val availableUpdate by availableUpdateState
            val showUpdateDialog by showUpdateDialogState
            val checkingUpdates by checkingUpdatesState
            val downloadProgress by downloadProgressState
            val downloadError by downloadErrorState
            val snackbarHostState = remember { SnackbarHostState() }
            val toastMsg by pendingSnackbar

            LaunchedEffect(toastMsg) {
                val msg = toastMsg
                if (msg != null) {
                    snackbarHostState.showSnackbar(msg)
                    pendingSnackbar.value = null
                }
            }

            MinishZeldaTheme {
                LauncherScreen(
                    settings = settings,
                    romStatus = romStatus,
                    selectedTab = selectedTab,
                    onSelectTab = { selectedTabState.intValue = it.coerceIn(0, 4) },
                    busyMessage = busyMessage,
                    availableUpdate = availableUpdate,
                    checkingUpdates = checkingUpdates,
                    snackbarHostState = snackbarHostState,
                    onPlayClick = { launchGame(settings, romStatus) },
                    onImportRomClick = {
                        pickRomLauncher.launch(arrayOf("*/*"))
                    },
                    onImportPatchClick = {
                        pickPatchLauncher.launch(arrayOf("*/*"))
                    },
                    onRemovePatchClick = {
                        lifecycleScope.launch {
                            RomManager.removePatch(this@LauncherActivity)
                            refreshRomStatus()
                            pendingSnackbar.value = getString(R.string.patch_removed)
                        }
                    },
                    onExportSramClick = {
                        exportSramLauncher.launch("minish_cap_hd2d.sav")
                    },
                    onImportSramClick = {
                        importSramLauncher.launch(arrayOf("*/*"))
                    },
                    onUpdateSettings = { updated ->
                        lifecycleScope.launch {
                            settingsWriteMutex.withLock {
                                withContext(NonCancellable) {
                                    settingsRepo.save(updated)
                                }
                            }
                        }
                    },
                    onResetVisualDefaults = {
                        lifecycleScope.launch {
                            settingsWriteMutex.withLock {
                                withContext(NonCancellable) {
                                    settingsRepo.update { it.resetVisualToLaunchCalibration() }
                                }
                            }
                            pendingSnackbar.value = getString(R.string.toast_defaults_restored)
                        }
                    },
                    onLanguageSelected = { tag ->
                        lifecycleScope.launch {
                            settingsWriteMutex.withLock {
                                withContext(NonCancellable) {
                                    settingsRepo.update { it.copy(languageTag = tag) }
                                }
                            }
                            val locales = if (tag.isBlank()) {
                                LocaleListCompat.getEmptyLocaleList()
                            } else {
                                LocaleListCompat.forLanguageTags(tag)
                            }
                            AppCompatDelegate.setApplicationLocales(locales)
                        }
                    },
                    onCheckUpdatesClick = {
                        checkForUpdates(manual = true)
                    },
                    onOpenUpdateDialog = {
                        if (availableUpdate != null) {
                            downloadErrorState.value = null
                            showUpdateDialogState.value = true
                        }
                    }
                )

                val dialogRelease = availableUpdate
                if (showUpdateDialog && dialogRelease != null) {
                    UpdateAvailableDialog(
                        release = dialogRelease,
                        initialLanguage = settings.languageTag,
                        downloadProgress = downloadProgress,
                        downloadError = downloadError,
                        onUpdateNow = { startUpdateDownloadAndInstall(dialogRelease) },
                        onLater = { showUpdateDialogState.value = false },
                        onIgnoreVersion = {
                            showUpdateDialogState.value = false
                            availableUpdateState.value = null
                            lifecycleScope.launch {
                                settingsWriteMutex.withLock {
                                    withContext(NonCancellable) {
                                        settingsRepo.update { it.copy(ignoredUpdateVersion = dialogRelease.tagName) }
                                    }
                                }
                            }
                            pendingSnackbar.value = getString(R.string.update_ignored_toast, dialogRelease.tagName)
                        }
                    )
                }
            }
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        handleUpdateIntentExtras(intent)
    }

    private fun handleUpdateIntentExtras(intent: Intent?) {
        if (intent == null) return
        if (intent.getBooleanExtra(UpdateNotifier.EXTRA_OPEN_UPDATE_DIALOG, false)) {
            intent.removeExtra(UpdateNotifier.EXTRA_OPEN_UPDATE_DIALOG)
            if (availableUpdateState.value != null) {
                showUpdateDialogState.value = true
            } else {
                checkForUpdates(manual = true)
            }
        }
    }

    private fun maybeAutoCheckForUpdates(settings: Hd2dSettings) {
        if (!settings.autoCheckUpdates) return
        val now = System.currentTimeMillis()
        if (now - settings.lastUpdateCheckMs < UpdateChecker.AUTO_CHECK_COOLDOWN_MS) return
        checkForUpdates(manual = false)
    }

    private fun checkForUpdates(manual: Boolean) {
        if (checkingUpdatesState.value) return
        checkingUpdatesState.value = true
        lifecycleScope.launch {
            val currentSettings = settingsRepo.current()
            val outcome = UpdateChecker.checkForUpdates(BuildConfig.VERSION_NAME)
            checkingUpdatesState.value = false

            settingsWriteMutex.withLock {
                withContext(NonCancellable) {
                    settingsRepo.update { it.copy(lastUpdateCheckMs = System.currentTimeMillis()) }
                }
            }

            when (outcome) {
                is UpdateCheckOutcome.UpdateAvailable -> {
                    val rel = outcome.release
                    val ignored = !manual && currentSettings.ignoredUpdateVersion.equals(rel.tagName, ignoreCase = true)
                    if (!ignored) {
                        availableUpdateState.value = rel
                        downloadErrorState.value = null
                        showUpdateDialogState.value = true
                        postOrRequestUpdateNotification(rel)
                    }
                }
                is UpdateCheckOutcome.UpToDate -> {
                    if (manual) {
                        pendingSnackbar.value = getString(R.string.update_up_to_date, BuildConfig.ENGINE_VERSION)
                    }
                }
                is UpdateCheckOutcome.Error -> {
                    if (manual) {
                        pendingSnackbar.value = getString(R.string.update_check_failed, outcome.message)
                    }
                }
            }
        }
    }

    private fun postOrRequestUpdateNotification(release: ReleaseUpdateInfo) {
        if (UpdateNotifier.hasNotificationPermission(this)) {
            UpdateNotifier.notifyUpdateAvailable(this, release)
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            pendingNotificationRelease = release
            requestNotifPermLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
    }

    private fun startUpdateDownloadAndInstall(release: ReleaseUpdateInfo) {
        if (downloadProgressState.value != null) return
        downloadErrorState.value = null
        downloadProgressState.value = DownloadProgress(0L, release.apkSizeBytes)
        lifecycleScope.launch {
            val result = UpdateChecker.downloadApk(this@LauncherActivity, release) { progress ->
                downloadProgressState.value = progress
            }
            downloadProgressState.value = null
            result.onSuccess { apkFile ->
                if (UpdateChecker.canRequestPackageInstalls(this@LauncherActivity)) {
                    UpdateChecker.launchApkInstaller(this@LauncherActivity, apkFile)
                } else {
                    pendingInstallApkFile = apkFile
                    pendingSnackbar.value = getString(R.string.update_allow_install_hint)
                    UpdateChecker.openInstallPermissionSettings(this@LauncherActivity)
                }
            }.onFailure { err ->
                downloadErrorState.value = err.message ?: err.javaClass.simpleName
            }
        }
    }

    override fun onSaveInstanceState(outState: Bundle) {
        super.onSaveInstanceState(outState)
        outState.putInt(KEY_SELECTED_TAB, selectedTabState.intValue)
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (event.action == KeyEvent.ACTION_DOWN && event.repeatCount == 0) {
            when (event.keyCode) {
                KeyEvent.KEYCODE_BUTTON_L1 -> {
                    selectedTabState.intValue = (selectedTabState.intValue + 4) % 5
                    return true
                }
                KeyEvent.KEYCODE_BUTTON_R1 -> {
                    selectedTabState.intValue = (selectedTabState.intValue + 1) % 5
                    return true
                }
            }
        }
        return super.dispatchKeyEvent(event)
    }

    override fun onResume() {
        super.onResume()
        refreshRomStatus()
        val apk = pendingInstallApkFile
        if (apk != null && apk.exists() && UpdateChecker.canRequestPackageInstalls(this)) {
            pendingInstallApkFile = null
            UpdateChecker.launchApkInstaller(this, apk)
        }
    }

    private fun refreshRomStatus() {
        lifecycleScope.launch {
            romStatusState.value = RomManager.inspectStatus(this@LauncherActivity)
        }
    }

    private fun handleRomImport(uri: Uri) {
        lifecycleScope.launch {
            busyMessageState.value = getString(R.string.rom_importing)
            val outcome = RomManager.importRomFromUri(this@LauncherActivity, uri)
            busyMessageState.value = null
            pendingSnackbar.value = when (outcome) {
                is RomImportOutcome.Success -> getString(R.string.rom_import_success)
                is RomImportOutcome.WrongRegion -> {
                    if (outcome.detectedCode == RomManager.GAME_CODE_EU) {
                        getString(R.string.rom_error_wrong_region_eu)
                    } else {
                        getString(R.string.rom_error_wrong_region_jp)
                    }
                }
                is RomImportOutcome.InvalidSha1 -> getString(
                    R.string.rom_error_invalid_sha1,
                    outcome.actualSha1.take(12)
                )
                is RomImportOutcome.NoGbaInZip -> getString(R.string.rom_error_no_gba_in_zip, outcome.fileName)
                is RomImportOutcome.IoError -> getString(R.string.rom_error_io, outcome.message)
            }
            refreshRomStatus()
        }
    }

    private fun handlePatchImport(uri: Uri) {
        lifecycleScope.launch {
            busyMessageState.value = getString(R.string.patch_applying)
            val outcome = RomManager.applyPatchFromUri(this@LauncherActivity, uri)
            busyMessageState.value = null
            pendingSnackbar.value = when (outcome) {
                is PatchApplyOutcome.Success -> {
                    settingsRepo.update { it.copy(useTranslatedRom = true) }
                    getString(R.string.patch_success, outcome.format.name, outcome.crc32Hex)
                }
                PatchApplyOutcome.MissingBaseRom -> getString(R.string.patch_error_missing_rom)
                is PatchApplyOutcome.Failure -> when (outcome.failure) {
                    is PatchFailure.UnsupportedFormat -> getString(R.string.patch_error_unsupported)
                    is PatchFailure.SourceCrcMismatch -> getString(R.string.patch_error_source_crc)
                    is PatchFailure.TargetCrcMismatch -> getString(R.string.patch_error_target_crc)
                    is PatchFailure.CorruptedPatch,
                    is PatchFailure.OutputBoundsExceeded -> getString(R.string.patch_error_corrupt)
                }
                is PatchApplyOutcome.IoError -> getString(R.string.rom_error_io, outcome.message)
            }
            refreshRomStatus()
        }
    }

    private fun launchGame(settings: Hd2dSettings, romStatus: RomStatus) {
        if (!romStatus.hasValidUsaRom) return
        val usePatched = romStatus.hasPatchedRom && settings.useTranslatedRom
        val romPath = if (usePatched) romStatus.patchedRomPath else romStatus.baseRomPath

        val intent = Intent(this, GameActivity::class.java).apply {
            putExtra(GameActivity.EXTRA_ROM_PATH, romPath)
            putExtra(GameActivity.EXTRA_IS_TRANSLATED, usePatched)
            putExtra(GameActivity.EXTRA_GAME_LANGUAGE, settings.gameLanguage)
        }
        startActivity(intent)
    }

    companion object {
        private const val KEY_SELECTED_TAB = "selected_tab"
    }
}
