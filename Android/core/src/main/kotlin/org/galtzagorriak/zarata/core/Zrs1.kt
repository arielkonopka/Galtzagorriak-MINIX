package org.galtzagorriak.zarata.core

/**
 * ZRS1 log: 16-byte little-endian header, then one signed dBm byte per reading
 * (-128 = no reading). Header: "ZRS1", freq_hz u32 @4, interval_ms u16 @8
 * (mean time between readings, 0 = unknown; always 0 in a live stream),
 * flags u16 @10 (0), start u32 @12 (UTC unix seconds, 0 = clock not set).
 */
data class Zrs1Header(val freqHz: Long, val intervalMs: Int, val flags: Int, val startUnix: Long) {
    companion object {
        const val SIZE = 16
        val MAGIC = byteArrayOf('Z'.code.toByte(), 'R'.code.toByte(), 'S'.code.toByte(), '1'.code.toByte())
        fun parse(b: ByteArray): Zrs1Header? {
            if (b.size < SIZE) return null
            for (i in 0 until 4) if (b[i] != MAGIC[i]) return null
            return Zrs1Header(readU32(b, 4), readU16(b, 8), readU16(b, 10), readU32(b, 12))
        }
    }
}

/**
 * Rebuilds the log from STREAM notifications `offset u32 LE + bytes`.
 * Frames may arrive late, twice or not at all; holes are tracked so the
 * caller can issue CONTROL `03 offset` to resume from [firstGap].
 */
class StreamAssembler {
    private var buf = ByteArray(4096)
    private val have = java.util.BitSet()
    private var end = 0

    /** Adds one notification. Returns false if the frame is malformed. */
    fun feed(frame: ByteArray): Boolean {
        if (frame.size < 4) return false
        val off = readU32(frame, 0)
        val n = frame.size - 4
        if (off > MAX_LOG || off + n > MAX_LOG) return false
        val o = off.toInt()
        if (o + n > buf.size) buf = buf.copyOf(maxOf(buf.size * 2, o + n))
        System.arraycopy(frame, 4, buf, o, n)
        have.set(o, o + n)
        if (o + n > end) end = o + n
        return true
    }

    /** Highest byte offset seen + 1. */
    val size: Int get() = end

    /** Offset of the first missing byte (== [size] if the log is gap-free). */
    val firstGap: Int get() = have.nextClearBit(0).coerceAtMost(end)

    val complete: Boolean get() = end > 0 && firstGap == end

    val header: Zrs1Header? get() = if (have.get(0, Zrs1Header.SIZE).cardinality() == Zrs1Header.SIZE && end >= Zrs1Header.SIZE)
        Zrs1Header.parse(buf) else null

    /** Contiguous readings (dBm) from the start of the log up to the first gap. */
    fun readings(): DoubleArray {
        val upto = firstGap
        if (upto <= Zrs1Header.SIZE) return DoubleArray(0)
        return fillMissing(DoubleArray(upto - Zrs1Header.SIZE) {
            val v = buf[Zrs1Header.SIZE + it].toInt()
            if (v == -128) Double.NaN else v.toDouble()
        })
    }

    /** Replaces -128 "no reading" gaps (NaN) by the previous valid value (or the next one at the start). */
    private fun fillMissing(a: DoubleArray): DoubleArray {
        var last = a.firstOrNull { !it.isNaN() } ?: return DoubleArray(0)
        for (i in a.indices) if (a[i].isNaN()) a[i] = last else last = a[i]
        return a
    }

    /** The assembled bytes up to the first gap, as a .zrs file. */
    fun toFileBytes(): ByteArray = buf.copyOf(firstGap)

    companion object { const val MAX_LOG = 16L * 1024 * 1024 }
}
