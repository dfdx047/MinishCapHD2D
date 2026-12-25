package dev.picori.tmc

import android.content.Intent
import android.graphics.Color
import android.net.Uri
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
import androidx.compose.runtime.setValue
import androidx.core.os.LocaleListCompat
import androidx.lifecycle.lifecycleScope
import dev.picori.tmc.data.Hd2dSettings
import dev.picori.tmc.data.SettingsRepository
import dev.picori.tmc.rom.PatchApplyOutcome
import dev.picori.tmc.rom.PatchFailure
import dev.picori.tmc.rom.RomImportOutcome
import dev.picori.tmc.rom.RomManager
import dev.picori.tmc.rom.RomStatus
import dev.picori.tmc.ui.launcher.LauncherScreen
import dev.picori.tmc.ui.theme.MinishZeldaTheme
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.launch
import kotlinx.coroutines.runBlocking
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

/**
 * Hyrule Emerald & Picori Gold Jetpack Compose Launcher.
 * Extends AppCompatActivity so `AppCompatDelegate.setApplicationLocales` switches
 * cleanly across PT-BR, English, Spanish, and System locales on API 28..35.
 */
class LauncherActivity : AppCompatActivity() {

    private lateinit var settingsRepo: SettingsRepository
    private val settingsWriteMutex = Mutex()
    private val selectedTabState = mutableIntStateOf(0)
    private val romStatusState = mutableStateOf(RomStatus())
    private val busyMessageState = mutableStateOf<String?>(null)
    private val pendingSnackbar = mutableStateOf<String?>(null)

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
        settingsRepo = SettingsRepository.getInstance(this)
        val initialSettings = runBlocking { settingsRepo.current() }
        if (savedInstanceState != null) {
            selectedTabState.intValue = savedInstanceState.getInt(KEY_SELECTED_TAB, 0).coerceIn(0, 4)
        }

        setContent {
            val settings by settingsRepo.settingsFlow.collectAsState(initial = initialSettings)
            val romStatus by romStatusState
            val busyMessage by busyMessageState
            val selectedTab by selectedTabState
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
                    }
                )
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
