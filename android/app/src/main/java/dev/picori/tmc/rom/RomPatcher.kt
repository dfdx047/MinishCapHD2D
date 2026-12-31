// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 DFD (dfdx047)
// Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

package dev.picori.tmc.rom

import java.util.zip.CRC32

enum class PatchFormat {
    BPS, IPS, UPS
}

sealed class PatchFailure(val code: String, val detail: String = "") : Exception("$code: $detail") {
    class UnsupportedFormat(detail: String) : PatchFailure("UNSUPPORTED_FORMAT", detail)
    class CorruptedPatch(detail: String) : PatchFailure("CORRUPTED_PATCH", detail)
    class SourceCrcMismatch(expected: Long, actual: Long) :
        PatchFailure("SOURCE_CRC_MISMATCH", "expected=%08x actual=%08x".format(expected, actual))
    class TargetCrcMismatch(expected: Long, actual: Long) :
        PatchFailure("TARGET_CRC_MISMATCH", "expected=%08x actual=%08x".format(expected, actual))
    class OutputBoundsExceeded(detail: String) : PatchFailure("OUTPUT_BOUNDS_EXCEEDED", detail)
}

data class PatchResult(
    val format: PatchFormat,
    val outputBytes: ByteArray,
    val outputCrc32: Long
)

/**
 * Pure-Kotlin non-destructive ROM patcher supporting `.bps`, `.ips` (including RLE), and `.ups`.
 * Never mutates the input `sourceRom` byte array.
 */
object RomPatcher {
    private const val MAX_ROM_SIZE_BYTES = 32 * 1024 * 1024 // 32 MiB GBA ceiling

    fun detectFormat(patchBytes: ByteArray): PatchFormat? {
        if (patchBytes.size >= 4 &&
            patchBytes[0] == 'B'.code.toByte() &&
            patchBytes[1] == 'P'.code.toByte() &&
            patchBytes[2] == 'S'.code.toByte() &&
            patchBytes[3] == '1'.code.toByte()
        ) return PatchFormat.BPS

        if (patchBytes.size >= 5 &&
            patchBytes[0] == 'P'.code.toByte() &&
            patchBytes[1] == 'A'.code.toByte() &&
            patchBytes[2] == 'T'.code.toByte() &&
            patchBytes[3] == 'C'.code.toByte() &&
            patchBytes[4] == 'H'.code.toByte()
        ) return PatchFormat.IPS

        if (patchBytes.size >= 4 &&
            patchBytes[0] == 'U'.code.toByte() &&
            patchBytes[1] == 'P'.code.toByte() &&
            patchBytes[2] == 'S'.code.toByte() &&
            patchBytes[3] == '1'.code.toByte()
        ) return PatchFormat.UPS

        return null
    }

    fun apply(sourceRom: ByteArray, patchBytes: ByteArray): PatchResult {
        val format = detectFormat(patchBytes)
            ?: throw PatchFailure.UnsupportedFormat("Magic header is not BPS1, PATCH, or UPS1")
        return when (format) {
            PatchFormat.BPS -> applyBps(sourceRom, patchBytes)
            PatchFormat.IPS -> applyIps(sourceRom, patchBytes)
            PatchFormat.UPS -> applyUps(sourceRom, patchBytes)
        }
    }

    fun crc32(data: ByteArray, offset: Int = 0, length: Int = data.size - offset): Long {
        val crc = CRC32()
        crc.update(data, offset, length)
        return crc.value and 0xFFFFFFFFL
    }

    private fun readLeU32(bytes: ByteArray, offset: Int): Long {
        return ((bytes[offset].toLong() and 0xFFL)) or
            ((bytes[offset + 1].toLong() and 0xFFL) shl 8) or
            ((bytes[offset + 2].toLong() and 0xFFL) shl 16) or
            ((bytes[offset + 3].toLong() and 0xFFL) shl 24)
    }

    private class VarintReader(private val data: ByteArray, var pos: Int, private val limit: Int) {
        fun readByte(): Int {
            if (pos >= limit) throw PatchFailure.CorruptedPatch("Unexpected EOF at offset $pos")
            return data[pos++].toInt() and 0xFF
        }

        fun readVarint(): Long {
            var value = 0L
            var shift = 1L
            while (true) {
                val x = readByte()
                value += (x and 0x7F).toLong() * shift
                if ((x and 0x80) != 0) return value
                shift = shift shl 7
                value += shift
                if (shift <= 0L) throw PatchFailure.CorruptedPatch("Varint overflow")
            }
        }
    }

