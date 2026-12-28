// SPDX-License-Identifier: GPL-3.0-or-later
package org.galtzagorriak.loti;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;

/**
 * The screen in the colours of an 8-bit Atari, a measuring cylinder for life
 * and one for magic, and the Flipper's six buttons to touch.  A finger on the
 * picture itself goes to the engine, which knows what is there.
 */
final class GameView extends View {
    static final int UP = 0x01;
    static final int DOWN = 0x02;
    static final int LEFT = 0x04;
    static final int RIGHT = 0x08;
    static final int OK = 0x10;
    static final int BACK = 0x20;
    private static final int RED = 4;
    private static final int BLUE = 8;

    interface Keys {
        void key(int code, boolean down);

        /** A finger came down on the picture, at its pixel x, y. */
        void touch(int x, int y);
    }

    private static final class Button {
        final int code;
        final String label;
        final RectF at = new RectF();

        Button(int code, String label) {
            this.code = code;
            this.label = label;
        }
    }

    private static final int RING_MS = 300;

    /** Sideways: the room for the buttons at each side, in arrow buttons. */
    private static final float SIDE = 3.5f;

    private final Button[] buttons = {
        new Button(UP, "▲"), new Button(DOWN, "▼"), new Button(LEFT, "◀"),
        new Button(RIGHT, "▶"), new Button(OK, "OK"), new Button(BACK, "Back"),
    };
    private final int[] palette = palette();
    private final int[] argb = new int[Engine.W * Engine.H];
    private final Bitmap screen =
            Bitmap.createBitmap(Engine.W, Engine.H, Bitmap.Config.ARGB_8888);
    private final Paint paint = new Paint();
    private final Paint sharp = new Paint();
    private final Keys keys;
    private int hp;
    private int hpMost;
    private int mp;
    private int mpMost;
    private int held;
    private float ringX;
    private float ringY;
    private long ringEnd;

    GameView(Context context, Keys keys) {
        super(context);
        this.keys = keys;
        sharp.setFilterBitmap(false);
        paint.setAntiAlias(true);
        paint.setTextAlign(Paint.Align.CENTER);
        setFocusable(true);
    }

    /** Atari's sixteen hues at sixteen lights: code = hue * 16 + light. */
    private static int[] palette() {
        int[] hue = {0, 50, 30, 24, 352, 0, 0, 0, 228, 208, 0, 0, 118, 85, 0, 36};
        int[] out = new int[256];
        for (int c = 0; c < 256; c++) {
            int h = c >> 4;
            float light = 0.06f + 0.88f * (c & 15) / 15;
            float saturation = h == 0 ? 0 : h == 3 || h == 4 ? 0.72f : 0.55f;
            out[c] = hls(hue[h], light, saturation);
        }
        return out;
    }

    private static int hls(float hue, float light, float saturation) {
        float a = saturation * Math.min(light, 1 - light);
        int[] rgb = new int[3];
        int[] shift = {0, 8, 4};
        for (int i = 0; i < 3; i++) {
            float k = (shift[i] + hue / 30) % 12;
            rgb[i] = (int) (255 * (light - a * Math.max(-1, Math.min(Math.min(k - 3, 9 - k), 1))));
        }
        return Color.rgb(rgb[0], rgb[1], rgb[2]);
    }

    void show(byte[] pixels, int life, int lifeMost, int magic, int magicMost) {
        for (int i = 0; i < argb.length; i++) {
            argb[i] = palette[pixels[i] & 0xFF];
        }
        screen.setPixels(argb, 0, Engine.W, 0, 0, Engine.W, Engine.H);
        hp = life;
        hpMost = lifeMost;
        mp = magic;
        mpMost = magicMost;
        invalidate();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        float unit = unit();
        float padX = unit * 1.9f;
        float padY = h - unit * 1.9f;
        place(buttons[0], padX, padY - unit, unit);
        place(buttons[1], padX, padY + unit, unit);
        place(buttons[2], padX - unit, padY, unit);
        place(buttons[3], padX + unit, padY, unit);
        place(buttons[4], w - unit * 2.4f, padY, unit * 1.4f);
        place(buttons[5], w - unit * 0.9f, padY + unit * 1.2f, unit);
    }

    /** The width of an arrow button. */
    private float unit() {
        return Math.min(getWidth(), getHeight()) / 8f;
    }

    private static void place(Button b, float x, float y, float size) {
        b.at.set(x - size / 2, y - size / 2, x + size / 2, y + size / 2);
    }

    /** The picture's place.  Sideways: as large as fits between the buttons.
     * Upright: over the buttons, between the two cylinders. */
    private Rect frame() {
        int w = getWidth();
        int h = getHeight();
        if (w > h) {
            int side = Math.round(unit() * SIDE);
            int size = Math.max(1, Math.min((w - 2 * side) / Engine.W, h * 95 / 100 / Engine.H));
            int x = (w - Engine.W * size) / 2;
            int y = (h - Engine.H * size) / 2;
            return new Rect(x, y, x + Engine.W * size, y + Engine.H * size);
        }
        int room = Math.min(w * 8 / 10, w - 2 * Math.round(Math.min(w / 8f, h / 8f)));
        int k = Math.max(1, Math.min(room / Engine.W, h / 2 / Engine.H));
        int left = (w - Engine.W * k) / 2;
        int top = h / 8;
        return new Rect(left, top, left + Engine.W * k, top + Engine.H * k);
    }

