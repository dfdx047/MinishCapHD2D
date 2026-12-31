// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc

import dev.picori.tmc.rom.RomImportOutcome
import dev.picori.tmc.rom.RomManager
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayOutputStream
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

class RomManagerTest {

    private fun fakeRomWithCode(code: String): ByteArray {
        val bytes = ByteArray(0x200)
        val ascii = code.toByteArray(Charsets.US_ASCII)
        System.arraycopy(ascii, 0, bytes, 0xAC, minOf(4, ascii.size))
        return bytes
    }

    @Test
    fun detectsEuropeanAndJapaneseRegionMismatch() {
        val eu = RomManager.validateUsaRomBytes(fakeRomWithCode("BZMP"))
        assertTrue(eu is RomImportOutcome.WrongRegion)
        assertEquals("BZMP", (eu as RomImportOutcome.WrongRegion).detectedCode)

        val jp = RomManager.validateUsaRomBytes(fakeRomWithCode("BZMJ"))
        assertTrue(jp is RomImportOutcome.WrongRegion)
        assertEquals("BZMJ", (jp as RomImportOutcome.WrongRegion).detectedCode)
    }

    @Test
    fun rejectsUnknownUsaRomWithWrongSha1() {
        val outcome = RomManager.validateUsaRomBytes(fakeRomWithCode("BZME"))
        assertTrue(outcome is RomImportOutcome.InvalidSha1)
        assertEquals(40, (outcome as RomImportOutcome.InvalidSha1).actualSha1.length)
    }

    @Test
    fun extractsGbaEntryFromZipArchive() {
        val payload = fakeRomWithCode("BZME")
        val zipBytes = ByteArrayOutputStream().use { bos ->
            ZipOutputStream(bos).use { zos ->
                zos.putNextEntry(ZipEntry("readme.txt"))
                zos.write("hello".toByteArray())
                zos.closeEntry()
                zos.putNextEntry(ZipEntry("MinishCap (USA).gba"))
                zos.write(payload)
                zos.closeEntry()
            }
            bos.toByteArray()
        }

        val extracted = RomManager.extractGbaPayload(zipBytes, "MinishCap.zip")
        assertArrayEquals(payload, extracted)
    }

    @Test
    fun returnsNullWhenZipHasNoGbaEntry() {
        val zipBytes = ByteArrayOutputStream().use { bos ->
            ZipOutputStream(bos).use { zos ->
                zos.putNextEntry(ZipEntry("notes.txt"))
                zos.write("no rom here".toByteArray())
                zos.closeEntry()
            }
            bos.toByteArray()
        }

        assertNull(RomManager.extractGbaPayload(zipBytes, "empty.zip"))
    }
}
