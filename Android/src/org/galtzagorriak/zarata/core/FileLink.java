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
 */
public final class FileLink {
    /** The longest path of a request: a request is one value of the link. */
    public static final int MAX_PATH = ZarataGatt.SHOW_CHUNK - 2;
    public static final int MORE = 0, LISTED = 1, FETCHED = 2, FAILED = 3;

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

    private FileLink(boolean listing) { this.listing = listing; }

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
        case 'Z':
            status = r.length > 1 ? r[1] & 0xFF : 0;
            if (status != 0) return FAILED;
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
        case 2: return "no such file";
        case 13: return "not allowed (refused on the Flipper, or not this user's to read)";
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