    @Override
    protected void onDraw(Canvas canvas) {
        canvas.drawColor(palette[0x01]);
        Rect at = frame();
        canvas.drawBitmap(screen, null, at, sharp);
        if (getWidth() > getHeight()) {     // the cylinders stand over the buttons
            float unit = unit();
            Rect glass = new Rect(0, Math.round(unit * 0.4f), 0,
                    Math.round(getHeight() - unit * 4.3f));
            cylinder(canvas, unit * 1.9f, glass, unit * 0.9f, RED, hp, hpMost);
            cylinder(canvas, getWidth() - unit * 1.9f, glass, unit * 0.9f, BLUE, mp, mpMost);
        } else {
            float wide = Math.min(at.left, getWidth() / 8f) * 0.7f;
            cylinder(canvas, at.left / 2f, at, wide, RED, hp, hpMost);
            cylinder(canvas, getWidth() - at.left / 2f, at, wide, BLUE, mp, mpMost);
        }
        long left = ringEnd - SystemClock.uptimeMillis();
        if (left > 0) {
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(unit() / 12);
            paint.setColor(palette[0x0F]);
            canvas.drawCircle(ringX, ringY, unit() / 2 * (1.2f - (float) left / RING_MS), paint);
            paint.setStyle(Paint.Style.FILL);
            postInvalidateOnAnimation();
        }
        for (Button b : buttons) {
            paint.setColor(palette[(held & b.code) != 0 ? 0x08 : 0x04]);
            canvas.drawRoundRect(b.at, b.at.width() / 4, b.at.width() / 4, paint);
            paint.setColor(palette[0x0E]);
            paint.setTextSize(b.at.height() / 3);
            canvas.drawText(b.label, b.at.centerX(),
                    b.at.centerY() + paint.getTextSize() / 3, paint);
        }
    }

    /** A laboratory cylinder: a mark for every point, the liquid what is left. */
    private void cylinder(Canvas canvas, float x, Rect at, float wide, int hue, int has,
            int most) {
        if (most <= 0 || wide < 4) {
            return;
        }
        float bottom = at.bottom;
        float step = at.height() * 0.9f / most;
        paint.setColor(palette[hue << 4 | 7]);
        float level = bottom - step * Math.min(has, most);
        canvas.drawRect(x - wide / 2, level, x + wide / 2, bottom, paint);
        paint.setColor(palette[hue << 4 | 12]);
        canvas.drawRect(x - wide / 2, level, x - wide / 4, bottom, paint);
        paint.setColor(palette[0x0A]);
        paint.setStrokeWidth(Math.max(1, wide / 12));
        canvas.drawLine(x - wide / 2, at.top, x - wide / 2, bottom, paint);
        canvas.drawLine(x + wide / 2, at.top, x + wide / 2, bottom, paint);
        canvas.drawLine(x - wide / 2, bottom, x + wide / 2, bottom, paint);
        for (int i = 1; i <= most; i++) {
            float y = bottom - step * i;
            canvas.drawLine(x + wide / 2 - wide / (i % 5 == 0 ? 2 : 4), y, x + wide / 2, y,
                    paint);
        }
        paint.setTextSize(wide / 2);
        canvas.drawText(Integer.toString(has), x, bottom + wide * 0.7f, paint);
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        int now = 0;
        int action = event.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            int i = event.getActionIndex();
            finger(event.getX(i), event.getY(i));
        }
        if (action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL) {
            for (int i = 0; i < event.getPointerCount(); i++) {
                if (action == MotionEvent.ACTION_POINTER_UP && i == event.getActionIndex()) {
                    continue;
                }
                for (Button b : buttons) {
                    if (b.at.contains(event.getX(i), event.getY(i))) {
                        now |= b.code;
                    }
                }
            }
        }
        hold(now);
        return true;
    }

    /** Of a finger on the picture the game hears where; a ring shows it. */
    private void finger(float x, float y) {
        Rect at = frame();
        if (!at.contains((int) x, (int) y)) {
            return;
        }
        for (Button b : buttons) {
            if (b.at.contains(x, y)) {
                return;
            }
        }
        ringX = x;
        ringY = y;
        ringEnd = SystemClock.uptimeMillis() + RING_MS;
        keys.touch(Math.min(Engine.W - 1, ((int) x - at.left) * Engine.W / at.width()),
                Math.min(Engine.H - 1, ((int) y - at.top) * Engine.H / at.height()));
        invalidate();
    }

    /** Tell the game which buttons went down and up. */
    private void hold(int now) {
        for (Button b : buttons) {
            if (((now ^ held) & b.code) != 0) {
                keys.key(b.code, (now & b.code) != 0);
            }
        }
        held = now;
        invalidate();
    }

    /** The fingers are gone with the window. */
    void release() {
        hold(0);
    }
}
