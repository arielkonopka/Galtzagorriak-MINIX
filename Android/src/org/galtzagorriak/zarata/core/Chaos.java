package org.galtzagorriak.zarata.core;

/**
 * Two numbers of a delay-embedded series, each with the curve it was read
 * from so that a chart can show whether the fit means anything:
 *
 * the largest Lyapunov exponent (Rosenstein, Collins and De Luca 1993): the
 * mean log distance between a point's orbit and its nearest neighbour's,
 * k steps later; its early slope is the exponent, per reading;
 *
 * the correlation dimension D2 (Grassberger and Procaccia 1983): the slope
 * of log C(r) against log r, C(r) being the share of point pairs closer
 * than r. D2 is a lower bound of the Hausdorff dimension, which cannot be
 * measured from data itself.
 */
public final class Chaos {
    public static final int MAX_POINTS = 1500, MAX_STEPS = 300, BINS = 32;

    /** Mean ln distance after k = 0, 1, ... readings (up to MAX_STEPS, a tenth of the series at most); NaN where no pair could be followed. */
    public final double[] divergence;
    /** The fit of divergence over k = fitFrom..fitTo: lyapunov is its slope per reading (NaN: no fit). */
    public final double lyapunov, lyapunovOffset;
    public final int fitFrom, fitTo;
    /** ln r and ln C(r) of the correlation sum, where C(r) > 0. */
    public final double[] logR, logC;
    /** The slope of logC over indices dimFrom..dimTo (NaN: no range to fit). */
    public final double dimension, dimensionOffset;
    public final int dimFrom, dimTo;
    /** The embedding these were worked out in. */
    public final int m, tau;

    private Chaos(double[] x, int m, int tau) {
        this.m = m;
        this.tau = tau;
        double[][] e = PhaseSpace.embed(x, m, tau);
        int n = e.length, theiler = Math.max(m * tau, 10);
        final int STEPS = Math.max(8, Math.min(MAX_STEPS, n / 10));

        // --- Rosenstein ---
        double[] sum = new double[STEPS + 1];
        int[] cnt = new int[STEPS + 1];
        int usable = n - STEPS, step = Math.max(1, usable / MAX_POINTS);
        for (int i = 0; i < usable; i += step) {
            double best = Double.MAX_VALUE;
            int bj = -1;
            for (int j = 0; j < usable; j++) {
                if (Math.abs(i - j) <= theiler) continue;
                double d = dist2(e[i], e[j], m);
                if (d < best) { best = d; bj = j; }
            }
            if (bj < 0) continue;
            for (int k = 0; k <= STEPS; k++) {
                double d = dist2(e[i + k], e[bj + k], m);
                if (d > 0) { sum[k] += 0.5 * Math.log(d); cnt[k]++; }
            }
        }
        divergence = new double[STEPS + 1];
        for (int k = 0; k <= STEPS; k++) divergence[k] = cnt[k] > 0 ? sum[k] / cnt[k] : Double.NaN;
        // The rise from the start to the plateau: the fit takes its 20 % to 70 % stretch, which
        // leaves out the first steps (the pair still turns into the stretching direction).
        double base = divergence[0], top = base;
        for (int k = 0; k <= STEPS; k++) if (divergence[k] > top) top = divergence[k];
        int from = 0, to;
        while (from < STEPS - 4 && !(divergence[from] >= base + 0.2 * (top - base))) from++;
        to = from;
        while (to < STEPS && !(divergence[to] >= base + 0.7 * (top - base))) to++;
        fitFrom = from;
        fitTo = Math.max(to, from + 4);
        double[] f = usable > 20 ? fit(null, divergence, fitFrom, fitTo) : null;
        lyapunov = f == null ? Double.NaN : f[0];
        lyapunovOffset = f == null ? Double.NaN : f[1];

        // --- Grassberger and Procaccia ---
        double[][] p = PhaseSpace.thin(e, MAX_POINTS);
        int ps = Math.max(1, n / MAX_POINTS), w = Math.max(1, theiler / ps);
        double res = resolution(x), far = 0;
        for (int i = 0; i < p.length; i++)
            for (int j = i + w + 1; j < p.length; j++) far = Math.max(far, dist2(p[i], p[j], m));
        far = Math.sqrt(far);
        double lo = Math.log(res), hi = Math.log(Math.max(far, res * 2));
        long[] hist = new long[BINS];
        long pairs = 0;
        for (int i = 0; i < p.length; i++)
            for (int j = i + w + 1; j < p.length; j++) {
                double d = Math.sqrt(dist2(p[i], p[j], m));
                int b = d <= res ? 0 : Math.min(BINS - 1, (int) Math.ceil((Math.log(d) - lo) / (hi - lo) * (BINS - 1)));
                hist[b]++;
                pairs++;
            }
        double[] lr = new double[BINS], lc = new double[BINS];
        int k = 0;
        long acc = 0;
        for (int b = 0; b < BINS; b++) {
            acc += hist[b];
            if (acc == 0 || pairs == 0) continue;
            lr[k] = lo + (hi - lo) * b / (BINS - 1);
            lc[k++] = Math.log((double) acc / pairs);
        }
        logR = java.util.Arrays.copyOf(lr, k);
        logC = java.util.Arrays.copyOf(lc, k);
        // The scaling range: above twice the readings' resolution, at least 100 pairs, at most
        // 10 % of all.  In it, the 5 points with the steadiest slope; of several steady
        // stretches the one at the largest r, where the shape counts and not the noise.
        int lowest = 0, last = k - 1, bestAt = -1;
        double minC = pairs > 0 ? Math.log(100.0 / pairs) : 0, bestSpread = Double.MAX_VALUE;
        while (lowest < k && (logR[lowest] < Math.log(2 * res) || logC[lowest] < minC)) lowest++;
        while (last > lowest && logC[last] > Math.log(0.1)) last--;
        for (int at = last - 4; at >= lowest; at--) {
            double smin = Double.MAX_VALUE, smax = -Double.MAX_VALUE;
            for (int i = at; i < at + 4; i++) {
                double sl = (logC[i + 1] - logC[i]) / (logR[i + 1] - logR[i]);
                smin = Math.min(smin, sl);
                smax = Math.max(smax, sl);
            }
            double spread = (smax - smin) / Math.max(1e-9, (smax + smin) / 2);
            if (spread < bestSpread) { bestSpread = spread; bestAt = at; }
            if (spread <= 0.25) { bestAt = at; break; }
        }
        dimFrom = bestAt < 0 ? 0 : bestAt;
        dimTo = bestAt < 0 ? 0 : bestAt + 4;
        double[] g = bestAt >= 0 ? fit(logR, logC, dimFrom, dimTo) : null;
        dimension = g == null ? Double.NaN : g[0];
        dimensionOffset = g == null ? Double.NaN : g[1];
    }

