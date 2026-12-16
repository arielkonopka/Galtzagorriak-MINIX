package org.galtzagorriak.zarata;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.View;

import org.galtzagorriak.zarata.core.PageBitmap;
import org.galtzagorriak.zarata.core.ZarataGatt;

/** Shows the exact 128x64 picture that would be sent, scaled up, in the Flipper's colours. */
final class PicView extends View {
    private final Paint ink = new Paint();
    private PageBitmap bm;

    PicView(Context c) {
        super(c);
        ink.setColor(0xFF000000);
        setBackgroundColor(0xFFFF8C00);
    }

    void show(PageBitmap b) { bm = b; invalidate(); }

    @Override protected void onMeasure(int w, int h) {
        int width = MeasureSpec.getSize(w);
        setMeasuredDimension(width, width / 2);
    }

    @Override protected void onDraw(Canvas c) {
        if (bm == null) return;
        float s = getWidth() / (float) ZarataGatt.SCREEN_W;
        for (int y = 0; y < ZarataGatt.SCREEN_H; y++)
            for (int x = 0; x < ZarataGatt.SCREEN_W; x++)
                if (bm.get(x, y)) c.drawRect(x * s, y * s, (x + 1) * s, (y + 1) * s, ink);
    }
}
