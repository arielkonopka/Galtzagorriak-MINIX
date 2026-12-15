package org.galtzagorriak.zarata.core;

/** Draws analysis results for the Flipper's 128x64 screen. */
public final class Render {
    private Render() {}

    /** The phase portrait x(t) against x(t+tau) as joined line segments, fitted to the screen with a margin. */
    public static PageBitmap attractor(double[] x, int tau, int maxPoints) {
        PageBitmap bm = new PageBitmap();
        double[][] e = PhaseSpace.embed(x, 2, tau);
        if (e.length < 2) return bm;
        double[][] pts = PhaseSpace.thin(e, maxPoints);
        double lo = Double.MAX_VALUE, hi = -Double.MAX_VALUE;
        for (double[] p : pts) {
            lo = Math.min(lo, Math.min(p[0], p[1]));
            hi = Math.max(hi, Math.max(p[0], p[1]));
        }
        double span = hi > lo ? hi - lo : 1.0;
        int side = ZarataGatt.SCREEN_H - 10, ox = (ZarataGatt.SCREEN_W - side) / 2, px = 0, py = 0;
        for (int i = 0; i < pts.length; i++) {
            int cx = ox + (int) ((pts[i][0] - lo) / span * (side - 1));
            int cy = 4 + (side - 1) - (int) ((pts[i][1] - lo) / span * (side - 1));
            if (i == 0) bm.set(cx, cy); else bm.line(px, py, cx, cy);
            px = cx; py = cy;
        }
        return bm;
    }

    /** The recurrence plot, reduced (any hit) to at most 60x60 and centred. */
    public static PageBitmap recurrencePlot(boolean[][] r) {
        PageBitmap bm = new PageBitmap();
        int n = r.length;
        if (n == 0) return bm;
        int size = Math.min(ZarataGatt.SCREEN_H - 4, n), ox = (ZarataGatt.SCREEN_W - size) / 2;
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++)
            if (r[i][j]) bm.set(ox + j * size / n, 2 + (size - 1) - i * size / n);
        return bm;
    }
}
