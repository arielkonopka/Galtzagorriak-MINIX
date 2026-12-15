package org.galtzagorriak.zarata.core;

import java.util.Arrays;

/** Time-delay embedding analysis. Plain doubles: there is no RAM limit here. */
public final class PhaseSpace {
    private PhaseSpace() {}

    /** Delay vectors: row i = (x[i], x[i+tau], ..., x[i+(m-1)tau]). */
    public static double[][] embed(double[] x, int m, int tau) {
        int n = x.length - (m - 1) * tau;
        if (n <= 0) return new double[0][];
        double[][] e = new double[n][m];
        for (int i = 0; i < n; i++) for (int k = 0; k < m; k++) e[i][k] = x[i + k * tau];
        return e;
    }

    static double mean(double[] x) {
        double s = 0;
        for (double v : x) s += v;
        return x.length == 0 ? 0 : s / x.length;
    }

    /** Rows (x(t + d0), x(t + d1), ...) for delays that need not be even; empty when the series is too short. */
    public static double[][] embed(double[] x, int[] delays) {
        int far = 0;
        for (int d : delays) far = Math.max(far, d);
        int n = Math.max(0, x.length - far);
        double[][] e = new double[n][delays.length];
        for (int t = 0; t < n; t++) for (int k = 0; k < delays.length; k++) e[t][k] = x[t + delays[k]];
        return e;
    }

    /** Autocorrelation for lags 0..maxLag. */
    public static double[] autocorrelation(double[] x, int maxLag) {
        double mean = mean(x), var0 = 0;
        double[] ac = new double[maxLag + 1];
        for (double v : x) var0 += (v - mean) * (v - mean);
        if (var0 == 0) { ac[0] = 1; return ac; }
        for (int lag = 0; lag <= maxLag; lag++) {
            double s = 0;
            for (int i = 0; i < x.length - lag; i++) s += (x[i] - mean) * (x[i + lag] - mean);
            ac[lag] = s / var0;
        }
        return ac;
    }

    /** Histogram mutual information I(x_t; x_{t+lag}) in nats, for lags 0..maxLag. */
    public static double[] mutualInformation(double[] x, int maxLag, int bins) {
        final double[] xs = x;
        double[] out = new double[maxLag + 1];
        double lo = Double.MAX_VALUE, hi = -Double.MAX_VALUE;
        for (double v : x) { lo = Math.min(lo, v); hi = Math.max(hi, v); }
        if (!(hi > lo)) return out;
        // Equal-probability bins: far less estimator noise than equal-width ones on peaky distributions.
        Integer[] order = new Integer[x.length];
        for (int i = 0; i < order.length; i++) order[i] = i;
        Arrays.sort(order, (a, b) -> Double.compare(xs[a], xs[b]));
        int[] q = new int[x.length];
        for (int rank = 0; rank < order.length; rank++)
            q[order[rank]] = Math.min(bins - 1, (int) ((long) rank * bins / x.length));
        for (int lag = 0; lag <= maxLag; lag++) {
            int n = x.length - lag;
            if (n < 2) continue;
            double[][] joint = new double[bins][bins];
            double[] pa = new double[bins], pb = new double[bins];
            for (int i = 0; i < n; i++) { joint[q[i]][q[i + lag]]++; pa[q[i]]++; pb[q[i + lag]]++; }
            double mi = 0;
            for (int a = 0; a < bins; a++) for (int b = 0; b < bins; b++) {
                double j = joint[a][b];
                if (j > 0) mi += (j / n) * Math.log(j * n / (pa[a] * pb[b]));
            }
            out[lag] = mi;
        }
        return out;
    }

    /** The first local minimum of the mutual information (Fraser and Swinney); else the lag of its global minimum. */
    public static int tauFromMutualInformation(double[] x, int maxLag) {
        double[] raw = mutualInformation(x, Math.min(maxLag, x.length / 4), 8);
        // 5-point smoothing, so that the estimator's ripple is not taken for a minimum
        double[] mi = new double[raw.length];
        for (int i = 0; i < raw.length; i++) {
            double s = 0;
            int c = 0;
            for (int k = i - 2; k <= i + 2; k++) if (k >= 0 && k < raw.length) { s += raw[k]; c++; }
            mi[i] = s / c;
        }
        for (int l = 1; l < mi.length - 1; l++) if (mi[l] < mi[l - 1] && mi[l] <= mi[l + 1]) return l;
        int best = 1;
        for (int l = 1; l < mi.length; l++) if (mi[l] < mi[best]) best = l;
        return best;
    }

