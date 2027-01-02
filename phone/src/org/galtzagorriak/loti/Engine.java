// SPDX-License-Identifier: GPL-3.0-or-later
package org.galtzagorriak.loti;

import java.io.DataInputStream;
import java.io.File;
import java.io.IOException;
import java.io.OutputStream;

/**
 * The game as a program of its own (engine/phone.c): frames come from its
 * output, keys go to its input.  A scene becomes the next one inside the same
 * process, so the pipes stay.
 */
final class Engine {
    static final int W = 128;
    static final int H = 64;

    interface Listener {
        /** A new picture: colour codes, life and magic, and whether two arrows at once
         * are wanted, which a stick cannot give. */
        void frame(byte[] pixels, int hp, int hpMost, int mp, int mpMost, boolean arrows);

        /** The game ended: Back was pressed, or it could not go on. */
        void ended(Engine engine);
    }

    private final Process process;
    private final OutputStream keys;

    Engine(File program, File data, File home, Listener to) throws IOException {
        ProcessBuilder b = new ProcessBuilder(program.getAbsolutePath());
        b.environment().put("LOTI_DATA", data.getAbsolutePath());
        b.environment().put("LOTI_HOME", home.getAbsolutePath());
        b.redirectError(new File("/dev/null"));  // Android has no Redirect.DISCARD
        process = b.start();
        keys = process.getOutputStream();
        Thread reader = new Thread(() -> read(to), "loti-screen");
        reader.start();
    }

    private void read(Listener to) {
        try (DataInputStream in = new DataInputStream(process.getInputStream())) {
            byte[] head = new byte[7];
            while (true) {
                in.readFully(head);
                if (head[0] != 'L' || head[1] != 'F') {
                    break;
                }
                byte[] pixels = new byte[W * H];
                in.readFully(pixels);
                to.frame(pixels, head[2] & 0xFF, head[3] & 0xFF, head[4] & 0xFF, head[5] & 0xFF,
                        head[6] != 0);
            }
        } catch (IOException end) {
            // the program closed its output
        }
        to.ended(this);
    }

    /** A button of the Flipper (gui.h) went down or up. */
    void key(int code, boolean down) {
        tell(code, down ? 1 : 0);
    }

    /** What a finger did on the picture, at the pixel x, y (engine/touch.h). */
    void touch(int what, int x, int y) {
        tell(0x80 | x, what | y);
    }

    /** The stick leans so far (Stick.FULL is all the way); its finger came down on the picture. */
    void stick(int dx, int dy, boolean onPicture) {
        tell(0x40 | dx + 32, (onPicture ? 0x80 : 0) | dy + 32);
    }

    private void tell(int first, int second) {
        try {
            keys.write(new byte[] {(byte) first, (byte) second});
            keys.flush();
        } catch (IOException gone) {
            // the reader tells the listener
        }
    }

    /** Close its input: it saves the game and ends.  Waits for that. */
    void stop() {
        try {
            keys.close();
            if (!process.waitFor(2, java.util.concurrent.TimeUnit.SECONDS)) {
                process.destroy();
            }
        } catch (IOException gone) {
            process.destroy();
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
        }
    }
}
