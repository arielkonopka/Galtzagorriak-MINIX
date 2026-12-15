package org.galtzagorriak.zarata.core;

/**
 * ZRS1 log: a 16-byte little-endian header, then one signed dBm byte per
 * reading (-128 = no reading). Header: "ZRS1", freq_hz u32 at 4, interval_ms
 * u16 at 8 (mean time between readings, 0 = unknown; always 0 in a live
 * stream), flags u16 at 10 (0), start u32 at 12 (UTC unix seconds, 0 = clock
 * not set).
 */
public final class Zrs1 {
    public static final int HEADER = 16;
    public final long freqHz, startUnix;
    public final int intervalMs, flags;

    private Zrs1(long freqHz, int intervalMs, int flags, long startUnix) {
        this.freqHz = freqHz; this.intervalMs = intervalMs; this.flags = flags; this.startUnix = startUnix;
    }

    /** The header of a log, or null if b does not start with one. */
    public static Zrs1 parse(byte[] b) {
        if (b.length < HEADER || b[0] != 'Z' || b[1] != 'R' || b[2] != 'S' || b[3] != '1') return null;
        return new Zrs1(Proto.u32(b, 4), Proto.u16(b, 8), Proto.u16(b, 10), Proto.u32(b, 12));
    }

    /**
     * The readings (dBm) of the first len bytes of a log. A "no reading"
     * byte takes the value before it (the first valid one at the start);
     * a log with no valid reading gives an empty array.
     */
    public static double[] readings(byte[] log, int len) {
        int n = len - HEADER, first = -1;
        if (n <= 0) return new double[0];
        for (int i = 0; i < n && first < 0; i++) if (log[HEADER + i] != -128) first = i;
        if (first < 0) return new double[0];
        double[] a = new double[n];
        double last = log[HEADER + first];
        for (int i = 0; i < n; i++) {
            byte v = log[HEADER + i];
            if (v != -128) last = v;
            a[i] = last;
        }
        return a;
    }
}
