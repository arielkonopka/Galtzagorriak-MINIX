package org.galtzagorriak.zarata.core;

/** Everything the app shows about one log, worked out once (off the main thread). */
public final class Analysis {
    public static final int MAX_DIM = 6, MAX_LAG = 100, ORBIT_POINTS = 4000, RECURRENCE_N = 400;
    public static final double FNN_THRESHOLD = 0.1;

    /** The readings, dBm. */
    public final double[] x;
    /** True: the delay is the first minimum of the mutual information; false: where the autocorrelation falls below 1/e. */
    public final boolean byMi;
    /** Mutual information (nats) or autocorrelation, for lags 0..n. */
    public final double[] delayCurve;
    public final int tau, dim;
    /** The fraction of false nearest neighbours for dimension 1..MAX_DIM (index m - 1); NaN where it cannot be told. */
    public final double[] fnn;
    /** The delay portrait: rows (x(t), x(t + tau)), thinned to about ORBIT_POINTS. */
    public final double[][] orbit;
    /** The recurrence matrix of the series embedded in max(2, dim) dimensions, about RECURRENCE_N square. */
    public final boolean[][] recurrence;
    public final double min, max;
    /** The Lyapunov exponent and the correlation dimension, in max(2, dim) + 1 dimensions; null for a short series. */
    public final Chaos chaos;
    /** The PECUZAL embedding, with the delay above as its Theiler window; null for a short series. */
    public final Pecuzal pecuzal;
    /** Moments, histogram and tests of the readings. */
    public final Stats stats;

    private Analysis(double[] x, boolean byMi) {
        this.x = x;
        this.byMi = byMi;
        int lags = Math.min(MAX_LAG, x.length / 4);
        delayCurve = byMi ? PhaseSpace.mutualInformation(x, lags, 8) : PhaseSpace.autocorrelation(x, lags);
        tau = byMi ? PhaseSpace.tauFromMutualInformation(x, MAX_LAG) : PhaseSpace.tauFromAutocorrelation(x, MAX_LAG);
        fnn = new double[MAX_DIM];
        int d = MAX_DIM;
        for (int m = 1; m <= MAX_DIM; m++) fnn[m - 1] = PhaseSpace.fnnFraction(x, m, tau);
        // the smallest dimension below the threshold; MAX_DIM if none is
        for (int m = MAX_DIM; m >= 1; m--)
            if (!Double.isNaN(fnn[m - 1]) && fnn[m - 1] < FNN_THRESHOLD) d = m;
        dim = d;
        orbit = PhaseSpace.thin(PhaseSpace.embed(x, 2, tau), ORBIT_POINTS);
        recurrence = PhaseSpace.recurrence(x, Math.max(2, dim), tau, 0.1, RECURRENCE_N);
        double lo = Double.MAX_VALUE, hi = -Double.MAX_VALUE;
        for (double v : x) { lo = Math.min(lo, v); hi = Math.max(hi, v); }
        min = lo;
        max = hi;
        chaos = Chaos.run(x, Math.max(2, dim) + 1, tau);
        stats = Stats.run(x);
        pecuzal = Pecuzal.run(x, Math.min(MAX_LAG, x.length / 8), tau, 400, Pecuzal.NOISY);
    }

    /** The analysis of x, or null with fewer than minReadings. */
    public static Analysis run(double[] x, boolean byMi, int minReadings) {
        return x.length < Math.max(minReadings, 8) ? null : new Analysis(x, byMi);
    }

    /**
     * Round axis ticks: at most about want values from the first multiple of
     * a 1, 2 or 5 step at or above lo up to hi.
     */
    public static double[] ticks(double lo, double hi, int want) {
        if (!(hi > lo) || want < 1) return new double[] { lo };
        double raw = (hi - lo) / want, mag = Math.pow(10, Math.floor(Math.log10(raw))), f = raw / mag;
        double step = (f <= 1 ? 1 : f <= 2 ? 2 : f <= 5 ? 5 : 10) * mag;
        double first = Math.ceil(lo / step - 1e-9) * step;
        int n = (int) Math.floor((hi - first) / step + 1e-9) + 1;
        double[] t = new double[Math.max(n, 0)];
        for (int i = 0; i < t.length; i++) t[i] = first + i * step;
        return t;
    }

    /** A tick value without a trailing ".0" and without float noise. */
    public static String label(double v) {
        double r = Math.rint(v);
        if (Math.abs(v - r) < 1e-9) return String.valueOf((long) r);
        String s = String.format(java.util.Locale.ROOT, "%.3f", v);
        return s.replaceAll("0+$", "").replaceAll("\\.$", "");
    }
}
