package org.galtzagorriak.zarata.core

import java.util.UUID

/** GATT layout of the Zarata service (see docs/PROTOCOL.md). */
object ZarataGatt {
    val SERVICE: UUID = UUID.fromString("ba01039a-98e4-40f2-af9f-2fe0b22d48fb")
    val STREAM: UUID = UUID.fromString("6357f401-a949-4adb-88bc-0b2a5b2e75d6")
    val CONTROL: UUID = UUID.fromString("2fbc51e5-85c6-46cf-969b-6206900a186d")
    val SHOW: UUID = UUID.fromString("807794ba-86b8-4ee7-930f-b1358a1f5a81")
    /** Standard Client Characteristic Configuration descriptor. */
    val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")
    const val WANTED_MTU = 247
    const val SCREEN_W = 128
    const val SCREEN_H = 64
    const val HINT_MAX = 20
}

/** CONTROL characteristic commands. */
object ZarataControl {
    fun start(freqHz: Long): ByteArray = byteArrayOf(0x01) + u32(freqHz)
    fun stop(): ByteArray = byteArrayOf(0x02)
    fun resume(offset: Long): ByteArray = byteArrayOf(0x03) + u32(offset)
}

/** SHOW characteristic payloads (write without response). */
object ZarataShow {
    const val CLEAR = 0x00
    const val POINTS = 0x01
    const val BITMAP = 0x02
    const val HINT = 0x03
    const val PRESENT = 0x04

    fun clear() = byteArrayOf(CLEAR.toByte())
    fun present() = byteArrayOf(PRESENT.toByte())

    /** Text for the hint line; non-ASCII is replaced by '?', cut to 20 characters. */
    fun hint(text: String): ByteArray {
        val b = text.take(ZarataGatt.HINT_MAX).map { if (it.code in 32..126) it.code.toByte() else '?'.code.toByte() }
        return byteArrayOf(HINT.toByte()) + b.toByteArray()
    }

    /** Point pairs, one write per [maxPerWrite] points. Coordinates outside 128x64 are dropped. */
    fun points(pts: List<Pair<Int, Int>>, maxPerWrite: Int = 100): List<ByteArray> =
        pts.filter { it.first in 0 until ZarataGatt.SCREEN_W && it.second in 0 until ZarataGatt.SCREEN_H }
            .chunked(maxPerWrite)
            .map { c ->
                val out = ByteArray(1 + 2 * c.size)
                out[0] = POINTS.toByte()
                c.forEachIndexed { i, p -> out[1 + 2 * i] = p.first.toByte(); out[2 + 2 * i] = p.second.toByte() }
                out
            }

    /**
     * A full 1024-byte page-layout bitmap (see [PageBitmap]) split into
     * `02 offset_u16_le bytes...` writes of at most [chunk] data bytes.
     * [chunk] must fit the negotiated MTU: MTU - 3 (ATT) - 3 (header).
     */
    fun bitmap(page: ByteArray, chunk: Int = 128): List<ByteArray> {
        require(page.size == PageBitmap.BYTES) { "bitmap must be ${PageBitmap.BYTES} bytes" }
        require(chunk in 1..241)
        return (0 until page.size step chunk).map { off ->
            val n = minOf(chunk, page.size - off)
            byteArrayOf(BITMAP.toByte(), (off and 0xFF).toByte(), (off shr 8).toByte()) + page.copyOfRange(off, off + n)
        }
    }

    /** Whole picture: clear, bitmap chunks, optional hint, present. */
    fun picture(page: ByteArray, hint: String? = null, chunk: Int = 128): List<ByteArray> =
        listOf(clear()) + bitmap(page, chunk) + listOfNotNull(hint?.let(::hint)) + listOf(present())
}

internal fun u32(v: Long): ByteArray =
    byteArrayOf(v.toByte(), (v shr 8).toByte(), (v shr 16).toByte(), (v shr 24).toByte())

internal fun readU32(b: ByteArray, off: Int): Long =
    (b[off].toLong() and 0xFF) or ((b[off + 1].toLong() and 0xFF) shl 8) or
        ((b[off + 2].toLong() and 0xFF) shl 16) or ((b[off + 3].toLong() and 0xFF) shl 24)

internal fun readU16(b: ByteArray, off: Int): Int =
    (b[off].toInt() and 0xFF) or ((b[off + 1].toInt() and 0xFF) shl 8)
