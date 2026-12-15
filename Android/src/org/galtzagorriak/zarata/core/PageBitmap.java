package org.galtzagorriak.zarata.core;

/**
 * 128x64 1-bit picture in the Flipper's page layout: 8 pages of 128 bytes,
 * a byte is 8 vertical pixels of one column, bit 0 the top pixel of the page.
 * The bit order is the one assumption to confirm on the device; LSB_TOP
 * flips it in one place.
 */
public final class PageBitmap {
    public static final int BYTES = ZarataGatt.SCREEN_W * ZarataGatt.SCREEN_H / 8;
    private static final boolean LSB_TOP = true;
    public final byte[] data = new byte[BYTES];

    private static boolean inside(int x, int y) {
        return x >= 0 && x < ZarataGatt.SCREEN_W && y >= 0 && y < ZarataGatt.SCREEN_H;
    }

    private static int mask(int y) { return 1 << (LSB_TOP ? y % 8 : 7 - y % 8); }

    public void set(int x, int y) {
        if (inside(x, y)) data[(y / 8) * ZarataGatt.SCREEN_W + x] |= (byte) mask(y);
    }

    public boolean get(int x, int y) {
        return inside(x, y) && (data[(y / 8) * ZarataGatt.SCREEN_W + x] & mask(y)) != 0;
    }

    public boolean isEmpty() {
        for (byte b : data) if (b != 0) return false;
        return true;
    }

    public void line(int x0, int y0, int x1, int y1) {
        int dx = Math.abs(x1 - x0), dy = -Math.abs(y1 - y0);
        int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
        for (;;) {
            set(x0, y0);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
}
