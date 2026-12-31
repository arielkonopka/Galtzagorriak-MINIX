// SPDX-License-Identifier: GPL-3.0-or-later
package org.galtzagorriak.loti;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Insets;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.Toast;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * Galtzagorriak on the phone.  The game runs while the app is in front; when it
 * leaves, the engine saves and ends, and Continue goes on from there.
 */
public final class MainActivity extends Activity implements Engine.Listener {
    private GameView view;
    private Engine engine;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        view = new GameView(this, new GameView.Keys() {
            @Override
            public void key(int code, boolean down) {
                if (engine != null) {
                    engine.key(code, down);
                }
            }

            @Override
            public void touch(int what, int x, int y) {
                if (engine != null) {
                    engine.touch(what, x, y);
                }
            }

            @Override
            public void stick(int dx, int dy, boolean onPicture) {
                if (engine != null) {
                    engine.stick(dx, dy, onPicture);
                }
            }
        });
        // From Android 15 on the app draws under the system's bars as well:
        // keep the picture and the buttons out of there.
        FrameLayout room = new FrameLayout(this);
        room.setBackgroundColor(Color.BLACK);
        room.addView(view);
        room.setOnApplyWindowInsetsListener((v, all) -> {
            Insets bars = all.getInsets(WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout());
            v.setPadding(bars.left, bars.top, bars.right, bars.bottom);
            return WindowInsets.CONSUMED;
        });
        // A finger beside the view, under a camera or a bar, is one for the stick as well.
        room.setOnTouchListener((v, event) -> {
            MotionEvent there = MotionEvent.obtain(event);
            there.offsetLocation(-view.getLeft(), -view.getTop());
            boolean taken = view.onTouchEvent(there);
            there.recycle();
            return taken;
        });
        room.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> view.keepEdges(v));
        setContentView(room);
    }

    @Override
    protected void onStart() {
        super.onStart();
        try {
            File data = unpack();
            File home = new File(getFilesDir(), "loti");
            if (!home.isDirectory() && !home.mkdirs()) {
                throw new IOException("no folder for the saved game");
            }
            // The engine is packed as a library so that Android lets it run.
            File program = new File(getApplicationInfo().nativeLibraryDir, "libloti.so");
            engine = new Engine(program, data, home, this);
        } catch (IOException e) {
            Toast.makeText(this, getString(R.string.cannot_start, e.getMessage()),
                    Toast.LENGTH_LONG).show();
        }
    }

    @Override
    protected void onStop() {
        view.release();
        if (engine != null) {
            Engine old = engine;
            engine = null;
            old.stop();
        }
        super.onStop();
    }

    /** The data files, out of the app: again at each start, so an update's come. */
    private File unpack() throws IOException {
        File to = new File(getFilesDir(), "data");
        if (!to.isDirectory() && !to.mkdirs()) {
            throw new IOException("no folder for the data");
        }
        String[] names = getAssets().list("");
        for (String name : names == null ? new String[0] : names) {
            try (InputStream in = getAssets().open(name)) {
                try (OutputStream out = new FileOutputStream(new File(to, name))) {
                    in.transferTo(out);
                }
            } catch (java.io.FileNotFoundException folder) {
                // Android lists folders of its own among the assets
            }
        }
        return to;
    }

    @Override
    public void frame(byte[] pixels, int hp, int hpMost, int mp, int mpMost, boolean arrows) {
        runOnUiThread(() -> view.show(pixels, hp, hpMost, mp, mpMost, arrows));
    }

    @Override
    public void ended(Engine which) {
        // Back on the title screen: leave.  An engine we stopped is not news.
        runOnUiThread(() -> {
            if (which == engine) {
                engine = null;
                finish();
            }
        });
    }

    private static int button(int keyCode) {
        switch (keyCode) {
            case KeyEvent.KEYCODE_DPAD_UP:
                return GameView.UP;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                return GameView.DOWN;
            case KeyEvent.KEYCODE_DPAD_LEFT:
                return GameView.LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
                return GameView.RIGHT;
            case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_ENTER:
                return GameView.OK;
            case KeyEvent.KEYCODE_BACK:
            case KeyEvent.KEYCODE_ESCAPE:
                return GameView.BACK;
            default:
                return 0;
        }
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        int code = button(event.getKeyCode());
        if (code == 0 || engine == null) {
            return super.dispatchKeyEvent(event);
        }
        if (event.getRepeatCount() == 0) {
            engine.key(code, event.getAction() == KeyEvent.ACTION_DOWN);
        }
        return true;
    }
}