    /** The first lag where the autocorrelation is below 1/e. */
    public static int tauFromAutocorrelation(double[] x, int maxLag) {
        double[] ac = autocorrelation(x, Math.min(maxLag, x.length / 4));
        for (int l = 1; l < ac.length; l++) if (ac[l] < 1 / Math.E) return l;
        return 1;
    }

    /**
     * The fraction of false nearest neighbours for the embedding dimension m
     * (Kennel et al.): a neighbour in m dimensions is false if the next
     * coordinate separates the pair by more than rtol times their distance,
     * or the pair is farther apart than atol * sigma. Brute force, O(n^2);
     * maxPoints subsamples a long log. NaN with too few points. A pair is never
     * taken as closer than the readings' resolution (whole dBm from the radio).
     */
    public static double fnnFraction(double[] x, int m, int tau, double rtol, double atol, int maxPoints) {
        double[][] e = embed(x, m + 1, tau);
        if (e.length < 10) return Double.NaN;
        int step = Math.max(1, e.length / maxPoints);
        double mean = mean(x), var = 0;
        for (double v : x) var += (v - mean) * (v - mean);
        double sigma = Math.max(Math.sqrt(var / x.length), 1e-12);
        double[] sorted = x.clone();
        Arrays.sort(sorted);
        double res = Double.MAX_VALUE;	// the readings' resolution: the smallest step between two values
        for (int i = 1; i < sorted.length; i++)
            if (sorted[i] > sorted[i - 1]) res = Math.min(res, sorted[i] - sorted[i - 1]);
        if (res == Double.MAX_VALUE) res = sigma;
        int falseN = 0, total = 0;
        for (int i = 0; i < e.length; i += step) {
            double best = Double.MAX_VALUE;
            int bj = -1;
            for (int j = 0; j < e.length; j += step) {
                if (Math.abs(i - j) <= tau) continue;	// Theiler window (and j == i)
                double d = 0;
                for (int k = 0; k < m; k++) { double t = e[i][k] - e[j][k]; d += t * t; }
                if (d < best) { best = d; bj = j; }
            }
            if (bj < 0) continue;
            double dm = Math.sqrt(best), extra = Math.abs(e[i][m] - e[bj][m]);
            total++;
            // Whole-dBm readings give many exact repeats: no pair counts as closer than one step of the readings.
            dm = Math.max(dm, res);
            if (extra / dm > rtol || Math.sqrt(dm * dm + extra * extra) / sigma > atol) falseN++;
        }
        return total == 0 ? Double.NaN : (double) falseN / total;
    }

    public static double fnnFraction(double[] x, int m, int tau) {
        return fnnFraction(x, m, tau, 15.0, 2.0, 2000);
    }

    /** The smallest dimension in 1..maxDim whose FNN fraction is below threshold; maxDim if none. */
    public static int dimensionFromFnn(double[] x, int tau, int maxDim, double threshold) {
        for (int m = 1; m <= maxDim; m++) {
            double f = fnnFraction(x, m, tau);
            if (!Double.isNaN(f) && f < threshold) return m;
        }
        return maxDim;
    }

    /** Every step-th row of e, at most about maxN rows. */
    static double[][] thin(double[][] e, int maxN) {
        int step = Math.max(1, e.length / maxN), n = (e.length + step - 1) / step;
        double[][] p = new double[n][];
        for (int i = 0; i < n; i++) p[i] = e[i * step];
        return p;
    }

    /** The binary recurrence matrix of the embedded series; eps = epsFraction * the largest coordinate range. */
    public static boolean[][] recurrence(double[] x, int m, int tau, double epsFraction, int maxN) {
        double[][] pts = thin(embed(x, m, tau), maxN);
        if (pts.length == 0) return new boolean[0][];
        double range = 0;
        for (int k = 0; k < m; k++) {
            double lo = Double.MAX_VALUE, hi = -Double.MAX_VALUE;
            for (double[] p : pts) { lo = Math.min(lo, p[k]); hi = Math.max(hi, p[k]); }
            range = Math.max(range, hi - lo);
        }
        double eps2 = epsFraction * range * epsFraction * range;
        boolean[][] r = new boolean[pts.length][pts.length];
        for (int i = 0; i < pts.length; i++) for (int j = 0; j < pts.length; j++) {
            double d = 0;
            for (int k = 0; k < m; k++) { double t = pts[i][k] - pts[j][k]; d += t * t; }
            r[i][j] = d <= eps2;
        }
        return r;
    }
}
