package org.galtzagorriak.zarata.core;

import java.util.ArrayList;
import java.util.List;

/**
 * The clock channel of the phone link (docs/PROTOCOL.md) and the log of what it measured. 'Q' asks
 * the Flipper's time: it answers 'T' seconds (u32 LE, since 1970) at the moment its second changes,
 * so the phone knows the Flipper's clock to the link's delay, not to a whole second. 'S' seconds
 * sets the clock; 'Z' status answers. The difference of the two clocks, measured now and then,
 * gives the drift of the Flipper's clock.
 */
public final class ClockLink {
    public static final int CH = 7, MAX_ENTRIES = 200;
    /** A drift beyond this between two measurements is no drift: the clock was set meanwhile. */
    public static final double MAX_PPM = 500;
    /** One step of the Flipper's `rtc cal`, in parts per million. */
    public static final double CAL_STEP_PPM = 0.954;

    /** A measurement: the phone's time, the Flipper's clock minus the phone's, and whether a new count starts here. */
    public static final class Entry {
        public final long atMs, offsetMs;
        public final boolean base;
        Entry(long atMs, long offsetMs, boolean base) { this.atMs = atMs; this.offsetMs = offsetMs; this.base = base; }
    }

    public final List<Entry> entries = new ArrayList<>();

    public static byte[] ask() { return new byte[] { 'Q' }; }

    /** The request that sets the Flipper's clock to the whole second nearest to a time of the phone. */
    public static byte[] set(long phoneMs) {
        long s = (phoneMs + 500) / 1000;
        return new byte[] { 'S', (byte) s, (byte) (s >> 8), (byte) (s >> 16), (byte) (s >> 24) };
    }

    /** The seconds a 'T' record tells, -1 for another record. */
    public static long told(byte[] r) {
        if (r.length != 5 || r[0] != 'T') return -1;
        return (r[1] & 0xFFL) | (r[2] & 0xFFL) << 8 | (r[3] & 0xFFL) << 16 | (r[4] & 0xFFL) << 24;
    }

    /** The status a 'Z' record tells, -1 for another record. */
    public static int status(byte[] r) { return r.length == 2 && r[0] == 'Z' ? r[1] & 0xFF : -1; }

    /**
     * Adds a measurement: the Flipper said seconds, and that arrived at phoneMs. afterSet marks
     * the first one after the phone set the clock. A jump no drift explains starts a new count too.
     */
    public Entry add(long seconds, long phoneMs, boolean afterSet) {
        long offset = seconds * 1000 - phoneMs;
        boolean base = afterSet || entries.isEmpty();
        if (!base) {
            Entry last = entries.get(entries.size() - 1);
            long dt = phoneMs - last.atMs;
            // a second of slack: the delay of the link is not the same each time
            if (dt <= 0 || Math.abs(offset - last.offsetMs) > 1000 + dt * MAX_PPM / 1e6) base = true;
        }
        Entry e = new Entry(phoneMs, offset, base);
        entries.add(e);
        while (entries.size() > MAX_ENTRIES) entries.remove(0);
        return e;
    }

    /** Where the count that the last measurement belongs to began, null with no measurement. */
    public Entry since() {
        for (int i = entries.size() - 1; i >= 0; i--) if (entries.get(i).base || i == 0) return entries.get(i);
        return null;
    }

    /**
     * The drift of the Flipper's clock in parts per million, + when it runs fast: from the start of
     * the count to the last measurement. NaN before the two are minSpanMs apart.
     */
    public double driftPpm(long minSpanMs) {
        Entry from = since();
        if (from == null) return Double.NaN;
        Entry to = entries.get(entries.size() - 1);
        long dt = to.atMs - from.atMs;
        if (to == from || dt < minSpanMs || dt <= 0) return Double.NaN;
        return (to.offsetMs - from.offsetMs) * 1e6 / dt;
    }

    /** The log as one line of text, to keep between runs of the app. */
    public String save() {
        StringBuilder s = new StringBuilder();
        for (Entry e : entries) s.append(e.atMs).append(',').append(e.offsetMs).append(',').append(e.base ? 1 : 0).append(';');
        return s.toString();
    }

    /** The log from its line of text; what does not read is left out. */
    public static ClockLink load(String text) {
        ClockLink c = new ClockLink();
        if (text == null) return c;
        for (String part : text.split(";")) {
            String[] w = part.split(",");
            if (w.length != 3) continue;
            try {
                c.entries.add(new Entry(Long.parseLong(w[0]), Long.parseLong(w[1]), w[2].equals("1")));
            } catch (NumberFormatException e) { /* left out */ }
        }
        return c;
    }
}
