package org.galtzagorriak.zarata.core;

import java.util.Arrays;

/**
 * The PECUZAL embedding (Kraemer, Datseris, Kurths, Kiss, Ocampo-Espindola
 * and Marwan, New J. Phys. 23, 2021): the delays are chosen one at a time
 * and need not be multiples of one another. A cycle works out the
 * continuity statistic of Pecora et al. (2007) for every candidate delay,
 * takes its peaks, and keeps the peak that lowers Uzal's L statistic most;
 * when no peak lowers L the embedding is complete. A series that no delay
 * helps (white noise) stays at one dimension.
 *
 * This follows the reference implementation (DelayEmbeddings.jl) with its
 * defaults: 13 neighbours and a binomial test at 0.05 for the continuity
 * statistic, 3 neighbours for L, prediction horizons up to the largest
 * candidate delay. Two things differ. The statistics are averaged over a
 * sample of the points, spread evenly, so that a phone does it in a moment.
 * And readings on a coarse grid (whole dBm) get a small fixed scatter within
 * their step first: equal readings are at distance zero from one another,
 * and L divides by the size of a neighbourhood.
 */
public final class Pecuzal {
    public static final int K_CONTINUITY = 13, K_L = 3, MAX_DELAYS = 8, MAX_READINGS = 8000;
    private static final double ALPHA = 0.05, P = 0.5;
    /** The threshold for measured data (the reference's advice for noise). */
    public static final double NOISY = 0.05;

    /** The delays of the embedding, in the order they were chosen; the first is 0. */
    public final int[] delays;
    /** What each delay after the first took off L (below zero). */
    public final double[] decrease;
    /** The continuity statistic for delays 0..maxLag, a row per cycle; the last cycle added nothing. */
    public final double[][] continuity;
    public final int maxLag, theiler;
    /** The best delay of the last cycle, which was not kept, and what it would have done to L (NaN if there was none). */
    public final int refused;
    public final double refusedChange;

    private final double[] s;

    private Pecuzal(double[] x, int maxLag, int theiler, int fiducials, double threshold, double scatter) {
        this.maxLag = maxLag;
        this.theiler = theiler;
        s = regular(x, scatter);
        int[] d = { 0 };
        double[] dec = new double[0];
        double[][] cont = new double[0][];
        int no = -1;
        double noL = Double.NaN;
        while (true) {
            double[] eps = continuity(d, fiducials);
            if (eps == null) break;
            cont = Arrays.copyOf(cont, cont.length + 1);
            cont[cont.length - 1] = eps;
            if (d.length == MAX_DELAYS) break;
            int best = -1;
            double bestL = Double.MAX_VALUE;
            for (int tau : maxima(eps)) {
                if (tau == 0 || has(d, tau)) continue;
                double dl = decreaseOfL(d, tau, fiducials);
                if (!Double.isNaN(dl) && dl < bestL) { bestL = dl; best = tau; }
            }
            if (best < 0 || !(bestL < -threshold)) {
                if (best >= 0) { no = best; noL = bestL; }
                break;
            }
            d = Arrays.copyOf(d, d.length + 1);
            d[d.length - 1] = best;
            dec = Arrays.copyOf(dec, dec.length + 1);
            dec[dec.length - 1] = bestL;
        }
        delays = d;
        refused = no;
        refusedChange = noL;
        decrease = dec;
        continuity = cont;
    }

    /**
     * The embedding of x with candidate delays 0..maxLag and a Theiler window
     * (the delay of the first minimum of the mutual information is the usual
     * choice); the statistics are averaged over about fiducials points. A
     * delay is kept when it takes more than threshold off L: 0 for clean
     * data, as the reference has it; NOISY for measured, coarse readings,
     * where every further delay averages a little noise away and L would
     * creep down to the last one. Null when the series is too short for it.
     */
    public static Pecuzal run(double[] x, int maxLag, int theiler, int fiducials, double threshold) {
        return run(x, maxLag, theiler, fiducials, threshold, 1);
    }

    /** As above; scatter is the width of the scatter given to coarse readings, in steps of their grid (1: a whole step). */
    public static Pecuzal run(double[] x, int maxLag, int theiler, int fiducials, double threshold, double scatter) {
        if (x.length > MAX_READINGS) x = Arrays.copyOfRange(x, x.length - MAX_READINGS, x.length);
        if (maxLag < 2 || x.length < 4 * maxLag + 200) return null;
        return new Pecuzal(x, maxLag, Math.max(1, theiler), Math.max(50, fiducials), Math.max(0, threshold), scatter);
    }

