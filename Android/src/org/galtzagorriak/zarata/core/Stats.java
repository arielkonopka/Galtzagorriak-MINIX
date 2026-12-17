package org.galtzagorriak.zarata.core;

import java.util.Arrays;

/**
 * The plain statistics of a series of readings: its moments, a histogram on the readings' own
 * grid, and four tests. Two ask whether the readings are spread as a normal distribution is
 * (Pearson's chi-square on the histogram, Jarque-Bera on skewness and kurtosis); two ask whether
 * one reading tells anything about the next (the runs test about the median, Ljung-Box on the
 * first autocorrelations). The first two take the readings as independent: read them with the
 * other two.
 */
public final class Stats {
    /** One test: its statistic, the degrees of freedom of its chi-square (0: a normal z), and p. */
    public static final class Test {
        public final double stat, p;
        public final int df;
        Test(double stat, int df, double p) { this.stat = stat; this.df = df; this.p = p; }
    }

    public static final int MAX_BINS = 40, LAGS = 20;

    public final int n;
    public final double mean, sd, skewness, kurtosis, median;
    /** The histogram: bin i is centred at binFirst + i * binStep; expected is the fitted normal's share. */
    public final double binFirst, binStep;
    public final int[] counts;
    public final double[] expected;
    /** The tests; null where the series cannot be tested (no spread, too few readings or bins). */
    public final Test chiSquare, jarqueBera, runs, ljungBox;

    private Stats(double[] x) {
        n = x.length;
        double s = 0;
        for (double v : x) s += v;
        mean = s / n;
        double m2 = 0, m3 = 0, m4 = 0;
        for (double v : x) {
            double d = v - mean;
            m2 += d * d; m3 += d * d * d; m4 += d * d * d * d;
        }
        m2 /= n; m3 /= n; m4 /= n;
        sd = n > 1 ? Math.sqrt(m2 * n / (n - 1)) : 0;
        skewness = m2 > 0 ? m3 / Math.pow(m2, 1.5) : 0;
        kurtosis = m2 > 0 ? m4 / (m2 * m2) - 3 : 0;
        double[] sorted = x.clone();
        Arrays.sort(sorted);
        median = n % 2 == 1 ? sorted[n / 2] : (sorted[n / 2 - 1] + sorted[n / 2]) / 2;

        // the readings' grid: the smallest step between two different values, widened for a series
        // that is not on a grid
        double lo = sorted[0], range = sorted[n - 1] - lo, step = Double.MAX_VALUE;
        for (int i = 1; i < n; i++)
            if (sorted[i] > sorted[i - 1]) step = Math.min(step, sorted[i] - sorted[i - 1]);
        if (!(range > 0)) step = 1;
        else if (range / step + 1 > MAX_BINS)
            step = range / (Math.max(8, Math.min(MAX_BINS, (int) Math.rint(1 + 3.322 * Math.log10(n)))) - 1);
        binFirst = lo;
        binStep = step;
        int bins = (int) Math.floor(range / step + 0.5) + 1;
        counts = new int[bins];
        expected = new double[bins];
        for (double v : x) counts[Math.min(bins - 1, (int) Math.floor((v - lo) / step + 0.5))]++;
        boolean spread = sd > 0 && n >= 20;
        for (int i = 0; spread && i < bins; i++) {
            double from = i == 0 ? 0 : normalCdf((lo + (i - 0.5) * step - mean) / sd);
            double to = i == bins - 1 ? 1 : normalCdf((lo + (i + 0.5) * step - mean) / sd);
            expected[i] = n * (to - from);
        }

        chiSquare = spread ? chiSquare(counts, expected) : null;
        jarqueBera = spread ? new Test(n / 6.0 * (skewness * skewness + kurtosis * kurtosis / 4), 2,
                chi2Q(n / 6.0 * (skewness * skewness + kurtosis * kurtosis / 4), 2)) : null;
        runs = spread ? runs(x, median) : null;
        ljungBox = spread ? ljungBox(x, mean, m2 * n) : null;
    }

    /** The statistics of x, or null for an empty series. */
    public static Stats run(double[] x) { return x == null || x.length == 0 ? null : new Stats(x); }