    /** The analysis in m dimensions with delay tau, or null when the series is too short for it. */
    public static Chaos run(double[] x, int m, int tau) {
        return x.length - (m - 1) * tau < 200 ? null : new Chaos(x, m, tau);
    }

    private static double dist2(double[] a, double[] b, int m) {
        double d = 0;
        for (int k = 0; k < m; k++) { double t = a[k] - b[k]; d += t * t; }
        return d;
    }

    /** The smallest step between two different readings (1 for whole dBm); 1 for a constant series. */
    static double resolution(double[] x) {
        double[] s = x.clone();
        java.util.Arrays.sort(s);
        double res = Double.MAX_VALUE;
        for (int i = 1; i < s.length; i++) if (s[i] > s[i - 1]) res = Math.min(res, s[i] - s[i - 1]);
        return res == Double.MAX_VALUE ? 1 : res;
    }

    /** Least squares y = slope * x + offset over indices from..to (xs null: the index is x); null if it cannot be fitted. */
    static double[] fit(double[] xs, double[] ys, int from, int to) {
        double sx = 0, sy = 0, sxx = 0, sxy = 0;
        int n = 0;
        for (int i = from; i <= to && i < ys.length; i++) {
            double xv = xs == null ? i : xs[i];
            if (Double.isNaN(ys[i])) continue;
            sx += xv; sy += ys[i]; sxx += xv * xv; sxy += xv * ys[i];
            n++;
        }
        double den = n * sxx - sx * sx;
        if (n < 3 || den == 0) return null;
        double slope = (n * sxy - sx * sy) / den;
        return new double[] { slope, (sy - slope * sx) / n };
    }
}
