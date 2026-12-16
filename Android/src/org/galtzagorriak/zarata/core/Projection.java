package org.galtzagorriak.zarata.core;

/**
 * A delay embedding of any dimension brought down to three coordinates for
 * a picture that can be turned. Three dimensions are taken as they are
 * (x(t), x(t + tau), x(t + 2 tau)); more are projected on their three
 * principal axes, the directions in which the cloud is widest.
 */
public final class Projection {
    /** Rows of 3 coordinates, centred, the widest within -1..1. */
    public final double[][] points;
    /** The share of the variance each of the three axes shows (it adds up to 1 for 3 dimensions). */
    public final double[] share = new double[3];
    /**
     * The three directions of the picture in the embedding's coordinates, 3 rows of m: coordinate
     * j of the embedding points along (axes[0][j], axes[1][j], axes[2][j]) in the picture, a
     * vector no longer than 1 (shorter when that coordinate leans out of what is shown).
     */
    public final double[][] axes;	// rows of basis: turn() moves them
    public final int m, tau;
    public final boolean principal;

    /** The centred embedding, n rows of m, and the directions: m rows at right angles, the first three shown. */
    private final double[][] full, basis;
    private double far, total;

    private Projection(double[][] e, int m, int tau) {
        this.m = m;
        this.tau = tau;
        principal = m > 3;
        int n = e.length;
        double[] mean = new double[m];
        for (double[] p : e) for (int k = 0; k < m; k++) mean[k] += p[k] / n;
        full = new double[n][m];
        for (int i = 0; i < n; i++) for (int k = 0; k < m; k++) full[i][k] = e[i][k] - mean[k];
        double[][] cov = new double[m][m];
        for (double[] p : full)
            for (int a = 0; a < m; a++) for (int b = 0; b < m; b++) cov[a][b] += p[a] * p[b] / n;
        for (int k = 0; k < m; k++) total += cov[k][k];
        basis = new double[m][m];
        if (!principal) {
            for (int k = 0; k < m; k++) basis[k][k] = 1;
        } else {
            double[][] v = new double[m][m];
            double[] ev = jacobi(cov, v);
            for (int k = 0; k < m; k++) {		// by falling eigenvalue: the three widest are shown first
                int best = -1;
                for (int i = 0; i < m; i++) if (ev[i] != Double.NEGATIVE_INFINITY && (best < 0 || ev[i] > ev[best])) best = i;
                for (int i = 0; i < m; i++) basis[k][i] = v[i][best];
                ev[best] = Double.NEGATIVE_INFINITY;
            }
        }
        axes = new double[][] { basis[0], basis[1], m > 2 ? basis[2] : new double[m] };
        points = new double[n][3];
        place();
        for (double[] p : points) for (int k = 0; k < 3; k++) far = Math.max(far, Math.abs(p[k]));
        place();
    }

    /** The points and the shares for the directions as they are now; the scale stays the first view's. */
    private void place() {
        double[] var = new double[3];
        for (int i = 0; i < full.length; i++)
            for (int k = 0; k < 3; k++) {
                double s = 0;
                for (int j = 0; j < m; j++) s += full[i][j] * axes[k][j];
                var[k] += s * s / full.length;
                points[i][k] = far > 0 ? s / far : s;
            }
        for (int k = 0; k < 3; k++) share[k] = total > 0 ? var[k] / total : 0;
    }

    /** The dimensions that are not in the picture: m - 3, or 0. */
    public int hidden() { return Math.max(0, m - 3); }

    /**
     * Turns the embedding itself, in the plane of the shown direction (0..2) and the hidden one
     * (0..hidden() - 1): what was out of the picture comes into it. points, axes and share follow.
     */
    public void turn(int shown, int hiddenOne, double angle) {
        if (shown < 0 || shown > 2 || hiddenOne < 0 || hiddenOne >= hidden()) return;
        double[] a = basis[shown], h = basis[3 + hiddenOne];
        double c = Math.cos(angle), s = Math.sin(angle);
        for (int k = 0; k < m; k++) {
            double ak = a[k], hk = h[k];
            a[k] = c * ak + s * hk;
            h[k] = c * hk - s * ak;
        }
        place();
    }

    /** The projection of x embedded in m >= 3 dimensions, or null when there are too few readings for it. */
    public static Projection of(double[] x, int m, int tau, int maxPoints) {
        return m < 3 || x.length - (m - 1) * tau < 10 ? null
                : new Projection(PhaseSpace.thin(PhaseSpace.embed(x, m, tau), maxPoints), m, tau);
    }

    /**
     * The projection of x embedded with delays that need not be even (PECUZAL's);
     * two delays give a flat picture. Null with fewer than two or too few readings.
     * tau is 0 in it.
     */
    public static Projection of(double[] x, int[] delays, int maxPoints) {
        double[][] e = delays.length < 2 ? new double[0][] : PhaseSpace.embed(x, delays);
        return e.length < 10 ? null : new Projection(PhaseSpace.thin(e, maxPoints), delays.length, 0);
    }

    /** Eigenvalues of the symmetric a (which is destroyed); the eigenvectors become the columns of v. Cyclic Jacobi. */
    static double[] jacobi(double[][] a, double[][] v) {
        int n = a.length;
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) v[i][j] = i == j ? 1 : 0;
        for (int sweep = 0; sweep < 60; sweep++) {
            double off = 0;
            for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) off += a[i][j] * a[i][j];
            if (off < 1e-22) break;
            for (int p = 0; p < n; p++) for (int q = p + 1; q < n; q++) {
                if (Math.abs(a[p][q]) < 1e-300) continue;
                double th = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                double t = Math.signum(th) / (Math.abs(th) + Math.sqrt(th * th + 1));
                if (th == 0) t = 1;
                double c = 1 / Math.sqrt(t * t + 1), s = t * c;
                for (int k = 0; k < n; k++) {
                    double akp = a[k][p], akq = a[k][q];
                    a[k][p] = c * akp - s * akq; a[k][q] = s * akp + c * akq;
                }
                for (int k = 0; k < n; k++) {
                    double apk = a[p][k], aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk; a[q][k] = s * apk + c * aqk;
                }
                for (int k = 0; k < n; k++) {
                    double vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = c * vkp - s * vkq; v[k][q] = s * vkp + c * vkq;
                }
            }
        }
        double[] ev = new double[n];
        for (int i = 0; i < n; i++) ev[i] = a[i][i];
        return ev;
    }
}
