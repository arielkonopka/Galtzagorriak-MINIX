// SPDX-License-Identifier: GPL-3.0-or-later
package org.galtzagorriak.loti;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PointF;
import android.graphics.Rect;
import android.graphics.RectF;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.View;
import java.util.Arrays;

/**
 * The screen in the colours of an 8-bit Atari, a measuring cylinder for life
 * and one for magic, OK and Back, and a stick wherever a finger comes down.  A finger
 * on the picture itself goes to the engine as well, which knows what is there.  The
 * four arrows are there only where a game wants two of them at once.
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

        /** What a finger did on the picture, at its pixel x, y. */
        void touch(int what, int x, int y);

        /** The stick leans there; its finger came down on the picture. */
        void stick(int dx, int dy, boolean onPicture);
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

    /** What a finger did, as engine/touch.h has it. */
    private static final int DOWN_THERE = 0x00;
    private static final int MOVED = 0x40;
    private static final int LIFTED = 0x80;
    private static final int GONE = 0xC0;
    private static final int RING_MS = 300;
    private static final int ARROWS = UP | DOWN | LEFT | RIGHT;
    /** How far the stick goes from its middle: in arrow buttons, and at most in dp. */
    private static final float REACH = 1.1f;
    private static final float REACH_DP = 56f;
    /** At the sides Android's Back begins with a push inwards: not here (200 dp is the most it allows). */
    private static final float EDGE_DP = 48f;
    private static final float EDGE_HIGH_DP = 200f;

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
    private int finger = -1;
    private int elsewhere;              // pointers that came down beside the buttons, a bit each
    private final Stick stick = new Stick();
    private final PointF[] rest = new PointF[32];   // where each of them came down
    private boolean arrows;
    private int pixelX;
    private int pixelY;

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

    void show(byte[] pixels, int life, int lifeMost, int magic, int magicMost,
            boolean withArrows) {
        if (arrows != withArrows) {
            arrows = withArrows;
            letGo();
            // a finger that waits where an arrow comes up is on it now
            elsewhere = finger >= 0 ? 1 << finger : 0;
            hold(arrows ? held : held & ~ARROWS);
        }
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

    /** The low ends of the screen's sides, for a thumb: no Back gesture there.  In the
     * places of the whole window, which begins before this view where a camera is. */
    void keepEdges(View window) {
        int w = window.getWidth();
        int h = window.getHeight();
        int wide = Math.round(dp(EDGE_DP));
        int top = Math.max(0, h - Math.round(dp(EDGE_HIGH_DP)));
        window.setSystemGestureExclusionRects(Arrays.asList(
                new Rect(0, top, getLeft() + wide, h),
                new Rect(getRight() - wide, top, w, h)));
    }

    private float dp(float n) {
        return n * getResources().getDisplayMetrics().density;
    }

    private float reach() {
        return Math.min(unit() * REACH, dp(REACH_DP));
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
        if (!arrows) {
            drawStick(canvas);
        }
        for (Button b : buttons) {
            if (!shown(b)) {
                continue;
            }
            paint.setColor(palette[(held & b.code) != 0 ? 0x08 : 0x04]);
            canvas.drawRoundRect(b.at, b.at.width() / 4, b.at.width() / 4, paint);
            paint.setColor(palette[0x0E]);
            paint.setTextSize(b.at.height() / 3);
            canvas.drawText(b.label, b.at.centerX(),
                    b.at.centerY() + paint.getTextSize() / 3, paint);
        }
    }

    /** The stick under the finger; at rest a pale one, where the arrows would be. */
    private void drawStick(Canvas canvas) {
        float unit = unit();
        float x = stick.held() ? stick.midX() : unit * 1.9f;
        float y = stick.held() ? stick.midY() : getHeight() - unit * 1.9f;
        float knobX = stick.held() ? stick.x() : x;
        float knobY = stick.held() ? stick.y() : y;
        paint.setColor(palette[stick.held() ? 0x0A : 0x04]);
        paint.setAlpha(stick.held() ? 0x90 : 0xFF);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(unit / 16);
        canvas.drawCircle(x, y, reach(), paint);
        paint.setStyle(Paint.Style.FILL);
        canvas.drawCircle(knobX, knobY, reach() * 0.4f, paint);
        paint.setAlpha(0xFF);
    }

    private boolean shown(Button b) {
        return arrows || (b.code & ARROWS) == 0;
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
        fingers(event);
        lean(event);
        if (action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL) {
            for (int i = 0; i < event.getPointerCount(); i++) {
                if (action == MotionEvent.ACTION_POINTER_UP && i == event.getActionIndex()) {
                    continue;
                }
                if ((elsewhere >> event.getPointerId(i) & 1) != 0) {
                    continue;           // it came down beside them, and slid here
                }
                for (Button b : buttons) {
                    if (shown(b) && b.at.contains(event.getX(i), event.getY(i))) {
                        now |= b.code;
                    }
                }
            }
        }
        if (action == MotionEvent.ACTION_POINTER_UP) {
            elsewhere &= ~(1 << event.getPointerId(event.getActionIndex()));
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            elsewhere = 0;
        }
        hold(now);
        return true;
    }

    /** The stick belongs to one finger that came down beside the buttons.  While it is in its
     * middle, another one that is pushed away from its place takes it over, and when its own
     * lifts, another one that is there. */
    private void lean(MotionEvent event) {
        int action = event.getActionMasked();
        int i = event.getActionIndex();
        int id = event.getPointerId(i);
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            if (arrows || onButton(event.getX(i), event.getY(i))) {
                return;
            }
            elsewhere |= 1 << id;
            rest[id] = new PointF(event.getX(i), event.getY(i));
            if (!stick.held()) {
                stick.down(id, event.getX(i), event.getY(i));
            }
        } else if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            letGo();
        } else if (action == MotionEvent.ACTION_POINTER_UP && stick.heldBy(id)) {
            letGo();
            for (int j = event.getPointerCount() - 1; j >= 0 && !stick.held(); j--) {
                if (j != i && (elsewhere >> event.getPointerId(j) & 1) != 0) {
                    stick.down(event.getPointerId(j), event.getX(j), event.getY(j));
                }
            }
        } else if (stick.held()) {
            follow(event);
            if (stick.leans()) {
                settle(event);
            } else if (another(event)) {
                follow(event);
            }
        }
    }

    private void follow(MotionEvent event) {
        int at = event.findPointerIndex(stick.pointer());
        if (at >= 0 && stick.move(event.getX(at), event.getY(at), reach())) {
            keys.stick(stick.dx(), stick.dy(), stick.heldBy(finger));
        }
    }

    /** While one finger steers, the places of the others are where they are now: what
     * they drift meanwhile is no push. */
    private void settle(MotionEvent event) {
        for (int j = 0; j < event.getPointerCount(); j++) {
            rest[event.getPointerId(j)] = new PointF(event.getX(j), event.getY(j));
        }
    }

    /** Give the stick to a finger that was pushed away from its place, if there is one. */
    private boolean another(MotionEvent event) {
        for (int j = 0; j < event.getPointerCount(); j++) {
            int id = event.getPointerId(j);
            boolean lifts = event.getActionMasked() == MotionEvent.ACTION_POINTER_UP
                    && j == event.getActionIndex();
            if (lifts || (elsewhere >> id & 1) == 0 || stick.heldBy(id) || rest[id] == null
                    || !Stick.pushed(event.getX(j) - rest[id].x, event.getY(j) - rest[id].y, reach())) {
                continue;
            }
            int own = event.findPointerIndex(stick.pointer());
            if (own >= 0) {         // its place is where it is now
                rest[stick.pointer()] = new PointF(event.getX(own), event.getY(own));
            }
            letGo();
            stick.down(id, rest[id].x, rest[id].y);
            return true;
        }
        return false;
    }

    private void letGo() {
        if (stick.held() && stick.up()) {
            keys.stick(0, 0, false);
        }
    }

    /** The game hears what one finger does on the picture: the last that came down. */
    private void fingers(MotionEvent event) {
        int action = event.getActionMasked();
        int i = event.getActionIndex();
        if (action == MotionEvent.ACTION_CANCEL) {
            lift(GONE);
        } else if (action == MotionEvent.ACTION_DOWN
                || action == MotionEvent.ACTION_POINTER_DOWN) {
            float x = event.getX(i);
            float y = event.getY(i);
            if (!near(x, y) || onButton(x, y)) {
                return;
            }
            lift(GONE);
            elsewhere |= 1 << event.getPointerId(i);
            finger = event.getPointerId(i);
            ringX = x;
            ringY = y;
            ringEnd = SystemClock.uptimeMillis() + RING_MS;
            pixel(x, y);
            keys.touch(DOWN_THERE, pixelX, pixelY);
        } else if (finger >= 0) {
            int at = event.findPointerIndex(finger);
            if (at >= 0 && pixel(event.getX(at), event.getY(at))) {
                keys.touch(MOVED, pixelX, pixelY);
            }
            if (action == MotionEvent.ACTION_UP
                    || action == MotionEvent.ACTION_POINTER_UP && i == at) {
                // The system took a palm's touch back, or it lifts off the picture.
                boolean gone = (event.getFlags() & MotionEvent.FLAG_CANCELED) != 0
                        || !near(event.getX(at), event.getY(at));
                lift(gone ? GONE : LIFTED);
            }
        }
    }

    /** On the picture, or so little beside it that its edge was meant. */
    private boolean near(float x, float y) {
        Rect at = frame();
        int more = at.width() / 32;
        at.inset(-more, -more);
        return at.contains((int) x, (int) y);
    }

    private void lift(int how) {
        if (finger >= 0) {
            finger = -1;
            keys.touch(how, pixelX, pixelY);
        }
    }

    private boolean onButton(float x, float y) {
        for (Button b : buttons) {
            if (shown(b) && b.at.contains(x, y)) {
                return true;
            }
        }
        return false;
    }

    /** The picture's pixel there, or the nearest one; is it a new one? */
    private boolean pixel(float x, float y) {
        Rect at = frame();
        int px = Math.floorDiv(((int) x - at.left) * Engine.W, at.width());
        int py = Math.floorDiv(((int) y - at.top) * Engine.H, at.height());
        px = Math.max(0, Math.min(Engine.W - 1, px));
        py = Math.max(0, Math.min(Engine.H - 1, py));
        boolean moved = px != pixelX || py != pixelY;
        pixelX = px;
        pixelY = py;
        return moved;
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
        lift(GONE);
        letGo();
        elsewhere = 0;
        hold(0);
    }
}