    /** All the L that the delays took off. */
    public double totalDecrease() {
        double t = 0;
        for (double v : decrease) t += v;
        return t;
    }

    private static boolean has(int[] d, int tau) {
        for (int v : d) if (v == tau) return true;
        return false;
    }

    /** Zero mean, unit deviation; a coarse grid is scattered within its step first. */
    static double[] regular(double[] x, double scatter) {
        int n = x.length;
        double[] sorted = x.clone();
        Arrays.sort(sorted);
        double step = Double.MAX_VALUE;
        int distinct = 1;
        for (int i = 1; i < n; i++)
            if (sorted[i] > sorted[i - 1]) {
                distinct++;
                step = Math.min(step, sorted[i] - sorted[i - 1]);
            }
        double[] y = x.clone();
        if (distinct > 1 && distinct < n / 2) {
            long r = 0x2545F4914F6CDD1DL;
            for (int i = 0; i < n; i++) {
                r ^= r << 13; r ^= r >>> 7; r ^= r << 17;	// xorshift: the same scatter every time
                y[i] += ((r >>> 11) / (double) (1L << 53) - 0.5) * step * scatter;
            }
        }
        double mean = 0, var = 0;
        for (double v : y) mean += v / n;
        for (double v : y) var += (v - mean) * (v - mean) / n;
        double sd = var > 0 ? Math.sqrt(var) : 1;
        for (int i = 0; i < n; i++) y[i] = (y[i] - mean) / sd;
        return y;
    }

    /** Of k points, how many must fall in the smaller set to refute chance at ALPHA: the 1 - ALPHA quantile of Binomial(k, P). */
    static int needed(int k) {
        double cdf = 0, c = 1;		// c = C(k, i)
        for (int i = 0; i <= k; i++) {
            cdf += c * Math.pow(P, i) * Math.pow(1 - P, k - i);
            if (cdf >= 1 - ALPHA - 1e-12) return i;
            c = c * (k - i) / (i + 1);
        }
        return k;
    }

    /** The indices of the local maxima (a flat top counts at its first point); the largest value's if there is none. */
    static int[] maxima(double[] v) {
        int[] out = new int[v.length];
        int n = 0, first = 0;
        boolean flat = false;
        for (int i = 1; i < v.length - 1; i++) {
            if (v[i - 1] < v[i] && v[i + 1] < v[i]) { flat = false; out[n++] = i; }
            if (flat) {
                if (v[i + 1] < v[first]) { flat = false; out[n++] = first; }
                else if (v[i + 1] > v[first]) flat = false;
            }
            if (v[i - 1] < v[i] && v[i + 1] == v[i]) { flat = true; first = i; }
        }
        if (n == 0) {
            int best = 0;
            for (int i = 1; i < v.length; i++) if (v[i] > v[best]) best = i;
            out[n++] = best;
        }
        return Arrays.copyOf(out, n);
    }

    private double dist2(int[] d, int a, int b) {
        double q = 0;
        for (int v : d) { double t = s[a + v] - s[b + v]; q += t * t; }
        return q;
    }

    /**
     * The k nearest neighbours of point at among points 0..count-1 of the
     * embedding with delays d (extra, if not negative, is one more delay),
     * none within the Theiler window; indices into idx, squared distances
     * into dd, nearest first. False when there are fewer than k.
     */
    private boolean neighbours(int[] d, int extra, int at, int count, int k, int[] idx, double[] dd) {
        int n = 0;
        for (int j = 0; j < count; j++) {
            if (Math.abs(j - at) <= theiler) continue;
            double q = dist2(d, at, j);
            if (extra >= 0) { double t = s[at + extra] - s[j + extra]; q += t * t; }
            if (n == k && q >= dd[k - 1]) continue;
            int i = n < k ? n++ : k - 1;
            for (; i > 0 && dd[i - 1] > q; i--) { dd[i] = dd[i - 1]; idx[i] = idx[i - 1]; }
            dd[i] = q;
            idx[i] = j;
        }
        return n == k;
    }

    private static int largest(int[] d) {
        int m = 0;
        for (int v : d) m = Math.max(m, v);
        return m;
    }

