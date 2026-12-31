// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.rom

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.InputStream
import java.security.MessageDigest
import java.util.zip.ZipInputStream

data class RomStatus(
    val hasValidUsaRom: Boolean = false,
    val baseRomPath: String = "",
    val baseRomSha1: String = "",
    val hasPatchedRom: Boolean = false,
    val patchedRomPath: String = "",
    val patchName: String = "",
    val patchFormat: String = "",
    val hasSramSave: Boolean = false,
    val sramBytes: Long = 0L
)

sealed class RomImportOutcome {
    data class Success(val sha1: String, val sizeBytes: Long) : RomImportOutcome()
    data class WrongRegion(val detectedCode: String, val actualSha1: String) : RomImportOutcome()
    data class InvalidSha1(val actualSha1: String) : RomImportOutcome()
    data class NoGbaInZip(val fileName: String) : RomImportOutcome()
    data class IoError(val message: String) : RomImportOutcome()
}

sealed class PatchApplyOutcome {
    data class Success(val format: PatchFormat, val patchName: String, val crc32Hex: String) : PatchApplyOutcome()
    data object MissingBaseRom : PatchApplyOutcome()
    data class Failure(val failure: PatchFailure) : PatchApplyOutcome()
    data class IoError(val message: String) : PatchApplyOutcome()
}

/**
 * Manages the user-supplied USA GBA ROM (`baserom_usa.gba`), optional non-destructive
 * PT-BR patched ROM (`active_patched.gba`), and EEPROM `.sav` backup/restore.
 */
object RomManager {
    const val EXPECTED_USA_SHA1 = "b4bd50e4131b027c334547b4524e2dbbd4227130"
    const val GAME_CODE_USA = "BZME"
    const val GAME_CODE_EU = "BZMP"
    const val GAME_CODE_JP = "BZMJ"
    private const val MAX_IMPORT_BYTES = 32 * 1024 * 1024 // 32 MiB

    fun romDir(context: Context): File = File(context.filesDir, "rom").apply { mkdirs() }
    fun baseRomFile(context: Context): File = File(romDir(context), "baserom_usa.gba")
    fun patchedRomFile(context: Context): File = File(romDir(context), "active_patched.gba")
    fun patchMetaFile(context: Context): File = File(romDir(context), "patch_meta.txt")

    fun sramFile(context: Context): File {
        val candidates = listOf(
            File(context.filesDir, "tmc.sav"),
            File(context.filesDir, "save.sav"),
            File(context.filesDir, "saves/tmc.sav")
        )
        return candidates.firstOrNull { it.exists() && it.length() > 0L } ?: candidates.first()
    }

    fun sha1Hex(bytes: ByteArray): String {
        val digest = MessageDigest.getInstance("SHA-1").digest(bytes)
        val sb = StringBuilder(digest.size * 2)
        for (b in digest) {
            sb.append(String.format("%02x", b.toInt() and 0xFF))
        }
        return sb.toString()
    }

    fun readGbaGameCode(bytes: ByteArray): String {
        if (bytes.size < 0xB0) return ""
        return String(bytes, 0xAC, 4, Charsets.US_ASCII)
    }

    /**
     * Extracts a `.gba` payload from a raw `.gba` or `.zip` stream (pure JVM, testable).
     */
    fun extractGbaPayload(rawBytes: ByteArray, fileName: String): ByteArray? {
        val isZip = rawBytes.size >= 4 &&
            rawBytes[0] == 0x50.toByte() && rawBytes[1] == 0x4B.toByte() &&
            rawBytes[2] == 0x03.toByte() && rawBytes[3] == 0x04.toByte()
        if (!isZip && !fileName.lowercase().endsWith(".zip")) {
            return rawBytes
        }
        ZipInputStream(rawBytes.inputStream()).use { zis ->
            while (true) {
                val entry = zis.nextEntry ?: break
                if (!entry.isDirectory && entry.name.lowercase().endsWith(".gba")) {
                    val out = ByteArrayOutputStream()
                    val buf = ByteArray(16 * 1024)
                    var total = 0
                    while (true) {
                        val n = zis.read(buf)
                        if (n <= 0) break
                        total += n
                        if (total > MAX_IMPORT_BYTES) return null
                        out.write(buf, 0, n)
                    }
                    return out.toByteArray()
                }
            }
        }
        return null
    }

    fun validateUsaRomBytes(gbaBytes: ByteArray): RomImportOutcome {
        val sha1 = sha1Hex(gbaBytes)
        if (sha1.equals(EXPECTED_USA_SHA1, ignoreCase = true)) {
            return RomImportOutcome.Success(sha1, gbaBytes.size.toLong())
        }
        val code = readGbaGameCode(gbaBytes)
        if (code == GAME_CODE_EU || code == GAME_CODE_JP) {
            return RomImportOutcome.WrongRegion(code, sha1)
        }
        return RomImportOutcome.InvalidSha1(sha1)
    }

