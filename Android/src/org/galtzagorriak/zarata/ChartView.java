package org.galtzagorriak.zarata;

import android.content.Context;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.DashPathEffect;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.view.MotionEvent;
import android.view.View;

import java.util.Locale;

import org.galtzagorriak.zarata.core.Analysis;
import org.galtzagorriak.zarata.core.Chaos;

/**
 * One chart of the analysis, drawn for a phone screen or a projector:
 * anti-aliased, round axis ticks, one series colour, text in the text
 * inks. Light and dark each have their own colours. A tap on a line chart
 * reads the value there.
 */
final class ChartView extends View {
    static final int SERIES = 0, DELAY = 1, FNN = 2, PORTRAIT = 3, RECURRENCE = 4, DIVERGENCE = 5, CORRELATION = 6, CONTINUITY = 7, HISTOGRAM = 8;

    private final int kind;
    private final float dp;
    private final int surface, ink, ink2, grid, series;
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG),
            fill = new Paint(Paint.ANTI_ALIAS_FLAG), hair = new Paint(), ref = new Paint(Paint.ANTI_ALIAS_FLAG);
    private Analysis a;
    private int intervalMs;
    private Bitmap rec;
    private float tapX = -1;
    // the plot rectangle and the data range of the last draw
    private float px0, px1, py0, py1;
    private double dx0, dx1, dy0, dy1;

    ChartView(Context c, int kind) {
        super(c);
        this.kind = kind;
        dp = c.getResources().getDisplayMetrics().density;
        boolean dark = (c.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK)
                == Configuration.UI_MODE_NIGHT_YES;
        surface = dark ? 0xFF191919 : 0xFFFFFFFF;
        ink = dark ? 0xFFEFEFEF : 0xFF191919;
        ink2 = dark ? 0xFF9C9C9C : 0xFF666666;
        grid = dark ? 0xFF2E2E2E : 0xFFE6E6E6;
        series = dark ? 0xFF338CED : 0xFF257DE0;
        line.setStyle(Paint.Style.STROKE);
        line.setStrokeJoin(Paint.Join.ROUND);
        line.setStrokeCap(Paint.Cap.ROUND);
        line.setColor(series);
        fill.setColor(series);
        hair.setColor(grid);
        hair.setStrokeWidth(Math.max(1, dp));
        ref.setStyle(Paint.Style.STROKE);
        ref.setColor(ink2);
        ref.setStrokeWidth(1.5f * dp);
        ref.setPathEffect(new DashPathEffect(new float[] { 6 * dp, 4 * dp }, 0));
    }

    void show(Analysis analysis, int intervalMs) {
        a = analysis;
        this.intervalMs = intervalMs;
        tapX = -1;
        rec = null;
        if (a != null && kind == RECURRENCE && a.recurrence.length > 0) {
            int n = a.recurrence.length;
            int[] px = new int[n * n];
            for (int i = 0; i < n; i++)		// time i runs up, as in the usual plot
                for (int j = 0; j < n; j++) px[(n - 1 - i) * n + j] = a.recurrence[i][j] ? series : surface;
            rec = Bitmap.createBitmap(px, n, n, Bitmap.Config.ARGB_8888);
        }
        invalidate();
    }

    @Override protected void onMeasure(int w, int h) {
        int width = MeasureSpec.getSize(w);
        boolean square = kind == PORTRAIT || kind == RECURRENCE;
        setMeasuredDimension(width, square ? width : (int) (width * 0.62f));
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (kind != SERIES && kind != DELAY && kind != CONTINUITY) return false;
        if (e.getAction() == MotionEvent.ACTION_UP && e.getEventTime() - e.getDownTime() < 400) {
            tapX = e.getX();
            invalidate();
        }
        return true;
    }

    // --- drawing ---

    private float sx(double v) { return px0 + (float) ((v - dx0) / (dx1 - dx0)) * (px1 - px0); }
    private float sy(double v) { return py1 - (float) ((v - dy0) / (dy1 - dy0)) * (py1 - py0); }

    private void title(Canvas c, String t) {
        text.setColor(ink);
        text.setTextSize(15 * dp);
        text.setTypeface(Typeface.DEFAULT_BOLD);
        text.setTextAlign(Paint.Align.LEFT);
        c.drawText(t, 12 * dp, 22 * dp, text);
        text.setTypeface(Typeface.DEFAULT);
    }

    private void small(int color, Paint.Align align) {
        text.setColor(color);
        text.setTextSize(11 * dp);
        text.setTextAlign(align);
    }

    /** The plot area, its grid, ticks and axis names. A square plot keeps equal sides. */
    private void frame(Canvas c, double x0, double x1, double y0, double y1, String xName, String yName,
            boolean square, boolean xGrid) {
        dx0 = x0; dx1 = x1 > x0 ? x1 : x0 + 1; dy0 = y0; dy1 = y1 > y0 ? y1 : y0 + 1;
        px0 = 46 * dp; px1 = getWidth() - 14 * dp; py0 = 46 * dp; py1 = getHeight() - 34 * dp;
        if (square) {
            float side = Math.min(px1 - px0, py1 - py0);
            px1 = px0 + side;
            py0 = py1 - side;
        }
        small(ink2, Paint.Align.LEFT);
        c.drawText(yName, 12 * dp, 38 * dp, text);
        small(ink2, Paint.Align.RIGHT);
        for (double t : Analysis.ticks(dy0, dy1, 6)) {
            c.drawLine(px0, sy(t), px1, sy(t), hair);
            c.drawText(Analysis.label(t), px0 - 6 * dp, sy(t) + 4 * dp, text);
        }
        small(ink2, Paint.Align.CENTER);
        // dimensions are counted, not measured: one label each
        double[] xt = kind == FNN ? new double[] { 1, 2, 3, 4, 5, 6 } : Analysis.ticks(dx0, dx1, 5);
        for (double t : xt) {
            if (xGrid) c.drawLine(sx(t), py0, sx(t), py1, hair);
            c.drawText(Analysis.label(t), sx(t), py1 + 14 * dp, text);
        }
        c.drawText(xName, (px0 + px1) / 2, py1 + 28 * dp, text);
    }

    /** A line through (i * xStep, y[i]); with more points than pixels, the lowest and highest of each pixel. */
    private void polyline(Canvas c, double[] y, double xStep) {
        Path p = new Path();
        int cols = Math.max(1, (int) (px1 - px0));
        if (y.length <= 2 * cols) {
            for (int i = 0; i < y.length; i++) {
                if (i == 0) p.moveTo(sx(0), sy(y[0])); else p.lineTo(sx(i * xStep), sy(y[i]));
            }
        } else {
            for (int col = 0; col < cols; col++) {
                int from = (int) ((long) col * y.length / cols), to = (int) ((long) (col + 1) * y.length / cols);
                double lo = y[from], hi = y[from];
                for (int i = from; i < to; i++) { lo = Math.min(lo, y[i]); hi = Math.max(hi, y[i]); }
                float x = px0 + col;
                if (col == 0) p.moveTo(x, sy(lo)); else p.lineTo(x, sy(lo));
                p.lineTo(x, sy(hi));
            }
        }
        line.setStrokeWidth((y.length <= 2 * cols ? 2 : 1) * dp);	// an envelope of many readings: a finer pen
        line.setAlpha(255);
        c.drawPath(p, line);
    }

    /** A dashed reference line with its name at the end, in the text ink. */
    private void reference(Canvas c, boolean vertical, double at, String name) {
        Path p = new Path();
        small(ink, vertical ? Paint.Align.LEFT : Paint.Align.RIGHT);
        if (vertical) {
            p.moveTo(sx(at), py0); p.lineTo(sx(at), py1);
            boolean roomRight = sx(at) + 8 * dp + text.measureText(name) < px1;
            if (!roomRight) text.setTextAlign(Paint.Align.RIGHT);
            c.drawText(name, sx(at) + (roomRight ? 6 : -6) * dp, py0 + 12 * dp, text);
        } else {
            p.moveTo(px0, sy(at)); p.lineTo(px1, sy(at));
            c.drawText(name, px1 - 2 * dp, sy(at) - 5 * dp, text);
        }
        c.drawPath(p, ref);
    }

    /** The value under the last tap: a hairline, a ringed dot and the reading at the top right. */
    private void readout(Canvas c, double[] y, double xStep, String fmt) {
        if (tapX < px0 || tapX > px1 || y.length == 0) return;
        int i = (int) Math.rint((dx0 + (tapX - px0) / (px1 - px0) * (dx1 - dx0)) / xStep);
        i = Math.max(0, Math.min(y.length - 1, i));
        float x = sx(i * xStep), yy = sy(y[i]);
        Paint p = new Paint(hair);
        p.setColor(ink2);
        c.drawLine(x, py0, x, py1, p);
        fill.setColor(surface);
        c.drawCircle(x, yy, 6 * dp, fill);
        fill.setColor(series);
        c.drawCircle(x, yy, 4 * dp, fill);
        small(ink, Paint.Align.RIGHT);
        c.drawText(String.format(Locale.ROOT, fmt, i * xStep, y[i]), getWidth() - 14 * dp, 22 * dp, text);
    }

    private void empty(Canvas c, String why) {
        small(ink2, Paint.Align.CENTER);
        c.drawText(why, getWidth() / 2f, getHeight() / 2f, text);
    }

    /** The fitted straight line over x from..to, dashed, with its result named at the top left of the plot. */
    private void fitLine(Canvas c, double from, double to, double slope, double offset, String name) {
        Path p = new Path();
        p.moveTo(sx(from), sy(slope * from + offset));
        p.lineTo(sx(to), sy(slope * to + offset));
        c.drawPath(p, ref);
        small(ink, Paint.Align.LEFT);
        c.drawText(name, px0 + 8 * dp, py0 + 14 * dp, text);
    }

    private void drawDivergence(Canvas c) {
        Chaos ch = a.chaos;
        title(c, "Divergence of neighbouring orbits");
        if (ch == null) { empty(c, "The series is too short"); return; }
        double step = intervalMs > 0 ? intervalMs / 1000.0 : 1, lo = Double.MAX_VALUE, hi = -Double.MAX_VALUE;
        for (double v : ch.divergence) if (!Double.isNaN(v)) { lo = Math.min(lo, v); hi = Math.max(hi, v); }
        if (!(hi > lo)) { empty(c, "No pair of neighbours moves apart"); return; }
        frame(c, 0, (ch.divergence.length - 1) * step, Math.floor(lo), Math.ceil(hi),
                intervalMs > 0 ? "time, s" : "readings", "mean ln distance", false, false);
        polyline(c, ch.divergence, step);
        if (!Double.isNaN(ch.lyapunov))
            fitLine(c, ch.fitFrom * step, ch.fitTo * step, ch.lyapunov / step, ch.lyapunovOffset,
                    String.format(Locale.ROOT, intervalMs > 0 ? "slope %.2f per second" : "slope %.4f per reading", ch.lyapunov / step));
    }

    private void drawCorrelation(Canvas c) {
        Chaos ch = a.chaos;
        title(c, "Correlation sum");
        if (ch == null || ch.logR.length < 2) { empty(c, ch == null ? "The series is too short" : "All readings are the same"); return; }
        int n = ch.logR.length;
        frame(c, Math.floor(ch.logR[0]), Math.ceil(ch.logR[n - 1]), Math.floor(ch.logC[0]), 0,
                "ln r (r in dB)", "ln C(r)", false, true);
        Path p = new Path();
        for (int i = 0; i < n; i++) {
            if (i == 0) p.moveTo(sx(ch.logR[0]), sy(ch.logC[0])); else p.lineTo(sx(ch.logR[i]), sy(ch.logC[i]));
        }
        line.setStrokeWidth(2 * dp);
        line.setAlpha(255);
        c.drawPath(p, line);
        for (int i = 0; i < n; i++) {
            fill.setColor(surface);
            c.drawCircle(sx(ch.logR[i]), sy(ch.logC[i]), 5 * dp, fill);
            fill.setColor(series);
            c.drawCircle(sx(ch.logR[i]), sy(ch.logC[i]), 3.5f * dp, fill);
        }
        if (!Double.isNaN(ch.dimension))
            fitLine(c, ch.logR[ch.dimFrom], ch.logR[ch.dimTo], ch.dimension, ch.dimensionOffset,
                    String.format(Locale.ROOT, "slope %.2f", ch.dimension));
        else { small(ink, Paint.Align.LEFT); c.drawText("no steady slope to fit", px0 + 8 * dp, py0 + 14 * dp, text); }
    }

    /** How often each level was read, as bars, and the normal distribution of the same mean and deviation. */
    private void drawHistogram(Canvas c) {
        org.galtzagorriak.zarata.core.Stats s = a.stats;
        title(c, "Distribution of the readings");
        if (s == null || s.counts.length < 2) { empty(c, "All readings are the same"); return; }
        int bins = s.counts.length;
        double top = 0, h = s.binStep;
        for (int i = 0; i < bins; i++) top = Math.max(top, s.counts[i]);
        double peak = s.sd > 0 ? s.n * h / (s.sd * Math.sqrt(2 * Math.PI)) : 0;
        frame(c, s.binFirst - h, s.binFirst + bins * h, 0, Math.max(top, peak) * 1.1, "RSSI, dBm", "readings", false, false);
        float gap = sx(h) - sx(0) > 6 * dp ? dp : 0, r = Math.min(4 * dp, (sx(h) - sx(0)) / 2 - gap);
        for (int i = 0; i < bins; i++) {
            if (s.counts[i] == 0) continue;
            double mid = s.binFirst + i * h;
            float y = Math.min(sy(s.counts[i]), py1 - 1);
            fill.setColor(series);
            if (r > dp) c.drawRoundRect(new RectF(sx(mid - h / 2) + gap, y, sx(mid + h / 2) - gap, py1 + r), r, r, fill);
            else c.drawRect(sx(mid - h / 2) + gap, y, sx(mid + h / 2) - gap, py1, fill);
        }
        fill.setColor(surface);		// the bars' feet stay square on the baseline
        c.drawRect(px0, py1, px1, py1 + 5 * dp, fill);
        c.drawLine(px0, py1, px1, py1, hair);
        small(ink2, Paint.Align.CENTER);
        for (double t : Analysis.ticks(dx0, dx1, 5)) c.drawText(Analysis.label(t), sx(t), py1 + 14 * dp, text);
        if (s.sd > 0) {
            Path p = new Path();
            for (int k = 0; k <= 120; k++) {
                double v = dx0 + (dx1 - dx0) * k / 120, z = (v - s.mean) / s.sd;
                float y = sy(peak * Math.exp(-z * z / 2));
                if (k == 0) p.moveTo(sx(v), y); else p.lineTo(sx(v), y);
            }
            c.drawPath(p, ref);
            small(ink, Paint.Align.RIGHT);
            c.drawText("dashed: normal, same mean and deviation", px1 - 2 * dp, py0 + 12 * dp, text);
        }
    }

    @Override protected void onDraw(Canvas c) {
        c.drawColor(surface);
        if (a == null) {
            small(ink2, Paint.Align.CENTER);
            c.drawText("No analysis yet", getWidth() / 2f, getHeight() / 2f, text);
            return;
        }
        switch (kind) {
        case SERIES: {
            boolean timed = intervalMs > 0;
            double step = timed ? intervalMs / 1000.0 : 1;
            title(c, "Signal strength over time");
            frame(c, 0, (a.x.length - 1) * step, Math.floor(a.min - 1), Math.ceil(a.max + 1),
                    timed ? "time, s" : "reading", "RSSI, dBm", false, false);
            polyline(c, a.x, step);
            readout(c, a.x, step, timed ? "%.1f s: %.0f dBm" : "%.0f: %.0f dBm");
            break;
        }
        case DELAY: {
            double top = 0;
            for (double v : a.delayCurve) top = Math.max(top, v);
            title(c, a.byMi ? "Mutual information by delay" : "Autocorrelation by delay");
            double low = 0;
            for (double v : a.delayCurve) low = Math.min(low, v);
            frame(c, 0, a.delayCurve.length - 1, low, top * 1.05, "delay, readings", a.byMi ? "nats" : "correlation", false, false);
            polyline(c, a.delayCurve, 1);
            if (!a.byMi) reference(c, false, 1 / Math.E, "1/e");
            reference(c, true, a.tau, "delay " + a.tau);
            readout(c, a.delayCurve, 1, a.byMi ? "delay %.0f: %.3f nats" : "delay %.0f: %.3f");
            break;
        }
        case CONTINUITY: {
            title(c, "PECUZAL: continuity statistic by delay, first cycle");
            if (a.pecuzal == null || a.pecuzal.continuity.length == 0) {
                small(ink2, Paint.Align.CENTER);
                c.drawText("Too few readings for PECUZAL", getWidth() / 2f, getHeight() / 2f, text);
                break;
            }
            double[] eps = a.pecuzal.continuity[0];
            double top = 0;
            for (double v : eps) top = Math.max(top, v);
            frame(c, 0, eps.length - 1, 0, top * 1.12, "delay, readings", "mean \u03b5\u2605, standard deviations", false, false);
            polyline(c, eps, 1);
            // the delays it chose, in the order it chose them
            for (int k = 1; k < a.pecuzal.delays.length; k++) reference(c, true, a.pecuzal.delays[k], k + ": " + a.pecuzal.delays[k]);
            if (a.pecuzal.delays.length == 1) {
                small(ink2, Paint.Align.RIGHT);
                c.drawText("no delay lowers L enough: the series looks like noise to PECUZAL", px1, py0 + 14 * dp, text);
            }
            readout(c, eps, 1, "delay %.0f: %.3f");
            break;
        }
        case FNN: {
            title(c, "False nearest neighbours by dimension");
            frame(c, 0.4, Analysis.MAX_DIM + 0.6, 0, 100, "embedding dimension", "% false", false, false);
            float half = Math.min(18 * dp, (sx(2) - sx(1)) / 2 - dp), r = 4 * dp;
            for (int m = 1; m <= Analysis.MAX_DIM; m++) {
                double f = a.fnn[m - 1];
                if (Double.isNaN(f)) continue;
                float top = Math.min(sy(f * 100), py1 - 1);
                fill.setColor(series);
                // rounded at the data end only: the foot stays square on the baseline
                c.drawRoundRect(new RectF(sx(m) - half, top, sx(m) + half, py1 + r), r, r, fill);
                fill.setColor(surface);
                c.drawRect(sx(m) - half - 1, py1, sx(m) + half + 1, py1 + r + 1, fill);
                if (m == a.dim) {
                    small(ink, Paint.Align.CENTER);
                    c.drawText(String.format(Locale.ROOT, "%.0f %%", f * 100), sx(m), top - 6 * dp, text);
                }
            }
            c.drawLine(px0, py1, px1, py1, hair);
            reference(c, false, Analysis.FNN_THRESHOLD * 100, "10 % limit");
            break;
        }
        case PORTRAIT: {
            title(c, "Delay portrait");
            double lo = Math.floor(a.min - 1), hi = Math.ceil(a.max + 1);
            frame(c, lo, hi, lo, hi, "x(t), dBm", "x(t + " + a.tau + "), dBm", true, true);
            line.setStrokeWidth(1.2f * dp);
            line.setAlpha(a.orbit.length > 1500 ? 120 : 190);	// overlaps add up: the dense parts come out stronger
            Path p = new Path();
            for (int i = 0; i < a.orbit.length; i++) {
                if (i == 0) p.moveTo(sx(a.orbit[0][0]), sy(a.orbit[0][1]));
                else p.lineTo(sx(a.orbit[i][0]), sy(a.orbit[i][1]));
            }
            c.drawPath(p, line);
            break;
        }
        case HISTOGRAM: {
            drawHistogram(c);
            break;
        }
        case DIVERGENCE: {
            drawDivergence(c);
            break;
        }
        case CORRELATION: {
            drawCorrelation(c);
            break;
        }
        default: {
            title(c, "Recurrence plot");
            int n = a.recurrence.length;
            double span = intervalMs > 0 ? (a.x.length - 1) * intervalMs / 1000.0 : a.x.length - 1;
            frame(c, 0, span, 0, span, intervalMs > 0 ? "time, s" : "reading", intervalMs > 0 ? "time, s" : "reading", true, false);
            if (rec != null) {
                Paint nearest = new Paint();
                nearest.setFilterBitmap(n > px1 - px0);
                c.drawBitmap(rec, null, new RectF(px0, py0, px1, py1), nearest);
            }
            break;
        }
        }
    }
}
