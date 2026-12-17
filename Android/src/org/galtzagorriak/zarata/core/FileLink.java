package org.galtzagorriak.zarata.core;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * The files channel of the phone link (docs/PROTOCOL.md): one request at a time, and the records
 * the Flipper answers with. A request is 'L' path (list a directory), 'G' path (send a file) or
 * 'X' (stop). The answer is 'E' kind, size u32 LE, name for each entry, or 'I' size u32 LE and
 * 'D' bytes for a file, and then 'Z' status (0, or the Flipper's errno).
 * 'P' path gives the Flipper a file: after its 'A' count (u32 LE: the bytes it has taken, 0 at
 * first) the phone sends 'W' bytes, never more than WINDOW ahead of the last count, then
 * 'C' size; 'Z' status says whether the file was kept.
 */
public final class FileLink {
    /** The longest path of a request: a request is one value of the link. */
    public static final int MAX_PATH = ZarataGatt.SHOW_CHUNK - 2;
    public static final int MORE = 0, LISTED = 1, FETCHED = 2, FAILED = 3, STORED = 4;
    /** The bytes of a file that may be on their way to the Flipper, not yet counted by it. */
    public static final int WINDOW = 8 * (ZarataGatt.SHOW_CHUNK - 2);

    public static final class Entry {
        public final boolean dir;
        public final long size;
        public final String name;
        Entry(boolean dir, long size, String name) { this.dir = dir; this.size = size; this.name = name; }
    }

    public final List<Entry> entries = new ArrayList<>();
    public final ByteArrayOutputStream data = new ByteArrayOutputStream();
    /** The size the Flipper named for the file, -1 before it did. */
    public long size = -1;
    /** The Flipper's errno when feed() said FAILED; -1 for a file that came short. */
    public int status;
    private final boolean listing;
    /** A file for the Flipper: its bytes, how many were sent and how many the Flipper counted. */
    private final byte[] give;
    private int sent, taken = -1;
    private boolean closed;

    private FileLink(boolean listing) { this(listing, null); }
    private FileLink(boolean listing, byte[] give) { this.listing = listing; this.give = give; }

    /** The job of giving the Flipper a file of these bytes; put(path) is its request. */
    public static FileLink storing(byte[] bytes) { return new FileLink(false, bytes.clone()); }

    public static byte[] put(String path) {
        byte[] r = request(false, path);
        if (r != null) r[0] = 'P';
        return r;
    }

    /** How many bytes the Flipper has counted, -1 before it opened the file. */
    public int taken() { return taken; }

    /** The next record to send for a file being given, null when there is none to send now. */
    public byte[] next() {
        if (give == null || taken < 0 || closed) return null;
        if (sent < give.length) {
            if (sent - taken >= WINDOW) return null;
            int n = Math.min(ZarataGatt.SHOW_CHUNK - 2, give.length - sent);
            byte[] r = new byte[1 + n];
            r[0] = 'W';
            System.arraycopy(give, sent, r, 1, n);
            sent += n;
            return r;
        }
        if (taken < give.length) return null;
        closed = true;
        int s = give.length;
        return new byte[] { 'C', (byte) s, (byte) (s >> 8), (byte) (s >> 16), (byte) (s >> 24) };
    }

    public static FileLink listing() { return new FileLink(true); }
    public static FileLink fetching() { return new FileLink(false); }

    /** The request for a path, null when the path is too long for one. */
    public static byte[] request(boolean list, String path) {
        byte[] p = path.getBytes(StandardCharsets.UTF_8);
        if (p.length == 0 || p.length > MAX_PATH) return null;
        byte[] r = new byte[1 + p.length];
        r[0] = (byte) (list ? 'L' : 'G');
        System.arraycopy(p, 0, r, 1, p.length);
        return r;
    }

    public static byte[] stop() { return new byte[] { 'X' }; }

    private static long u32(byte[] b, int at) {
        return (b[at] & 0xFFL) | (b[at + 1] & 0xFFL) << 8 | (b[at + 2] & 0xFFL) << 16 | (b[at + 3] & 0xFFL) << 24;
    }

    /** Takes one record of the channel; MORE until the answer is whole. */
    public int feed(byte[] r) {
        if (r.length == 0) return MORE;
        switch (r[0]) {
        case 'E':
            if (listing && r.length > 6)
                entries.add(new Entry(r[1] == 'd', u32(r, 2), new String(r, 6, r.length - 6, StandardCharsets.UTF_8)));
            return MORE;
        case 'I':
            if (!listing && r.length == 5) size = u32(r, 1);
            return MORE;
        case 'D':
            if (!listing) data.write(r, 1, r.length - 1);
            return MORE;
        case 'A':
            if (give != null && r.length == 5) taken = (int) Math.min(u32(r, 1), give.length);
            return MORE;
        case 'Z':
            status = r.length > 1 ? r[1] & 0xFF : 0;
            if (status != 0) return FAILED;
            if (give != null) {
                if (closed) return STORED;
                status = -1;
                return FAILED;
            }
            if (listing) return LISTED;
            if (size != data.size()) { status = -1; return FAILED; }
            return FETCHED;
        default:
            return MORE;
        }
    }

    /** Why a request failed, in words. */
    public static String why(int status) {
        switch (status) {
        case -1: return "the file came short";
        case 5: return "the file did not arrive whole";
        case 28: return "no room on the card";
        case 2: return "no such file";
        case 13: return "not allowed (refused on the Flipper, or not this user's)";
        case 20: return "not a directory";
        case 21: return "a directory";
        default: return "error " + status;
        }
    }

    /** The directory above a path. */
    public static String parent(String path) {
        int i = path.lastIndexOf('/');
        return i <= 0 ? "/" : path.substring(0, i);
    }

    public static String join(String dir, String name) {
        return dir.endsWith("/") ? dir + name : dir + "/" + name;
    }
}
