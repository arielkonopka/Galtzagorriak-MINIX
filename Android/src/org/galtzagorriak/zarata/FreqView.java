package org.galtzagorriak.zarata;

import android.content.Context;
import android.content.res.Configuration;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;

import org.galtzagorriak.zarata.core.Bands;

/**
 * The frequency chooser: the three ranges the Flipper's radio can listen
 * on as three bars on one line, and a marker that is dragged along them.
 * There is nothing between the bars to choose.
 */
final class FreqView extends View {
    private final float dp;
    private final int ink2, track, series, surface;
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG), text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private long hz = 433_920_000L;
    private Runnable changed;

    FreqView(Context c) {
        super(c);
        dp = c.getResources().getDisplayMetrics().density;
        boolean dark = (c.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK)
                == Configuration.UI_MODE_NIGHT_YES;
        surface = dark ? 0xFF191919 : 0xFFFFFFFF;
        ink2 = dark ? 0xFF9C9C9C : 0xFF666666;
        track = dark ? 0xFF3A3A3A : 0xFFD9D9D9;
        series = dark ? 0xFF338CED : 0xFF257DE0;
        text.setTextSize(11 * dp);
    }

    long hz() { return hz; }

    void set(long f) {
        hz = Bands.nearest(f);
        invalidate();
        if (changed != null) changed.run();
    }

    void onChange(Runnable r) { changed = r; }

    private float x0() { return 18 * dp; }
    private float x1() { return getWidth() - 18 * dp; }

    @Override protected void onMeasure(int w, int h) {
        setMeasuredDimension(MeasureSpec.getSize(w), (int) (62 * dp));
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
        case MotionEvent.ACTION_DOWN:
        case MotionEvent.ACTION_MOVE:
            getParent().requestDisallowInterceptTouchEvent(true);
            set(Bands.at((e.getX() - x0()) / Math.max(1, x1() - x0())));
            return true;
        case MotionEvent.ACTION_UP:
        case MotionEvent.ACTION_CANCEL:
            getParent().requestDisallowInterceptTouchEvent(false);
            return true;
        default:
            return true;
        }
    }

    @Override protected void onDraw(Canvas c) {
        c.drawColor(surface);
        float a = x0(), w = x1() - x0(), y = 24 * dp, h = 8 * dp;
        for (int i = 0; i < Bands.RANGES.length; i++) {
            float l = a + (float) Bands.start(i) * w, r = a + (float) Bands.end(i) * w;
            p.setColor(track);
            c.drawRoundRect(l, y - h / 2, r, y + h / 2, h / 2, h / 2, p);
            text.setColor(ink2);
            String lo = Long.toString(Bands.RANGES[i][0] / 1_000_000), hi = Long.toString(Bands.RANGES[i][1] / 1_000_000);
            text.setTextAlign(Paint.Align.LEFT);
            c.drawText(lo, l, y + 28 * dp, text);
            text.setTextAlign(Paint.Align.RIGHT);
            c.drawText(hi, r, y + 28 * dp, text);
        }
        float x = a + (float) Bands.place(hz) * w;
        p.setColor(surface);
        c.drawCircle(x, y, 12 * dp, p);		// a ring of the surface around the marker
        p.setColor(series);
        c.drawCircle(x, y, 10 * dp, p);
    }
}
