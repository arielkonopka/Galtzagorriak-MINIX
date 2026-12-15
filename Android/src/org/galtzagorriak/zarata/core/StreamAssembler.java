package org.galtzagorriak.zarata.core;

import java.util.Arrays;
import java.util.BitSet;

/**
 * Rebuilds the log from STREAM notifications "offset u32 LE + bytes".
 * Frames may come late, twice or not at all; holes are tracked so the
 * caller can send CONTROL "03 offset" to resume from firstGap().
 */
public final class StreamAssembler {
    public static final long MAX_LOG = 16L * 1024 * 1024;
    private byte[] buf = new byte[4096];
    private final BitSet have = new BitSet();
    private int end;

    /** Adds one notification. False if the frame is malformed. */
    public boolean feed(byte[] frame) {
        if (frame.length < 4) return false;
        long off = Proto.u32(frame, 0);
        int n = frame.length - 4;
        if (off + n > MAX_LOG) return false;
        int o = (int) off;
        if (o + n > buf.length) buf = Arrays.copyOf(buf, Math.max(buf.length * 2, o + n));
        System.arraycopy(frame, 4, buf, o, n);
        have.set(o, o + n);
        if (o + n > end) end = o + n;
        return true;
    }

    /** The highest byte offset seen + 1. */
    public int size() { return end; }

    /** The offset of the first missing byte (size() if there is no hole). */
    public int firstGap() { return Math.min(have.nextClearBit(0), end); }

    public boolean complete() { return end > 0 && firstGap() == end; }

    public Zrs1 header() { return firstGap() >= Zrs1.HEADER ? Zrs1.parse(buf) : null; }

    /** The readings (dBm) from the start of the log up to the first hole. */
    public double[] readings() { return Zrs1.readings(buf, firstGap()); }

    /** The bytes up to the first hole, as a .zrs file. */
    public byte[] toFileBytes() { return Arrays.copyOf(buf, firstGap()); }
}
