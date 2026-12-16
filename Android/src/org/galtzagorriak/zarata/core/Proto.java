package org.galtzagorriak.zarata.core;

import java.util.ArrayList;
import java.util.List;

/** The bytes of the CONTROL and SHOW characteristics (see docs/PROTOCOL.md). */
public final class Proto {
    public static final int SHOW_CLEAR = 0x00, SHOW_POINTS = 0x01, SHOW_BITMAP = 0x02,
            SHOW_HINT = 0x03, SHOW_PRESENT = 0x04;

    private Proto() {}

    // --- CONTROL ---
    public static byte[] start(long freqHz) { return cmd32(0x01, freqHz); }
    public static byte[] stop() { return new byte[] { 0x02 }; }
    public static byte[] resume(long offset) { return cmd32(0x03, offset); }

    private static byte[] cmd32(int op, long v) {
        return new byte[] { (byte) op, (byte) v, (byte) (v >> 8), (byte) (v >> 16), (byte) (v >> 24) };
    }

    // --- SHOW (write without response) ---
    public static byte[] clear() { return new byte[] { SHOW_CLEAR }; }
    public static byte[] present() { return new byte[] { SHOW_PRESENT }; }

    /** Text for the hint line; non-ASCII becomes '?', cut to 20 characters. */
    public static byte[] hint(String text) {
        int n = Math.min(text.length(), ZarataGatt.HINT_MAX);
        byte[] out = new byte[1 + n];
        out[0] = SHOW_HINT;
        for (int i = 0; i < n; i++) {
            char c = text.charAt(i);
            out[1 + i] = (byte) (c >= 32 && c <= 126 ? c : '?');
        }
        return out;
    }

    /** Point pairs (x0, y0, x1, y1, ...), maxPerWrite points a write. Points outside 128x64 are dropped. */
    public static List<byte[]> points(int[] xy, int maxPerWrite) {
        List<byte[]> out = new ArrayList<>();
        byte[] cur = new byte[1 + 2 * maxPerWrite];
        int n = 0;
        for (int i = 0; i + 1 < xy.length; i += 2) {
            int x = xy[i], y = xy[i + 1];
            if (x < 0 || x >= ZarataGatt.SCREEN_W || y < 0 || y >= ZarataGatt.SCREEN_H) continue;
            cur[1 + 2 * n] = (byte) x;
            cur[2 + 2 * n] = (byte) y;
            if (++n == maxPerWrite) { out.add(pointsFrame(cur, n)); n = 0; }
        }
        if (n > 0) out.add(pointsFrame(cur, n));
        return out;
    }

    private static byte[] pointsFrame(byte[] cur, int n) {
        byte[] f = new byte[1 + 2 * n];
        System.arraycopy(cur, 0, f, 0, f.length);
        f[0] = SHOW_POINTS;
        return f;
    }

    /**
     * A full 1024-byte page-layout bitmap (see PageBitmap) as writes of
     * "02 offset_u16_le bytes..." with at most chunk data bytes each.
     * chunk must fit the MTU: MTU - 3 (ATT) - 3 (header).
     */
    public static List<byte[]> bitmap(byte[] page, int chunk) {
        if (page.length != PageBitmap.BYTES) throw new IllegalArgumentException("bitmap must be " + PageBitmap.BYTES + " bytes");
        if (chunk < 1 || chunk > 241) throw new IllegalArgumentException("chunk");
        List<byte[]> out = new ArrayList<>();
        for (int off = 0; off < page.length; off += chunk) {
            int n = Math.min(chunk, page.length - off);
            byte[] f = new byte[3 + n];
            f[0] = SHOW_BITMAP;
            f[1] = (byte) off;
            f[2] = (byte) (off >> 8);
            System.arraycopy(page, off, f, 3, n);
            out.add(f);
        }
        return out;
    }

    /** Whole picture: clear, bitmap chunks, the hint if not null, present. */
    public static List<byte[]> picture(byte[] page, String hint, int chunk) {
        List<byte[]> out = new ArrayList<>();
        out.add(clear());
        out.addAll(bitmap(page, chunk));
        if (hint != null) out.add(hint(hint));
        out.add(present());
        return out;
    }

    static long u32(byte[] b, int off) {
        return (b[off] & 0xFFL) | (b[off + 1] & 0xFFL) << 8 | (b[off + 2] & 0xFFL) << 16 | (b[off + 3] & 0xFFL) << 24;
    }

    static int u16(byte[] b, int off) {
        return (b[off] & 0xFF) | (b[off + 1] & 0xFF) << 8;
    }
}