    /** Pearson's chi-square of the counts against the expected, neighbours joined until each group expects 5. */
    private static Test chiSquare(int[] counts, double[] expected) {
        double q = 0, o = 0, e = 0, lastO = 0, lastE = 0;
        int groups = 0;
        for (int i = 0; i < counts.length; i++) {
            o += counts[i];
            e += expected[i];
            if (e < 5) continue;
            if (groups > 0) q += (lastO - lastE) * (lastO - lastE) / lastE;
            lastO = o; lastE = e;
            groups++;
            o = e = 0;
        }
        lastO += o; lastE += e;		// what is left over joins the last group
        if (groups == 0 || !(lastE > 0)) return null;
        q += (lastO - lastE) * (lastO - lastE) / lastE;
        int df = groups - 3;		// the total, and the mean and deviation fitted
        return df < 1 ? null : new Test(q, df, chi2Q(q, df));
    }

    /** Wald-Wolfowitz: the number of runs above and below the median, as a normal z. */
    private static Test runs(double[] x, double median) {
        long above = 0, below = 0, r = 0;
        int last = 0;
        for (double v : x) {
            int side = v > median ? 1 : v < median ? -1 : 0;
            if (side == 0) continue;
            if (side > 0) above++; else below++;
            if (side != last) r++;
            last = side;
        }
        double a = above, b = below, t = a + b;
        if (above < 2 || below < 2) return null;
        double mu = 2 * a * b / t + 1, var = 2 * a * b * (2 * a * b - t) / (t * t * (t - 1));
        if (!(var > 0)) return null;
        double z = (r - mu) / Math.sqrt(var);
        return new Test(z, 0, 2 * (1 - normalCdf(Math.abs(z))));
    }

    /** Ljung-Box Q on the first autocorrelations: large when the readings follow one another. */
    private static Test ljungBox(double[] x, double mean, double sumSq) {
        int n = x.length, m = Math.min(LAGS, n / 5);
        if (m < 1 || !(sumSq > 0)) return null;
        double q = 0;
        for (int k = 1; k <= m; k++) {
            double c = 0;
            for (int i = k; i < n; i++) c += (x[i] - mean) * (x[i - k] - mean);
            double r = c / sumSq;
            q += r * r / (n - k);
        }
        q *= n * (n + 2.0);
        return new Test(q, m, chi2Q(q, m));
    }

    // --- distributions ---

    private static double lnGamma(double z) {
        double[] g = { 76.18009172947146, -86.50532032941677, 24.01409824083091, -1.231739572450155,
                0.1208650973866179e-2, -0.5395239384953e-5 };
        double x = z, y = z, tmp = x + 5.5, ser = 1.000000000190015;
        tmp -= (x + 0.5) * Math.log(tmp);
        for (double c : g) ser += c / ++y;
        return -tmp + Math.log(2.5066282746310005 * ser / x);
    }

    /** The regularized upper incomplete gamma function Q(a, x). */
    static double gammaQ(double a, double x) {
        if (!(x > 0)) return 1;
        if (x < a + 1) {		// the series of P
            double ap = a, sum = 1 / a, del = sum;
            for (int i = 0; i < 1000 && Math.abs(del) > Math.abs(sum) * 1e-15; i++) {
                ap++;
                del *= x / ap;
                sum += del;
            }
            return Math.max(0, 1 - sum * Math.exp(-x + a * Math.log(x) - lnGamma(a)));
        }
        double tiny = 1e-300, b = x + 1 - a, c = 1 / tiny, d = 1 / b, h = d;	// Lentz's continued fraction
        for (int i = 1; i < 1000; i++) {
            double an = -i * (i - a);
            b += 2;
            d = an * d + b;
            if (Math.abs(d) < tiny) d = tiny;
            c = b + an / c;
            if (Math.abs(c) < tiny) c = tiny;
            d = 1 / d;
            double del = d * c;
            h *= del;
            if (Math.abs(del - 1) < 1e-15) break;
        }
        return Math.exp(-x + a * Math.log(x) - lnGamma(a)) * h;
    }

    /** The chance of a chi-square with df degrees of freedom above x. */
    public static double chi2Q(double x, int df) { return gammaQ(df / 2.0, x / 2); }

    /** The standard normal distribution function. */
    public static double normalCdf(double z) {
        double tail = 0.5 * gammaQ(0.5, z * z / 2);
        return z >= 0 ? 1 - tail : tail;
    }
}
