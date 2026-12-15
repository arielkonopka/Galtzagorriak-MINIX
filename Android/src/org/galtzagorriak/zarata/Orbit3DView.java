package org.galtzagorriak.zarata;

import android.content.Context;
import android.content.res.Configuration;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.MotionEvent;
import android.view.View;

import org.galtzagorriak.zarata.core.Projection;

/**
 * The reconstructed orbit in three or more dimensions, as a body that can
 * be turned: one finger turns it, two fingers pinch to zoom and twist to
 * tilt it. More than three dimensions are shown on their three principal
 * axes. Until it is touched it turns slowly by itself. What lies further
 * back is drawn fainter.
 */
final class Orbit3DView extends View {
    private static final int POINTS = 3000, LAYERS = 6;
    private static final double EYE = 4;	// the eye's distance, in half-widths of the body

    private final float dp;
    private final int surface, ink, ink2, series;
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG),
            axis = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path[] layer = new Path[LAYERS];
    private double[] x;
    private int tau, m = 3;
    private int[] uneven;		// PECUZAL's delays, when they are shown
    private boolean byPecuzal;
    private Projection p;
    private final double[] r = new double[9];	// the turn, a 3 x 3 matrix by rows
    private double zoom = 1;
    private boolean spin = true;
    private float lastX, lastY, lastSpan;
    private double lastAngle;
    private float lastMx, lastMy;
    private int fingers;

    Orbit3DView(Context c) {
        super(c);
        dp = c.getResources().getDisplayMetrics().density;
        boolean dark = (c.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK)
                == Configuration.UI_MODE_NIGHT_YES;
        surface = dark ? 0xFF191919 : 0xFFFFFFFF;
        ink = dark ? 0xFFEFEFEF : 0xFF191919;
        ink2 = dark ? 0xFF9C9C9C : 0xFF666666;
        series = dark ? 0xFF338CED : 0xFF257DE0;
        line.setStyle(Paint.Style.STROKE);
        line.setStrokeJoin(Paint.Join.ROUND);
        line.setStrokeCap(Paint.Cap.ROUND);
        line.setColor(series);
        axis.setStyle(Paint.Style.STROKE);
        axis.setColor(ink2);
        axis.setStrokeWidth(dp);
        for (int i = 0; i < LAYERS; i++) layer[i] = new Path();
        reset();
    }

    /** The readings and their delay; null clears the picture. */
    void show(double[] readings, int delay, int[] pecuzal) {
        x = readings;
        tau = delay;
        uneven = pecuzal;
        project();
    }

    /** True: PECUZAL's embedding; false: even delays in the chosen dimension. */
    void pecuzal(boolean on) {
        byPecuzal = on;
        project();
    }

    /** The embedding dimension, 3 and up. */
    void dimension(int dim) {
        m = dim;
        byPecuzal = false;
        project();
    }

    int dimension() { return m; }

    /** Back to the first view, turning again. */
    void reset() {
        for (int i = 0; i < 9; i++) r[i] = i % 4 == 0 ? 1 : 0;
        turn(0, 1, 0.6);		// a quarter view to begin with
        turn(1, 2, -0.35);
        zoom = 1;
        spin = true;
        project();		// the embedding as it was first shown
    }

    private void project() {
        p = x == null || tau < 1 ? null
                : byPecuzal ? (uneven == null ? null : Projection.of(x, uneven, POINTS)) : Projection.of(x, m, tau, POINTS);
        invalidate();
    }

    /** Turns by the angle in the plane of the screen axes a and b (0 right, 1 down, 2 towards the eye), from a towards b. */
    private void turn(int a, int b, double angle) {
        double c = Math.cos(angle), s = Math.sin(angle);
        for (int k = 0; k < 3; k++) {
            double ra = r[a * 3 + k], rb = r[b * 3 + k];
            r[a * 3 + k] = c * ra - s * rb;
            r[b * 3 + k] = s * ra + c * rb;
        }
    }

    @Override protected void onMeasure(int w, int h) {
        int width = MeasureSpec.getSize(w);
        setMeasuredDimension(width, width + (int) (40 * dp));
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        int n = e.getPointerCount();
        switch (e.getActionMasked()) {
        case MotionEvent.ACTION_DOWN:
            getParent().requestDisallowInterceptTouchEvent(true);	// the page must not scroll under the finger
            spin = false;
            break;
        case MotionEvent.ACTION_MOVE:
            if (n == 1 && fingers == 1) {
                double k = 3.0 / Math.max(1, getWidth());
                turn(2, 0, (e.getX() - lastX) * k);
                turn(2, 1, (e.getY() - lastY) * k);
            } else if (n >= 2 && fingers >= 2) {
                float span = span(e, 0, 1);
                double angle = angle(e, 0, 1), d = angle - lastAngle;
                if (d > Math.PI) d -= 2 * Math.PI;
                if (d < -Math.PI) d += 2 * Math.PI;
                if (lastSpan > 10 * dp && span > 10 * dp) zoom = Math.max(0.4, Math.min(12, zoom * span / lastSpan));
                turn(0, 1, d);
                // both fingers moved together: turn the embedding itself, the hidden dimensions come in
                if (p != null && p.hidden() > 0) {
                    double k = 3.0 / Math.max(1, getWidth());
                    float mx = (e.getX(0) + e.getX(1)) / 2, my = (e.getY(0) + e.getY(1)) / 2;
                    p.turn(0, 0, (mx - lastMx) * k);
                    p.turn(1, 1 % p.hidden(), (my - lastMy) * k);
                    if (p.hidden() > 2) p.turn(2, 2, (mx - lastMx) * k);
                }
            }
            invalidate();
            break;
        case MotionEvent.ACTION_UP:
        case MotionEvent.ACTION_CANCEL:
            getParent().requestDisallowInterceptTouchEvent(false);
            fingers = 0;
            return true;
        default:
            break;
        }
        // the next move starts from the fingers that stay down
        int up = e.getActionMasked() == MotionEvent.ACTION_POINTER_UP ? e.getActionIndex() : -1;
        int i = up == 0 ? 1 : 0, j = i + 1 == up ? i + 2 : i + 1;
        if (j < n) {
            lastSpan = span(e, i, j);
            lastAngle = angle(e, i, j);
            lastMx = (e.getX(i) + e.getX(j)) / 2;
            lastMy = (e.getY(i) + e.getY(j)) / 2;
            fingers = 2;
        } else {
            lastX = e.getX(i);
            lastY = e.getY(i);
            fingers = 1;
        }
        return true;
    }

    private static float span(MotionEvent e, int i, int j) {
        return (float) Math.hypot(e.getX(j) - e.getX(i), e.getY(j) - e.getY(i));
    }

    private static double angle(MotionEvent e, int i, int j) {
        return Math.atan2(e.getY(j) - e.getY(i), e.getX(j) - e.getX(i));
    }

    @Override protected void onDraw(Canvas c) {
        c.drawColor(surface);
        float w = getWidth(), pad = 12 * dp;
        text.setColor(ink);
        text.setTextSize(15 * dp);
        text.setFakeBoldText(true);
        int dims = byPecuzal ? (uneven == null ? 0 : uneven.length) : m;
        c.drawText(byPecuzal && dims < 2 ? "PECUZAL embedding"
                : "Orbit in " + dims + " dimensions" + (byPecuzal ? " (PECUZAL)" : "")
                + (dims > 3 ? ", three directions at a time" : ""), pad, 22 * dp, text);
        text.setFakeBoldText(false);
        text.setColor(ink2);
        text.setTextSize(12 * dp);
        if (p == null) {
            c.drawText(x == null ? "No readings yet" : !byPecuzal ? "Too few readings for " + m + " dimensions"
                    : uneven == null ? "Too few readings for PECUZAL"
                    : "No delay lowers L: PECUZAL leaves the series as it is (as for white noise)", pad, 42 * dp, text);
            return;
        }
        String lags = byPecuzal ? "delays " + java.util.Arrays.toString(uneven).replaceAll("[\\[\\]]", "") : "delay " + tau;
        c.drawText(p.principal
                ? String.format(java.util.Locale.ROOT, "%s; the view shows %.0f %% of the spread (%.0f + %.0f + %.0f)",
                        lags, 100 * (p.share[0] + p.share[1] + p.share[2]), 100 * p.share[0], 100 * p.share[1], 100 * p.share[2])
                : byPecuzal ? "axes x(t + d) for the " + lags
                : "axes x(t), x(t + " + tau + "), x(t + " + 2 * tau + ")", pad, 42 * dp, text);
        c.drawText(p.hidden() > 0 ? "one finger turns; two zoom, tilt, and drag in the hidden dimensions" : "one finger turns, two fingers zoom and tilt", pad, getHeight() - 10 * dp, text);

        float cx = w / 2, cy = 40 * dp + w / 2;
        double half = (w / 2 - pad) * 0.62 * zoom;
        c.save();
        c.clipRect(0, 50 * dp, w, getHeight() - 26 * dp);

        // the embedding's own axes through the middle, one for each dimension, with their names at
        // the positive ends; beyond three dimensions they are not at right angles in the picture,
        // and one that leans out of what is shown is drawn shorter
        float[] q = new float[3], o = new float[3];
        for (int k = 0; k < p.m; k++) {
            int d = byPecuzal ? uneven[k] : k * tau;
            double ex = 1.15 * p.axes[0][k], ey = 1.15 * p.axes[1][k], ez = 1.15 * p.axes[2][k];
            at(ex, ey, ez, cx, cy, half, q);
            at(-ex, -ey, -ez, cx, cy, half, o);
            c.drawLine(o[0], o[1], q[0], q[1], axis);
        }

        // the orbit, in layers from the back to the front
        for (Path l : layer) l.rewind();
        float[] a = new float[3];
        double[][] pt = p.points;
        at(pt[0][0], pt[0][1], pt[0][2], cx, cy, half, a);
        for (int i = 1; i < pt.length; i++) {
            at(pt[i][0], pt[i][1], pt[i][2], cx, cy, half, q);
            int li = (int) (((a[2] + q[2]) / 2 + 1.75) / 3.5 * LAYERS);
            li = Math.max(0, Math.min(LAYERS - 1, li));
            layer[li].moveTo(a[0], a[1]);
            layer[li].lineTo(q[0], q[1]);
            a[0] = q[0]; a[1] = q[1]; a[2] = q[2];
        }
        boolean dense = pt.length > 1500;
        for (int i = 0; i < LAYERS; i++) {
            float near = (float) i / (LAYERS - 1);
            line.setAlpha((int) ((dense ? 50 : 80) + near * (dense ? 130 : 150)));
            line.setStrokeWidth((1.1f + 0.9f * near) * dp);
            c.drawPath(layer[i], line);
        }
        // the axes' names over the orbit, so that one inside the cloud can still be read
        text.setColor(ink);
        for (int k = 0; k < p.m; k++) {
            int d = byPecuzal ? uneven[k] : k * tau;
            at(1.15 * p.axes[0][k], 1.15 * p.axes[1][k], 1.15 * p.axes[2][k], cx, cy, half, q);
            c.drawText(d == 0 ? "x(t)" : "x(t+" + d + ")", q[0] + 4 * dp, q[1] - 4 * dp, text);
        }
        c.restore();

        if (spin) {
            turn(2, 0, 0.006);
            // above 3 dimensions the embedding turns too, at paces that do not repeat soon
            if (p.hidden() > 0) p.turn(0, 0, 0.0041);
            if (p.hidden() > 1) p.turn(1, 1, 0.0029);
            if (p.hidden() > 2) p.turn(2, 2, 0.0019);
            postInvalidateOnAnimation();
        }
    }

    /** Where the point of the body lands on the screen; out[2] is its depth, larger nearer the eye. */
    private void at(double px, double py, double pz, float cx, float cy, double half, float[] out) {
        double sx = r[0] * px + r[1] * py + r[2] * pz, sy = r[3] * px + r[4] * py + r[5] * pz,
                sz = r[6] * px + r[7] * py + r[8] * pz;
        double k = EYE / (EYE - sz);
        out[0] = (float) (cx + sx * k * half);
        out[1] = (float) (cy + sy * k * half);
        out[2] = (float) sz;
    }
}