    /** The continuity statistic of the embedding with delays d, for every delay 0..maxLag; null when too few points are left. */
    private double[] continuity(int[] d, int fiducials) {
        int count = s.length - Math.max(largest(d), 0) - maxLag;
        if (count < 100 + 2 * theiler) return null;
        int f = Math.min(fiducials, count), K = K_CONTINUITY, used = 0;
        int[] need = new int[K + 1], idx = new int[K];
        for (int k = 8; k <= K; k++) need[k] = Math.max(1, needed(k));
        double[] dd = new double[K], dis = new double[K], part = new double[K], eps = new double[maxLag + 1];
        for (int a = 0; a < f; a++) {
            int at = (int) ((long) a * count / f);
            if (!neighbours(d, -1, at, count, K, idx, dd)) continue;
            used++;
            for (int tau = 0; tau <= maxLag; tau++) {
                for (int k = 0; k < K; k++) dis[k] = Math.abs(s[at + tau] - s[idx[k] + tau]);
                double least = Double.MAX_VALUE;
                for (int k = 8; k <= K; k++) {
                    System.arraycopy(dis, 0, part, 0, k);
                    Arrays.sort(part, 0, k);
                    least = Math.min(least, part[need[k] - 1]);
                }
                eps[tau] += least;
            }
        }
        if (used == 0) return null;
        for (int tau = 0; tau <= maxLag; tau++) eps[tau] /= used;
        return eps;
    }

    /** Mean squared distance from their centre of the point at and its neighbours, all moved t steps on. */
    private double spread(int[] d, int extra, int at, int[] idx, int t) {
        int k = idx.length, m = d.length + (extra >= 0 ? 1 : 0);
        double sum = 0;
        for (int c = 0; c < m; c++) {
            int lag = c < d.length ? d[c] : extra;
            double mean = s[at + t + lag];
            for (int j : idx) mean += s[j + t + lag];
            mean /= k + 1;
            double q = s[at + t + lag] - mean;
            sum += q * q;
            for (int j : idx) { q = s[j + t + lag] - mean; sum += q * q; }
        }
        return sum / (k + 1);
    }

    /**
     * L of the embedding with one more delay, less L of the embedding as it
     * is (Uzal's cost over prediction horizons 1, 2, ... up to maxLag, as
     * long as the difference still falls); NaN when it cannot be told.
     */
    private double decreaseOfL(int[] d, int tau, int fiducials) {
        int K = K_L, count = s.length - Math.max(largest(d), tau) - 1 - maxLag;
        if (count < 100 + 2 * theiler) return Double.NaN;
        int f = Math.min(fiducials, count), n = 0;
        int[] at = new int[f];
        int[][] nn = new int[f][], nnT = new int[f][];
        double[] size = new double[f], sizeT = new double[f], dd = new double[K];
        for (int a = 0; a < f; a++) {
            int p = (int) ((long) a * count / f);
            int[] i1 = new int[K], i2 = new int[K];
            if (!neighbours(d, -1, p, count, K, i1, dd)) continue;
            double e1 = 0, e2 = 0;
            for (double q : dd) e1 += 4 * q;
            if (!neighbours(d, tau, p, count, K, i2, dd)) continue;
            for (double q : dd) e2 += 4 * q;
            if (!(e1 > 0) || !(e2 > 0)) continue;	// equal points: no size to compare with
            at[n] = p; nn[n] = i1; nnT[n] = i2;
            size[n] = 2.0 / (K * (K + 1)) * e1;
            sizeT[n] = 2.0 / (K * (K + 1)) * e2;
            n++;
        }
        if (n < 20) return Double.NaN;
        double norm = 0, normT = 0;
        for (int i = 0; i < n; i++) { norm += 1 / size[i]; normT += 1 / sizeT[i]; }
        double[] e = new double[n], eT = new double[n];
        double before = Double.NaN;
        for (int t = 1; t <= maxLag; t++) {
            double amp = 0, ampT = 0;
            for (int i = 0; i < n; i++) {
                e[i] += spread(d, -1, at[i], nn[i], t);
                eT[i] += spread(d, tau, at[i], nnT[i], t);
                amp += e[i] / t / size[i];
                ampT += eT[i] / t / sizeT[i];
            }
            double l = Math.log10(Math.sqrt(amp / n) * Math.sqrt(1 / norm));
            double lT = Math.log10(Math.sqrt(ampT / n) * Math.sqrt(1 / normT));
            double now = lT - l;
            if (Double.isNaN(now)) return Double.NaN;
            if (!Double.isNaN(before) && now > before && before < 0) break;
            before = now;
        }
        return before;
    }
}
