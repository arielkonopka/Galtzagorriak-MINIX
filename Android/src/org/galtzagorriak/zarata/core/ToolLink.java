package org.galtzagorriak.zarata.core;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * The tools channel of the phone link (docs/PROTOCOL.md): the phone asks the Flipper to run one of
 * its readers' commands (rfid, ikey, ir, gpio) and gets what the command prints. A request is
 * 'R' and the command line (words parted by single spaces, no quoting), or 'X' (stop it). The
 * answer is 'O' bytes as the command prints them, then 'Z' and its exit status;
 * 'S' before them says that the command has started.
 */
public final class ToolLink {
    /** The longest command line: a request is one value of the link. */
    public static final int MAX_LINE = ZarataGatt.SHOW_CHUNK - 2;
    public static final int MORE = 0, DONE = 1;
    /** Statuses the Flipper's side gives itself. */
    public static final int REFUSED = 13, BUSY = 16, NOT_A_TOOL = 126, STOPPED = 255;

    private final ByteArrayOutputStream out = new ByteArrayOutputStream();
    /** The command's exit status once feed() said DONE. */
    public int status;
    /** The Flipper has answered: the command runs there, or has ended. */
    public boolean started;
    private boolean ran;		// 'S' came: the command itself runs

    /** The request for a command line, null when it is empty or too long for one. */
    public static byte[] request(String line) {
        byte[] p = line.getBytes(StandardCharsets.UTF_8);
        if (p.length == 0 || p.length > MAX_LINE) return null;
        byte[] r = new byte[1 + p.length];
        r[0] = 'R';
        System.arraycopy(p, 0, r, 1, p.length);
        return r;
    }

    public static byte[] stop() { return new byte[] { 'X' }; }

    /** Whether a name can be a word of a command line: the Flipper parts words at spaces only. */
    public static boolean word(String s) {
        if (s.isEmpty() || s.charAt(0) == '-') return false;
        for (int i = 0; i < s.length(); i++) if (s.charAt(i) <= ' ' || s.charAt(i) == 127) return false;
        return true;
    }

    /** A file as a tool is to be given it: tools start in the user's home, so a path there is said from it. */
    public static String arg(String path) {
        String home = "/home/flipper/";
        return path.startsWith(home) && path.length() > home.length() ? path.substring(home.length()) : path;
    }

    /** Takes one record of the channel; MORE until the command ended. */
    public int feed(byte[] r) {
        if (r.length == 0) return MORE;
        if (r[0] == 'S') ran = true;
        // the end of a command given up before this one: a stop is only told of one that started
        if (r[0] == 'Z' && r.length > 1 && (r[1] & 0xFF) == STOPPED && !ran) return MORE;
        started = true;
        if (r[0] == 'O') out.write(r, 1, r.length - 1);
        if (r[0] != 'Z') return MORE;
        status = r.length > 1 ? r[1] & 0xFF : 0;
        return DONE;
    }

    /** All the command has printed so far. */
    public String text() {
        return new String(out.toByteArray(), StandardCharsets.UTF_8).replace("\r", "");
    }

    /** How a command ended, in words. */
    public static String why(int status) {
        switch (status) {
        case 0: return "Done.";
        case REFUSED: return "Refused on the Flipper.";
        case BUSY: return "The Flipper is busy with the radio: stop the stream, then ask again.";
        case NOT_A_TOOL: return "The Flipper does not run this for a phone.";
        case STOPPED: return "Stopped.";
        default: return "Ended with status " + status + ".";
        }
    }

    /** A pin as `gpio` prints it: "pa7 (pin  2)  1". */
    public static final class Pin {
        public final String port, header;
        public final char level;
        Pin(String port, String header, char level) { this.port = port; this.header = header; this.level = level; }
    }

    /** The pins in what `gpio` printed; lines that are not a pin are passed over. */
    public static List<Pin> pins(String text) {
        List<Pin> pins = new ArrayList<>();
        for (String line : text.split("\n")) {
            String[] w = line.trim().split("[ ()]+");
            if (w.length == 4 && w[1].equals("pin") && w[3].length() == 1)
                pins.add(new Pin(w[0], w[2], w[3].charAt(0)));
        }
        return pins;
    }

    /** The signals' names in what `ir list FILE` printed: the first word of each line. */
    public static List<String> signals(String text) {
        List<String> names = new ArrayList<>();
        for (String line : text.split("\n")) {
            if (line.isEmpty() || line.charAt(0) == ' ' || line.startsWith("ir:")) continue;
            // a name is padded to 20 columns; one with a space in it cannot be said on a command line
            int at = line.indexOf(" raw, "), at2 = line.indexOf(" address 0x"), at3 = line.indexOf(" unknown protocol");
            int end = at >= 0 ? at : at3 >= 0 ? at3 : at2 >= 0 ? line.lastIndexOf(' ', at2 - 1) : -1;
            if (end <= 0) continue;
            names.add(line.substring(0, end).trim());
        }
        return names;
    }
}
