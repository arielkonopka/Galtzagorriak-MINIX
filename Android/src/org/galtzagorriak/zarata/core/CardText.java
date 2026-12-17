package org.galtzagorriak.zarata.core;

import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * What a saved card says, for a reader in a hurry: the Flipper's card files (.nfc, .rfid, .ibtn)
 * are text, "Key: value" a line. From one, summary() takes the kind and the number, and for an NFC
 * tag with pages (NTAG, Ultralight) the NDEF message its pages hold: a link, a text.
 */
public final class CardText {
    private CardText() { }

    private static final String[] URI_PREFIX = { "", "http://www.", "https://www.", "http://", "https://", "tel:", "mailto:",
        "ftp://anonymous:anonymous@", "ftp://ftp.", "ftps://", "sftp://", "smb://", "nfs://", "ftp://", "dav://", "news:",
        "telnet://", "imap:", "rtsp://", "urn:", "pop:", "sip:", "sips:", "tftp:", "btspp://", "btl2cap://", "btgoep://",
        "tcpobex://", "irdaobex://", "file://", "urn:epc:id:", "urn:epc:tag:", "urn:epc:pat:", "urn:epc:raw:", "urn:epc:",
        "urn:nfc:" };

    /** The value of the first "key: value" line of a card file, null when there is none. */
    public static String value(String file, String key) {
        for (String line : file.split("\n")) {
            line = line.trim();
            if (line.startsWith(key + ":")) return line.substring(key.length() + 1).trim();
        }
        return null;
    }

    /** The bytes of an NFC file's pages, in order, as far as they are there without a gap. */
    public static byte[] pages(String file) {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        int next = 0;
        for (String line : file.split("\n")) {
            line = line.trim();
            if (!line.startsWith("Page " + next + ":")) continue;
            String[] hex = line.substring(line.indexOf(':') + 1).trim().split(" +");
            if (hex.length != 4) break;
            try {
                for (String h : hex) out.write(Integer.parseInt(h, 16));
            } catch (NumberFormatException e) { break; }	// "??": a page that was not read
            next++;
        }
        return out.toByteArray();
    }

    /**
     * The records of the NDEF message in a Type 2 tag's memory (its pages from 0): each as a line,
     * a link as the link itself, a text as the text. Empty when the tag holds no message.
     */
    public static List<String> ndef(byte[] mem) {
        List<String> found = new ArrayList<>();
        int at = 16;				// the data area starts at page 4
        while (at < mem.length) {		// the TLV blocks: 03 is the message, FE the end
            int tag = mem[at++] & 0xFF;
            if (tag == 0) continue;
            if (tag == 0xFE || at >= mem.length) break;
            int len = mem[at++] & 0xFF;
            if (len == 0xFF) {
                if (at + 2 > mem.length) break;
                len = (mem[at] & 0xFF) << 8 | (mem[at + 1] & 0xFF);
                at += 2;
            }
            if (at + len > mem.length) break;
            if (tag == 0x03) records(mem, at, at + len, found);
            at += len;
        }
        return found;
    }

    private static void records(byte[] m, int at, int end, List<String> found) {
        while (at < end) {
            int flags = m[at++] & 0xFF, tnf = flags & 7;
            if (at >= end) return;
            int typeLen = m[at++] & 0xFF, idLen = 0;
            long payLen;
            if ((flags & 0x10) != 0) {		// a short record: one byte of length
                if (at >= end) return;
                payLen = m[at++] & 0xFF;
            } else {
                if (at + 4 > end) return;
                payLen = (m[at] & 0xFFL) << 24 | (m[at + 1] & 0xFFL) << 16 | (m[at + 2] & 0xFFL) << 8 | (m[at + 3] & 0xFFL);
                at += 4;
            }
            if ((flags & 0x08) != 0) {
                if (at >= end) return;
                idLen = m[at++] & 0xFF;
            }
            if (at + typeLen + idLen + payLen > end) return;
            String type = new String(m, at, typeLen, StandardCharsets.US_ASCII);
            int p = at + typeLen + idLen, n = (int) payLen;
            at = p + n;
            if (tnf == 1 && type.equals("U") && n >= 1) {
                int code = m[p] & 0xFF;
                found.add((code < URI_PREFIX.length ? URI_PREFIX[code] : "") + new String(m, p + 1, n - 1, StandardCharsets.UTF_8));
            } else if (tnf == 1 && type.equals("T") && n >= 1) {
                int lang = m[p] & 0x3F;
                if (1 + lang <= n)
                    found.add(new String(m, p + 1 + lang, n - 1 - lang, (m[p] & 0x80) != 0 ? StandardCharsets.UTF_16 : StandardCharsets.UTF_8));
            } else if (tnf == 3) {			// an absolute URI, the type is the URI
                found.add(type);
            } else if (tnf == 2) {
                found.add(type + ", " + n + " bytes");
            } else if (tnf != 0) {
                found.add("a record of type " + (type.isEmpty() ? "?" : type) + ", " + n + " bytes");
            }
            if ((flags & 0x40) != 0) return;	// the message ends
        }
    }

    /** A few lines on what the file is; empty for a file that is not a card of the Flipper's. */
    public static String summary(String file) {
        String kind = value(file, "Filetype");
        if (kind == null || !kind.startsWith("Flipper ")) return "";
        StringBuilder s = new StringBuilder();
        String type = value(file, "Device type"), key = value(file, "Key type"), uid = value(file, "UID"), data = value(file, "Data");
        if (type == null) type = key;
        if (type == null) type = value(file, "Protocol");
        if (type != null) s.append(type);
        if (uid != null) s.append(s.length() > 0 ? ", " : "").append("UID ").append(uid);
        else if (data != null) s.append(s.length() > 0 ? ", " : "").append(data);
        if (kind.contains("NFC")) {
            byte[] mem = pages(file);
            List<String> records = mem.length > 16 ? ndef(mem) : new ArrayList<String>();
            for (String r : records) s.append('\n').append(r);
            if (mem.length > 16 && records.isEmpty()) s.append("\nno NDEF message in its pages");
        }
        return s.toString();
    }
}