    suspend fun inspectStatus(context: Context): RomStatus = withContext(Dispatchers.IO) {
        val base = baseRomFile(context)
        val patched = patchedRomFile(context)
        val meta = patchMetaFile(context)
        val sram = sramFile(context)

        val baseValid = base.exists() && base.length() in (8 * 1024 * 1024L)..(MAX_IMPORT_BYTES.toLong())
        val baseSha1 = if (baseValid) sha1Hex(base.readBytes()) else ""
        val usaMatch = baseValid && baseSha1.equals(EXPECTED_USA_SHA1, ignoreCase = true)

        var patchName = ""
        var patchFormat = ""
        if (patched.exists() && patched.length() > 0L && meta.exists()) {
            val lines = meta.readLines()
            patchName = lines.getOrNull(0).orEmpty()
            patchFormat = lines.getOrNull(1).orEmpty()
        }

        RomStatus(
            hasValidUsaRom = usaMatch,
            baseRomPath = if (usaMatch) base.absolutePath else "",
            baseRomSha1 = baseSha1,
            hasPatchedRom = patched.exists() && patched.length() > 0L,
            patchedRomPath = if (patched.exists()) patched.absolutePath else "",
            patchName = patchName,
            patchFormat = patchFormat,
            hasSramSave = sram.exists() && sram.length() > 0L,
            sramBytes = if (sram.exists()) sram.length() else 0L
        )
    }

    suspend fun importRomFromUri(context: Context, uri: Uri): RomImportOutcome = withContext(Dispatchers.IO) {
        try {
            val fileName = queryDisplayName(context, uri)
            val raw = readStreamBounded(context.contentResolver.openInputStream(uri))
                ?: return@withContext RomImportOutcome.IoError("Cannot open selected ROM file")
            val gbaBytes = extractGbaPayload(raw, fileName)
                ?: return@withContext RomImportOutcome.NoGbaInZip(fileName)

            val outcome = validateUsaRomBytes(gbaBytes)
            if (outcome is RomImportOutcome.Success) {
                val target = baseRomFile(context)
                val tmp = File(target.parentFile, "baserom_usa.gba.tmp")
                tmp.writeBytes(gbaBytes)
                if (!tmp.renameTo(target)) {
                    target.writeBytes(gbaBytes)
                    tmp.delete()
                }
            }
            outcome
        } catch (t: Throwable) {
            RomImportOutcome.IoError(t.message ?: "ROM import error")
        }
    }

    suspend fun applyPatchFromUri(context: Context, uri: Uri): PatchApplyOutcome = withContext(Dispatchers.IO) {
        val base = baseRomFile(context)
        if (!base.exists()) return@withContext PatchApplyOutcome.MissingBaseRom
        try {
            val patchName = queryDisplayName(context, uri)
            val patchBytes = readStreamBounded(context.contentResolver.openInputStream(uri))
                ?: return@withContext PatchApplyOutcome.IoError("Cannot open selected patch file")
            val sourceBytes = base.readBytes()
            val result = RomPatcher.apply(sourceBytes, patchBytes)

            val outFile = patchedRomFile(context)
            val tmp = File(outFile.parentFile, "active_patched.gba.tmp")
            tmp.writeBytes(result.outputBytes)
            if (!tmp.renameTo(outFile)) {
                outFile.writeBytes(result.outputBytes)
                tmp.delete()
            }
            patchMetaFile(context).writeText("$patchName\n${result.format.name}\n${"%08x".format(result.outputCrc32)}\n")
            PatchApplyOutcome.Success(result.format, patchName, "%08x".format(result.outputCrc32))
        } catch (pf: PatchFailure) {
            PatchApplyOutcome.Failure(pf)
        } catch (t: Throwable) {
            PatchApplyOutcome.IoError(t.message ?: "Patch error")
        }
    }

    suspend fun removePatch(context: Context) = withContext(Dispatchers.IO) {
        patchedRomFile(context).delete()
        patchMetaFile(context).delete()
    }

    suspend fun exportSramToUri(context: Context, destUri: Uri): Boolean = withContext(Dispatchers.IO) {
        val sram = sramFile(context)
        if (!sram.exists()) return@withContext false
        try {
            context.contentResolver.openOutputStream(destUri)?.use { out ->
                out.write(sram.readBytes())
                out.flush()
            } ?: return@withContext false
            true
        } catch (_: Throwable) {
            false
        }
    }

    suspend fun importSramFromUri(context: Context, srcUri: Uri): Boolean = withContext(Dispatchers.IO) {
        try {
            val bytes = readStreamBounded(context.contentResolver.openInputStream(srcUri), 256 * 1024)
                ?: return@withContext false
            if (bytes.isEmpty()) return@withContext false
            val target = File(context.filesDir, "tmc.sav")
            target.writeBytes(bytes)
            true
        } catch (_: Throwable) {
            false
        }
    }

    private fun readStreamBounded(stream: InputStream?, maxBytes: Int = MAX_IMPORT_BYTES): ByteArray? {
        if (stream == null) return null
        return stream.use { input ->
            val out = ByteArrayOutputStream()
            val buf = ByteArray(16 * 1024)
            var total = 0
            while (true) {
                val n = input.read(buf)
                if (n <= 0) break
                total += n
                if (total > maxBytes) return null
                out.write(buf, 0, n)
            }
            out.toByteArray()
        }
    }

    private fun queryDisplayName(context: Context, uri: Uri): String {
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) {
                val idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                if (idx >= 0) return c.getString(idx) ?: "file"
            }
        }
        return uri.lastPathSegment ?: "file"
    }
}
