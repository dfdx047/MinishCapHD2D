// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc

import dev.picori.tmc.rom.PatchFailure
import dev.picori.tmc.rom.PatchFormat
import dev.picori.tmc.rom.RomPatcher
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test
import java.io.ByteArrayOutputStream

class RomPatcherTest {

    private fun writeVarint(out: ByteArrayOutputStream, value: Long) {
        var v = value
        while (true) {
            val x = (v and 0x7FL).toInt()
            v = v ushr 7
            if (v == 0L) {
                out.write(x or 0x80)
                break
            }
            out.write(x)
            v -= 1L
        }
    }

    private fun writeLeU32(out: ByteArrayOutputStream, value: Long) {
        out.write((value and 0xFFL).toInt())
        out.write(((value ushr 8) and 0xFFL).toInt())
        out.write(((value ushr 16) and 0xFFL).toInt())
        out.write(((value ushr 24) and 0xFFL).toInt())
    }

    private fun buildSimpleBps(source: ByteArray, target: ByteArray): ByteArray {
        val body = ByteArrayOutputStream()
        body.write("BPS1".toByteArray(Charsets.US_ASCII))
        writeVarint(body, source.size.toLong())
        writeVarint(body, target.size.toLong())
        writeVarint(body, 0L) // metadata size

        // Command 0 (SourceRead) for first 4 matching bytes, Command 1 (TargetRead) for rest
        val prefix = minOf(4, minOf(source.size, target.size))
        if (prefix > 0) {
            writeVarint(body, (((prefix - 1).toLong()) shl 2) or 0L)
        }
        val rem = target.size - prefix
        if (rem > 0) {
            writeVarint(body, (((rem - 1).toLong()) shl 2) or 1L)
            body.write(target, prefix, rem)
        }

        writeLeU32(body, RomPatcher.crc32(source))
        writeLeU32(body, RomPatcher.crc32(target))
        val withoutPatchCrc = body.toByteArray()
        val patchCrc = RomPatcher.crc32(withoutPatchCrc)
        writeLeU32(body, patchCrc)
        return body.toByteArray()
    }

    private fun buildSimpleUps(source: ByteArray, target: ByteArray): ByteArray {
        val body = ByteArrayOutputStream()
        body.write("UPS1".toByteArray(Charsets.US_ASCII))
        writeVarint(body, source.size.toLong())
        writeVarint(body, target.size.toLong())

        var pos = 0
        var lastDiffEnd = 0
        while (pos < target.size) {
            val s = if (pos < source.size) source[pos].toInt() and 0xFF else 0
            val t = target[pos].toInt() and 0xFF
            if (s != t) {
                writeVarint(body, (pos - lastDiffEnd).toLong())
                while (pos < target.size) {
                    val sb = if (pos < source.size) source[pos].toInt() and 0xFF else 0
                    val tb = target[pos].toInt() and 0xFF
                    val xor = sb xor tb
                    if (xor == 0) break
                    body.write(xor)
                    pos++
                }
                body.write(0)
                pos++
                lastDiffEnd = pos
            } else {
                pos++
            }
        }

        writeLeU32(body, RomPatcher.crc32(source))
        writeLeU32(body, RomPatcher.crc32(target))
        val withoutPatchCrc = body.toByteArray()
        writeLeU32(body, RomPatcher.crc32(withoutPatchCrc))
        return body.toByteArray()
    }

    @Test
    fun bpsPatchAppliesNonDestructivelyAndValidatesCrc32() {
        val source = "BZME_HYRULE_ORIGINAL_ENGLISH".toByteArray(Charsets.US_ASCII)
        val sourceCopy = source.copyOf()
        val expected = "BZME_HYRULE_TRADUZIDO_PT_BR_AÇÃÕ".toByteArray(Charsets.UTF_8)

        val bps = buildSimpleBps(source, expected)
        val result = RomPatcher.apply(source, bps)

        assertEquals(PatchFormat.BPS, result.format)
        assertArrayEquals(expected, result.outputBytes)
        assertEquals(RomPatcher.crc32(expected), result.outputCrc32)
        // Original ROM bytes must never be mutated
        assertArrayEquals(sourceCopy, source)
    }

    @Test
    fun bpsRejectsSourceCrcMismatch() {
        val source = "BZME_HYRULE_USA_VALID".toByteArray(Charsets.US_ASCII)
        val wrongSource = "BZMP_HYRULE_EU_WRONG!".toByteArray(Charsets.US_ASCII)
        val target = "BZME_HYRULE_PTBR_DONE".toByteArray(Charsets.US_ASCII)
        val bps = buildSimpleBps(source, target)

        try {
            RomPatcher.apply(wrongSource, bps)
            fail("Expected SourceCrcMismatch")
        } catch (e: PatchFailure.SourceCrcMismatch) {
            assertTrue(e.code == "SOURCE_CRC_MISMATCH")
        }
    }

    @Test
    fun ipsPatchSupportsLiteralRleAndExpansion() {
        val source = ByteArray(16) { it.toByte() }
        val sourceCopy = source.copyOf()

        val ips = ByteArrayOutputStream().apply {
            write("PATCH".toByteArray(Charsets.US_ASCII))
            // Literal hunk at offset 4, size 3 -> [0xAA, 0xBB, 0xCC]
            write(byteArrayOf(0x00, 0x00, 0x04, 0x00, 0x03, 0xAA.toByte(), 0xBB.toByte(), 0xCC.toByte()))
            // RLE hunk at offset 16 (expands ROM to 22 bytes), size 0, rleLen 6, byte 0x77
            write(byteArrayOf(0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x06, 0x77))
            write("EOF".toByteArray(Charsets.US_ASCII))
        }.toByteArray()

        val result = RomPatcher.apply(source, ips)
        assertEquals(PatchFormat.IPS, result.format)
        assertEquals(22, result.outputBytes.size)
        assertEquals(0xAA.toByte(), result.outputBytes[4])
        assertEquals(0xBB.toByte(), result.outputBytes[5])
        assertEquals(0xCC.toByte(), result.outputBytes[6])
        for (i in 16 until 22) {
            assertEquals(0x77.toByte(), result.outputBytes[i])
        }
        assertArrayEquals(sourceCopy, source)
    }

    @Test
    fun upsPatchAppliesXorDiffWithExpansionAndCrc32() {
        val source = "BZME_MINISH_CAP_USA_16MB".toByteArray(Charsets.US_ASCII)
        val expected = "BZME_MINISH_CAP_PTBR_EXPANDED_32MB!".toByteArray(Charsets.US_ASCII)
        val ups = buildSimpleUps(source, expected)

        val result = RomPatcher.apply(source, ups)
        assertEquals(PatchFormat.UPS, result.format)
        assertArrayEquals(expected, result.outputBytes)
        assertEquals(RomPatcher.crc32(expected), result.outputCrc32)
    }

    @Test
    fun rejectsUnsupportedMagicHeader() {
        try {
            RomPatcher.apply(ByteArray(16), "NOPE_BAD_HEADER".toByteArray(Charsets.US_ASCII))
            fail("Expected UnsupportedFormat")
        } catch (e: PatchFailure.UnsupportedFormat) {
            assertEquals("UNSUPPORTED_FORMAT", e.code)
        }
    }
}