    private fun applyBps(source: ByteArray, patch: ByteArray): PatchResult {
        if (patch.size < 16) throw PatchFailure.CorruptedPatch("BPS patch too short (${patch.size} bytes)")
        val footerStart = patch.size - 12
        val expectedSourceCrc = readLeU32(patch, footerStart)
        val expectedTargetCrc = readLeU32(patch, footerStart + 4)
        val expectedPatchCrc = readLeU32(patch, footerStart + 8)

        val actualPatchCrc = crc32(patch, 0, patch.size - 4)
        if (actualPatchCrc != expectedPatchCrc) {
            throw PatchFailure.CorruptedPatch("BPS patch CRC mismatch")
        }
        val actualSourceCrc = crc32(source)
        if (actualSourceCrc != expectedSourceCrc) {
            throw PatchFailure.SourceCrcMismatch(expectedSourceCrc, actualSourceCrc)
        }

        val reader = VarintReader(patch, 4, footerStart)
        val sourceSize = reader.readVarint()
        val targetSize = reader.readVarint()
        val metadataSize = reader.readVarint()
        if (targetSize <= 0L || targetSize > MAX_ROM_SIZE_BYTES) {
            throw PatchFailure.OutputBoundsExceeded("BPS targetSize=$targetSize exceeds 32 MiB")
        }
        if (sourceSize != source.size.toLong()) {
            throw PatchFailure.SourceCrcMismatch(expectedSourceCrc, actualSourceCrc)
        }
        if (metadataSize < 0L || reader.pos + metadataSize > footerStart) {
            throw PatchFailure.CorruptedPatch("Invalid BPS metadata size")
        }
        reader.pos += metadataSize.toInt()

        val target = ByteArray(targetSize.toInt())
        var outputOffset = 0
        var sourceRelativeOffset = 0
        var targetRelativeOffset = 0

        while (reader.pos < footerStart) {
            val data = reader.readVarint()
            val command = (data and 3L).toInt()
            val length = ((data ushr 2) + 1L).toInt()
            if (length < 0 || outputOffset + length > target.size) {
                throw PatchFailure.OutputBoundsExceeded("BPS write overflow at $outputOffset len=$length")
            }
            when (command) {
                0 -> { // SourceRead
                    if (outputOffset + length > source.size) {
                        throw PatchFailure.OutputBoundsExceeded("BPS SourceRead past EOF")
                    }
                    System.arraycopy(source, outputOffset, target, outputOffset, length)
                    outputOffset += length
                }
                1 -> { // TargetRead
                    if (reader.pos + length > footerStart) {
                        throw PatchFailure.CorruptedPatch("BPS TargetRead past patch body")
                    }
                    System.arraycopy(patch, reader.pos, target, outputOffset, length)
                    reader.pos += length
                    outputOffset += length
                }
                2 -> { // SourceCopy
                    val rel = reader.readVarint()
                    val delta = (rel ushr 1).toInt()
                    sourceRelativeOffset += if ((rel and 1L) != 0L) -delta else delta
                    if (sourceRelativeOffset < 0 || sourceRelativeOffset + length > source.size) {
                        throw PatchFailure.OutputBoundsExceeded("BPS SourceCopy OOB $sourceRelativeOffset")
                    }
                    System.arraycopy(source, sourceRelativeOffset, target, outputOffset, length)
                    sourceRelativeOffset += length
                    outputOffset += length
                }
                3 -> { // TargetCopy (byte-by-byte for intentional overlapping RLE copies)
                    val rel = reader.readVarint()
                    val delta = (rel ushr 1).toInt()
                    targetRelativeOffset += if ((rel and 1L) != 0L) -delta else delta
                    if (targetRelativeOffset < 0 || targetRelativeOffset >= outputOffset) {
                        throw PatchFailure.OutputBoundsExceeded("BPS TargetCopy OOB $targetRelativeOffset")
                    }
                    for (i in 0 until length) {
                        target[outputOffset++] = target[targetRelativeOffset++]
                    }
                }
            }
        }

        val actualTargetCrc = crc32(target)
        if (actualTargetCrc != expectedTargetCrc) {
            throw PatchFailure.TargetCrcMismatch(expectedTargetCrc, actualTargetCrc)
        }
        return PatchResult(PatchFormat.BPS, target, actualTargetCrc)
    }

