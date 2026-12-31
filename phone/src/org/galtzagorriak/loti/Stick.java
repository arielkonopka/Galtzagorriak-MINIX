// SPDX-License-Identifier: GPL-3.0-or-later
package org.galtzagorriak.loti;

/**
 * A stick without a place of its own: where a finger comes down is its middle, and
 * it leans to where the finger goes from there.  It leans no farther than its reach:
 * a finger that goes on takes the middle along, so the way back is never longer.
 */
final class Stick {
    /** Leaning all the way (engine/touch.h, STICK_FULL). */
    static final int FULL = 31;

    private int pointer = -1;
    private float midX;
    private float midY;
    private float x;
    private float y;
    private int dx;
    private int dy;

    boolean held() {
        return pointer >= 0;
    }

    boolean heldBy(int id) {
        return pointer >= 0 && pointer == id;
    }

    /** So far that the engine may do something for it (engine/touch.c, RESTS). */
    boolean leans() {
        return pointer >= 0 && dx * dx + dy * dy >= 8 * 8;
    }

    int pointer() {
        return pointer;
    }

    void down(int id, float atX, float atY) {
        pointer = id;
        midX = atX;
        midY = atY;
        x = atX;
        y = atY;
        dx = 0;
        dy = 0;
    }

    /** The finger is there now; does it lean another way than before? */
    boolean move(float toX, float toY, float reach) {
        float far = (float) Math.hypot(toX - midX, toY - midY);
        if (far > reach) {
            midX = toX - (toX - midX) * reach / far;
            midY = toY - (toY - midY) * reach / far;
        }
        x = toX;
        y = toY;
        int nx = lean(x - midX, reach);
        int ny = lean(y - midY, reach);
        boolean other = nx != dx || ny != dy;
        dx = nx;
        dy = ny;
        return other;
    }

    private static int lean(float by, float reach) {
        return Math.max(-FULL, Math.min(FULL, Math.round(by * FULL / reach)));
    }

    /** The finger lifts; did the stick lean? */
    boolean up() {
        boolean leant = dx != 0 || dy != 0;
        pointer = -1;
        dx = 0;
        dy = 0;
        return leant;
    }

    int dx() {
        return dx;
    }

    int dy() {
        return dy;
    }

    float midX() {
        return midX;
    }

    float midY() {
        return midY;
    }

    float x() {
        return x;
    }

    float y() {
        return y;
    }
}
