package org.galtzagorriak.zarata.core;

/**
 * The frequencies the Flipper's radio (CC1101) can listen on: three
 * ranges with gaps between them. A chooser works on a line where the
 * ranges lie side by side, each as wide as its share of the spectrum, with
 * a narrow gap between two; this class maps that line to frequencies, so
 * that nothing outside the ranges can be chosen.
 */
public final class Bands {
    private Bands() { }

    /** From, to in Hz; as the Flipper's sp_in_band() has them. */
    public static final long[][] RANGES = {
        { 300_000_000L, 348_000_000L }, { 387_000_000L, 464_000_000L }, { 779_000_000L, 928_000_000L } };
    /** A gap's width on the line, as a share of it. */
    public static final double GAP = 0.04;
    /** The chooser's grid. */
    public static final long STEP = 5_000;

    private static long total() {
        long t = 0;
        for (long[] r : RANGES) t += r[1] - r[0];
        return t;
    }

    /** Where range i starts on the line (0..1). */
    public static double start(int i) {
        double x = 0, scale = (1 - GAP * (RANGES.length - 1)) / total();
        for (int k = 0; k < i; k++) x += (RANGES[k][1] - RANGES[k][0]) * scale + GAP;
        return x;
    }

    /** Where range i ends on the line. */
    public static double end(int i) {
        return start(i) + (RANGES[i][1] - RANGES[i][0]) * (1 - GAP * (RANGES.length - 1)) / total();
    }

    public static boolean allowed(long hz) {
        for (long[] r : RANGES) if (hz >= r[0] && hz <= r[1]) return true;
        return false;
    }

    /** hz itself if the radio can listen there, else the nearest edge of a range. */
    public static long nearest(long hz) {
        long best = RANGES[0][0];
        for (long[] r : RANGES) {
            long c = Math.max(r[0], Math.min(r[1], hz));
            if (Math.abs(c - hz) < Math.abs(best - hz)) best = c;
        }
        return best;
    }

    /** The frequency at a place on the line (any number: it is taken into 0..1); a gap gives the nearer edge. */
    public static long at(double x) {
        x = Math.max(0, Math.min(1, x));
        for (int i = 0; i < RANGES.length; i++) {
            double a = start(i), b = end(i);
            if (x <= b || i == RANGES.length - 1) {
                if (i > 0 && x < a && a - x > x - end(i - 1)) return RANGES[i - 1][1];
                double f = Math.max(0, Math.min(1, (x - a) / (b - a)));
                long hz = RANGES[i][0] + Math.round(f * (RANGES[i][1] - RANGES[i][0]) / STEP) * STEP;
                return Math.max(RANGES[i][0], Math.min(RANGES[i][1], hz));
            }
        }
        return RANGES[0][0];
    }

    /** The place on the line of a frequency (of the nearest allowed one, if it is not). */
    public static double place(long hz) {
        hz = nearest(hz);
        for (int i = 0; i < RANGES.length; i++)
            if (hz >= RANGES[i][0] && hz <= RANGES[i][1])
                return start(i) + (end(i) - start(i)) * (hz - RANGES[i][0]) / (double) (RANGES[i][1] - RANGES[i][0]);
        return 0;
    }

    /** hz moved by delta; a move into a gap lands on the edge before it, a move from an edge jumps the gap. */
    public static long step(long hz, long delta) {
        hz = nearest(hz);
        long to = hz + delta;
        if (allowed(to)) return to;
        for (int i = 0; i < RANGES.length; i++) {
            if (hz < RANGES[i][0] || hz > RANGES[i][1]) continue;
            if (delta > 0) return hz < RANGES[i][1] ? RANGES[i][1] : i + 1 < RANGES.length ? RANGES[i + 1][0] : hz;
            return hz > RANGES[i][0] ? RANGES[i][0] : i > 0 ? RANGES[i - 1][1] : hz;
        }
        return hz;
    }

    /** "433.920" */
    public static String mhz(long hz) {
        return String.format(java.util.Locale.ROOT, "%d.%03d", hz / 1_000_000, hz / 1000 % 1000);
    }
}