    private fun applyIps(source: ByteArray, patch: ByteArray): PatchResult {
        if (patch.size < 8) throw PatchFailure.CorruptedPatch("IPS patch too short")
        var out = source.copyOf()
        var pos = 5
        var sawEof = false

        while (pos + 3 <= patch.size) {
            val offset = ((patch[pos].toInt() and 0xFF) shl 16) or
                ((patch[pos + 1].toInt() and 0xFF) shl 8) or
                (patch[pos + 2].toInt() and 0xFF)
            pos += 3
            if (offset == 0x454F46) { // "EOF"
                sawEof = true
                if (pos + 3 == patch.size) {
                    val truncSize = ((patch[pos].toInt() and 0xFF) shl 16) or
                        ((patch[pos + 1].toInt() and 0xFF) shl 8) or
                        (patch[pos + 2].toInt() and 0xFF)
                    if (truncSize in 1..MAX_ROM_SIZE_BYTES && truncSize < out.size) {
                        out = out.copyOf(truncSize)
                    }
                }
                break
            }
            if (pos + 2 > patch.size) throw PatchFailure.CorruptedPatch("IPS truncated record size")
            val size = ((patch[pos].toInt() and 0xFF) shl 8) or (patch[pos + 1].toInt() and 0xFF)
            pos += 2

            if (size > 0) {
                if (pos + size > patch.size) throw PatchFailure.CorruptedPatch("IPS truncated record payload")
                val end = offset + size
                if (end > MAX_ROM_SIZE_BYTES) throw PatchFailure.OutputBoundsExceeded("IPS > 32 MiB")
                if (end > out.size) out = out.copyOf(end)
                System.arraycopy(patch, pos, out, offset, size)
                pos += size
            } else {
                // RLE hunk
                if (pos + 3 > patch.size) throw PatchFailure.CorruptedPatch("IPS truncated RLE hunk")
                val rleSize = ((patch[pos].toInt() and 0xFF) shl 8) or (patch[pos + 1].toInt() and 0xFF)
                val fill = patch[pos + 2]
                pos += 3
                val end = offset + rleSize
                if (end > MAX_ROM_SIZE_BYTES) throw PatchFailure.OutputBoundsExceeded("IPS RLE > 32 MiB")
                if (end > out.size) out = out.copyOf(end)
                out.fill(fill, offset, end)
            }
        }

        if (!sawEof) throw PatchFailure.CorruptedPatch("IPS missing EOF marker")
        return PatchResult(PatchFormat.IPS, out, crc32(out))
    }

    private fun applyUps(source: ByteArray, patch: ByteArray): PatchResult {
        if (patch.size < 18) throw PatchFailure.CorruptedPatch("UPS patch too short")
        val footerStart = patch.size - 12
        val expectedSourceCrc = readLeU32(patch, footerStart)
        val expectedTargetCrc = readLeU32(patch, footerStart + 4)
        val expectedPatchCrc = readLeU32(patch, footerStart + 8)

        val actualPatchCrc = crc32(patch, 0, patch.size - 4)
        if (actualPatchCrc != expectedPatchCrc) {
            throw PatchFailure.CorruptedPatch("UPS patch CRC mismatch")
        }
        val actualSourceCrc = crc32(source)
        if (actualSourceCrc != expectedSourceCrc) {
            throw PatchFailure.SourceCrcMismatch(expectedSourceCrc, actualSourceCrc)
        }

        val reader = VarintReader(patch, 4, footerStart)
        val sourceSize = reader.readVarint()
        val targetSize = reader.readVarint()
        if (sourceSize != source.size.toLong()) {
            throw PatchFailure.SourceCrcMismatch(expectedSourceCrc, actualSourceCrc)
        }
        if (targetSize <= 0L || targetSize > MAX_ROM_SIZE_BYTES) {
            throw PatchFailure.OutputBoundsExceeded("UPS targetSize=$targetSize exceeds 32 MiB")
        }

        val target = ByteArray(targetSize.toInt())
        System.arraycopy(source, 0, target, 0, minOf(source.size, target.size))

        var outPos = 0
        while (reader.pos < footerStart) {
            val skip = reader.readVarint().toInt()
            outPos += skip
            while (reader.pos < footerStart) {
                val b = reader.readByte()
                if (b == 0) {
                    outPos++
                    break
                }
                if (outPos < 0 || outPos >= target.size) {
                    throw PatchFailure.OutputBoundsExceeded("UPS XOR write OOB at $outPos")
                }
                target[outPos] = (target[outPos].toInt() xor b).toByte()
                outPos++
            }
        }

        val actualTargetCrc = crc32(target)
        if (actualTargetCrc != expectedTargetCrc) {
            throw PatchFailure.TargetCrcMismatch(expectedTargetCrc, actualTargetCrc)
        }
        return PatchResult(PatchFormat.UPS, target, actualTargetCrc)
    }
}
