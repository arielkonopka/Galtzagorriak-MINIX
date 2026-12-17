package org.galtzagorriak.zarata;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

import org.galtzagorriak.zarata.core.Analysis;
import org.galtzagorriak.zarata.core.Bands;
import org.galtzagorriak.zarata.core.PageBitmap;
import org.galtzagorriak.zarata.core.Proto;
import org.galtzagorriak.zarata.core.Render;
import org.galtzagorriak.zarata.core.StreamAssembler;
import org.galtzagorriak.zarata.core.FileLink;
import org.galtzagorriak.zarata.core.ZarataGatt;
import org.galtzagorriak.zarata.core.Zrs1;

/**
 * The phone side of Zarata: takes the Flipper's RSSI log (live over
 * Bluetooth, or a .zrs file), works out the delay and the embedding
 * dimension, draws the attractor and a recurrence plot, and sends a
 * picture back to the Flipper's screen.
 */
public final class MainActivity extends Activity implements ZarataBle.Listener {
    private static final int REQ_PERMS = 1, REQ_OPEN = 2;
    private static final int MIN_READINGS = 200, MAX_FILE = 16 * 1024 * 1024;

    private final Handler ui = new Handler(Looper.getMainLooper());
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private ZarataBle ble;
    private StreamAssembler asm = new StreamAssembler();
    private byte[] fileLog;			// a log opened from a file, or null: the live one
    private boolean connected;
    private int tau, dim, analysed, generation;
    private PageBitmap attractor, recurrence;

    private TextView status, tReadings, tFreq, tDelay, tDim, tLyap, tCorr, tPec;
    private Analysis last;
    private ChartView[] charts;
    private TextView shellOut;
    private android.widget.EditText shellIn;
    private final StringBuilder shellText = new StringBuilder();
    /** One file list on a tab: a directory of the Flipper and what the last request said. */
    private static final class Browser {
        LinearLayout list;
        TextView path, note;
        String dir;
    }
    private Browser fb;			// the list that asked last: the answer is its
    private String fileName;
    private FileLink fileJob;
    // Two rows of tabs: the subjects (Radio, RFID, ...) and, under them, the pages of the chosen one.
    private LinearLayout groups, tabs;
    private android.widget.FrameLayout rows;
    private final java.util.ArrayList<Button> pageTab = new java.util.ArrayList<>();
    private final java.util.ArrayList<Integer> pageGroup = new java.util.ArrayList<>(), shownIn = new java.util.ArrayList<>();
    private android.widget.FrameLayout pages;
    private Orbit3DView orbit;
    private int intervalMs;
    private long freqHz;
    private Button connect, start, stop, sendA, sendR, save;
    private FreqView freq;
    private TextView freqText;
    private CheckBox useMi;
    private PicView picA, picR;

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        ble = new ZarataBle(this, this);
        // a recording or a talk: the screen stays on while the app is in front
        getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        int pad = (int) (16 * getResources().getDisplayMetrics().density);
        // What stays on the screen: the state of the link, and the tabs. Zarata is to become the
        // phone's side of the Flipper as a whole (the user, 2026-12-15), a tab a subject; the ones
        // here are the radio noise's, and a tab for another service of the Flipper is one page() more.
        LinearLayout top = new LinearLayout(this);
        top.setOrientation(LinearLayout.VERTICAL);
        top.setPadding(pad, pad / 2, pad, 0);
        top.setFitsSystemWindows(true);	// Android 15+ draws under the bars otherwise
        LinearLayout row = row(top);
        row.setGravity(android.view.Gravity.CENTER_VERTICAL);
        status = new TextView(this);
        status.setText("Not connected");
        row.addView(status, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        connect = button(row, "Connect", v -> { if (connected) ble.disconnect(); else connectWithPermissions(); });
        groups = new LinearLayout(this);
        groups.setOrientation(LinearLayout.HORIZONTAL);
        android.widget.HorizontalScrollView strip = new android.widget.HorizontalScrollView(this);
        strip.setHorizontalScrollBarEnabled(false);
        strip.addView(groups);
        top.addView(strip);
        rows = new android.widget.FrameLayout(this);
        top.addView(rows);
        pages = new android.widget.FrameLayout(this);
        top.addView(pages, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1));

        group("Radio");
        LinearLayout col = page("Tuning", pad);

        // The frequency: only what the Flipper's radio can listen on can be chosen (the user,
        // 2026-12-15: nobody remembers the ranges, so no field to type a number into).
        row = row(col);
        freqText = new TextView(this);
        freqText.setTextSize(26);
        row.addView(freqText, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        start = button(row, "Start", v -> startStream());
        stop = button(row, "Stop", v -> stopStream());
        freq = new FreqView(this);
        freq.onChange(() -> freqText.setText(Bands.mhz(freq.hz()) + " MHz"));
        col.addView(freq);
        row = row(col);
        long[] moves = { -1_000_000, -25_000, 25_000, 1_000_000 };
        String[] names = { "\u2212 1 MHz", "\u2212 25 kHz", "+ 25 kHz", "+ 1 MHz" };
        for (int i = 0; i < moves.length; i++) {
            final long d = moves[i];
            even(button(row, names[i], v -> freq.set(Bands.step(freq.hz(), d))));
        }
        row = row(col);
        for (long preset : new long[] { 315_000_000L, 433_920_000L, 868_300_000L, 915_000_000L }) {
            final long f = preset;
            even(button(row, Bands.mhz(f).replaceAll("0+$", "").replaceAll("\\.$", ""), v -> freq.set(f)));
        }
        freq.set(433_920_000L);

        row = row(col);
        tReadings = tile(row, "Readings");
        tFreq = tile(row, "MHz");
        LinearLayout radio = col, measures = page("Measurements", pad), space = page("Phase space", pad),
                screen = page("Flipper's screen", pad), logs = page("Files", pad);

        // The radio's files: a log of the phone's own, and the recordings on the Flipper's card.
        text(logs, "A log on this phone: open one for the analysis, or keep the one received now.");
        row = row(logs);
        even(button(row, "Open .zrs", v -> openFile()));
        save = button(row, "Save .zrs", v -> saveLog());
        even(save);
        browser(logs, pad, "/home/flipper/zarata", "The recordings on the Flipper: a tap fetches one and opens it in the analysis.");

        row = row(space);
        tDelay = tile(row, "Delay");
        tDim = tile(row, "Dimension");
        row = row(space);
        tPec = tile(row, "PECUZAL delays");
        useMi = new CheckBox(this);
        useMi.setText("Delay from mutual information (else autocorrelation)");
        useMi.setChecked(true);
        useMi.setOnCheckedChangeListener((b, on) -> analyse());
        space.addView(useMi);
        row = row(measures);
        tLyap = tile(row, "Lyapunov exponent");
        tCorr = tile(row, "Correlation dimension");

        int[] kinds = { ChartView.SERIES, ChartView.PORTRAIT, ChartView.RECURRENCE, ChartView.DELAY, ChartView.FNN,
                ChartView.DIVERGENCE, ChartView.CORRELATION, ChartView.CONTINUITY };
        charts = new ChartView[kinds.length];
        for (int i = 0; i < kinds.length; i++) {
            charts[i] = new ChartView(this, kinds[i]);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            lp.topMargin = pad / 2;
            col = kinds[i] == ChartView.SERIES ? radio
                    : kinds[i] == ChartView.PORTRAIT || kinds[i] == ChartView.RECURRENCE ? space : measures;
            col.addView(charts[i], lp);
            if (kinds[i] == ChartView.PORTRAIT) {
                orbit = new Orbit3DView(this);
                lp = new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
                lp.topMargin = pad / 2;
                col.addView(orbit, lp);
                row = row(col);
                for (int d = 3; d <= 6; d++) {
                    final int dim = d;
                    button(row, d + "-D", v -> orbit.dimension(dim));
                }
                button(row, "PECUZAL", v -> orbit.pecuzal(true));
                button(row, "Reset", v -> orbit.reset());
                for (int k = 0; k < row.getChildCount(); k++) {	// five in a row: equal shares, no wrapped label
                    Button b = (Button) row.getChildAt(k);
                    b.setPadding(0, b.getPaddingTop(), 0, b.getPaddingBottom());
                    b.setLayoutParams(new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT,
                            b.getText().length() > 5 ? 2 : 1));	// PECUZAL needs the room of two
                    b.setMaxLines(1);
                }
            }
        }

        col = screen;
        text(col, "As the Flipper's screen will show them (128 x 64):");
        row = row(col);
        picA = new PicView(this);
        row.addView(picA, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        picR = new PicView(this);
        LinearLayout.LayoutParams gap = new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1);
        gap.leftMargin = pad / 2;
        row.addView(picR, gap);

        row = row(col);
        sendA = button(row, "Send attractor", v -> sendPicture(attractor));
        sendR = button(row, "Send recurrence", v -> sendPicture(recurrence));

        // The Flipper's other readers: for now the files each keeps on the card, read and shown here
        // (the user, 2026-12-17: the phone as the Flipper's large display). Reading, writing and
        // emulating from the phone need a channel the Flipper does not have yet.
        group("RFID");
        browser(page("Files", pad), pad, "/home/flipper/lfrfid", "The 125 kHz cards saved on the Flipper.");
        group("NFC");
        browser(page("Files", pad), pad, "/home/flipper/nfc", "The NFC cards and tags saved on the Flipper.");
        group("1-Wire");
        browser(page("Files", pad), pad, "/home/flipper/ibutton", "The iButton keys saved on the Flipper.");
        group("Infrared");
        browser(page("Files", pad), pad, "/home/flipper/infrared", "The infrared remotes saved on the Flipper.");

        group("System");
        // The shell: what the Flipper's /bin/sh writes, a line to type, and a few commands to tap.
        col = page("Shell", pad);
        text(col, "A shell on the Flipper (MINIX). It starts after OK on the Flipper, which must have Zarata open.");
        row = row(col);
        for (String cmd : new String[] { "uname -a", "ls -l /", "free", "date" }) {
            final String c = cmd;
            even(button(row, cmd, v -> shellSend(c)));
        }
        shellOut = new TextView(this);
        shellOut.setTypeface(android.graphics.Typeface.MONOSPACE);
        shellOut.setTextSize(9);
        shellOut.setTextIsSelectable(true);
        shellOut.setBackgroundColor(0xFF101010);
        shellOut.setTextColor(0xFFE0E0E0);
        shellOut.setPadding(pad / 2, pad / 2, pad / 2, pad / 2);
        shellOut.setMinLines(18);
        shellOut.setGravity(android.view.Gravity.BOTTOM);
        row = row(col);
        shellIn = new android.widget.EditText(this);
        shellIn.setHint("command");
        shellIn.setSingleLine(true);
        shellIn.setTypeface(android.graphics.Typeface.MONOSPACE);
        shellIn.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                | android.text.InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD);	// no autocorrect in a command
        shellIn.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_SEND);
        shellIn.setOnEditorActionListener((v, id, e) -> { shellSend(shellIn.getText().toString()); shellIn.setText(""); return true; });
        row.addView(shellIn, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        button(row, "Send", v -> { shellSend(shellIn.getText().toString()); shellIn.setText(""); });
        button(row, "^C", v -> { if (connected) ble.writeLink(ZarataGatt.CH_SHELL, new byte[] { 3 }); });
        col.addView(shellOut, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT));

        // The files: a directory of the Flipper, a tap fetches a file; a log (.zrs) is opened in the analysis.
        browser(page("Files", pad), pad, "/home/flipper",
                "Files on the Flipper, as Zarata's user there may read them.");

        setContentView(top);
        choose(0);
        refresh();
        if (getIntent() != null && getIntent().getData() != null) load(getIntent().getData());
    }

    @Override protected void onDestroy() {
        super.onDestroy();
        ble.disconnect();
        worker.shutdownNow();
    }

    /** A new subject in the upper row of tabs; the pages made after it are its own. */
    private void group(String name) {
        final int g = groups.getChildCount();
        Button b = button(groups, name, v -> choose(shownIn.get(g)));
        b.setBackground(null);
        tabs = new LinearLayout(this);
        tabs.setOrientation(LinearLayout.HORIZONTAL);
        android.widget.HorizontalScrollView strip = new android.widget.HorizontalScrollView(this);
        strip.setHorizontalScrollBarEnabled(false);
        strip.addView(tabs);
        rows.addView(strip);
        shownIn.add(pages.getChildCount());	// its first page, until another of its pages is chosen
    }

    /** A new tab of the subject and its page, which scrolls. */
    private LinearLayout page(String name, int pad) {
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(0, pad / 2, 0, pad);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(col);
        final int index = pages.getChildCount();
        pages.addView(scroll);
        Button b = button(tabs, name, v -> choose(index));
        b.setBackground(null);
        b.setTextSize(13);
        pageTab.add(b);
        pageGroup.add(groups.getChildCount() - 1);
        return col;
    }

    private static void mark(Button b, boolean on) {
        b.setAlpha(on ? 1f : 0.55f);
        b.setPaintFlags(on ? b.getPaintFlags() | android.graphics.Paint.UNDERLINE_TEXT_FLAG
                : b.getPaintFlags() & ~android.graphics.Paint.UNDERLINE_TEXT_FLAG);
    }

    /** Shows page index and its subject's row of tabs; the chosen tabs are in full ink, with a line under them. */
    private void choose(int index) {
        int g = pageGroup.get(index);
        shownIn.set(g, index);
        for (int i = 0; i < pages.getChildCount(); i++) {
            pages.getChildAt(i).setVisibility(i == index ? View.VISIBLE : View.GONE);
            mark(pageTab.get(i), i == index);
        }
        for (int i = 0; i < groups.getChildCount(); i++) {
            rows.getChildAt(i).setVisibility(i == g ? View.VISIBLE : View.GONE);
            mark((Button) groups.getChildAt(i), i == g);
        }
    }

    /** A file list on a page: it starts in home and can go anywhere the Flipper lets it. */
    private void browser(LinearLayout col, int pad, final String home, String what) {
        final Browser b = new Browser();
        b.dir = home;
        text(col, what + " The first request waits for OK on the Flipper.");
        LinearLayout row = row(col);
        even(button(row, "Up", v -> fileList(b, FileLink.parent(b.dir))));
        even(button(row, "Refresh", v -> fileList(b, b.dir)));
        even(button(row, "Home", v -> fileList(b, home)));
        b.path = text(col, home);
        b.path.setTypeface(android.graphics.Typeface.MONOSPACE);
        b.note = text(col, "Tap Refresh to list.");
        b.note.setTextIsSelectable(true);
        b.list = new LinearLayout(this);
        b.list.setOrientation(LinearLayout.VERTICAL);
        col.addView(b.list);
    }

    private TextView text(LinearLayout parent, String s) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setPadding(0, 12, 0, 12);
        parent.addView(t);
        return t;
    }

    /** A number with its name under it; four share a row. */
    private TextView tile(LinearLayout parent, String label) {
        LinearLayout t = new LinearLayout(this);
        t.setOrientation(LinearLayout.VERTICAL);
        TextView value = new TextView(this);
        value.setTextSize(22);
        value.setText("-");
        TextView name = new TextView(this);
        name.setTextSize(12);
        name.setText(label);
        t.addView(value);
        t.addView(name);
        t.setPadding(0, 12, 0, 12);
        parent.addView(t, new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
        return value;
    }

    private LinearLayout row(LinearLayout parent) {
        LinearLayout r = new LinearLayout(this);
        r.setOrientation(LinearLayout.HORIZONTAL);
        parent.addView(r);
        return r;
    }

    /** A button that takes an equal share of its row. */
    private void even(Button b) {
        b.setPadding(0, b.getPaddingTop(), 0, b.getPaddingBottom());
        b.setLayoutParams(new LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1));
    }

    private Button button(LinearLayout parent, String label, View.OnClickListener click) {
        Button b = new Button(this);
        b.setText(label);
        b.setAllCaps(false);
        b.setOnClickListener(click);
        parent.addView(b);
        return b;
    }

    private void refresh() {
        boolean pics = attractor != null;
        connect.setText(connected ? "Disconnect" : "Connect");
        start.setEnabled(connected);
        stop.setEnabled(connected);
        sendA.setEnabled(connected && pics);
        sendR.setEnabled(connected && pics);
        save.setEnabled(fileLog == null && asm.size() > Zrs1.HEADER);
        int n = fileLog != null ? Math.max(0, fileLog.length - Zrs1.HEADER) : Math.max(0, asm.firstGap() - Zrs1.HEADER);
        tReadings.setText(String.valueOf(n));
        tFreq.setText(freqHz > 0 ? String.format(java.util.Locale.ROOT, "%.2f", freqHz / 1e6) : "-");
        tDelay.setText(pics ? String.valueOf(tau) : "-");
        tDim.setText(pics ? String.valueOf(dim) : "-");
        boolean ch = pics && last != null && last.chaos != null;
        tLyap.setText(!ch || Double.isNaN(last.chaos.lyapunov) ? "-" : intervalMs > 0
                ? String.format(java.util.Locale.ROOT, "%.2f /s", last.chaos.lyapunov * 1000 / intervalMs)
                : String.format(java.util.Locale.ROOT, "%.4f /reading", last.chaos.lyapunov));
        tCorr.setText(!ch || Double.isNaN(last.chaos.dimension) ? "-" : String.format(java.util.Locale.ROOT, "%.2f", last.chaos.dimension));
        tPec.setText(!pics || last == null || last.pecuzal == null ? "-"
                : last.pecuzal.delays.length == 1 ? "none: noise" + (last.pecuzal.refused < 0 ? ""
                        : String.format(java.util.Locale.ROOT, " (best delay %d: L %+.2f)", last.pecuzal.refused, last.pecuzal.refusedChange))
                : java.util.Arrays.toString(last.pecuzal.delays).replaceAll("[\\[\\]]", ""));
    }

    private void clearPictures() {
        attractor = recurrence = null;
        last = null;
        picA.show(null);
        picR.show(null);
        for (ChartView c : charts) c.show(null, 0);
        orbit.show(null, 0, null);
    }

    // --- Bluetooth ---

    private void connectWithPermissions() {
        String[] need = { Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT };
        for (String p : need)
            if (checkSelfPermission(p) != PackageManager.PERMISSION_GRANTED) { requestPermissions(need, REQ_PERMS); return; }
        ble.scanAndConnect();
    }

    @Override public void onRequestPermissionsResult(int req, String[] perms, int[] results) {
        if (req != REQ_PERMS) return;
        for (int r : results) if (r != PackageManager.PERMISSION_GRANTED) { status.setText("Bluetooth permission denied"); return; }
        if (results.length > 0) ble.scanAndConnect();
    }

    private void startStream() {
        final long hz = freq.hz();
        asm = new StreamAssembler();
        fileLog = null;
        analysed = 0;
        intervalMs = 0;
        freqHz = hz;
        final int gen = ++generation;
        clearPictures();
        ble.writeControl(Proto.start(hz));
        status.setText("Started, waiting for the first frame...");
        refresh();
        // There is no answer to a start: nothing for 2.5 s means the Flipper refused it.
        ui.postDelayed(() -> {
            if (gen == generation && connected && asm.size() == 0)
                status.setText("No data: the Flipper refused the start (band, radio or card?)");
        }, 2500);
    }

    private void stopStream() {
        ble.writeControl(Proto.stop());
        status.setText("Stopped");
        analyse();
    }

    private void sendPicture(PageBitmap bm) {
        if (bm == null || !connected) return;
        ble.writeShow(Proto.picture(bm.data, "tau=" + tau + " m=" + dim, ble.showChunk()));
        status.setText("Picture sent");
    }

    private final Runnable askResume = () -> {
        if (connected && asm.firstGap() < asm.size()) ble.writeControl(Proto.resume(asm.firstGap()));
    };

    /** A command line for the Flipper's shell; it is shown as typed, the shell does not echo. */
    private void shellSend(String line) {
        if (!connected) { shellPrint("[not connected]\n"); return; }
        if (!ble.hasShell()) { shellPrint("[this Flipper has no shell service]\n"); return; }
        shellPrint(line + "\n");
        ble.writeLink(ZarataGatt.CH_SHELL, (line + "\n").getBytes(java.nio.charset.StandardCharsets.UTF_8));
    }

    private void shellPrint(String t) {
        shellText.append(t.replace("\r", ""));
        if (shellText.length() > 16000) shellText.delete(0, shellText.length() - 12000);
        shellOut.setText(shellText);
    }

    // --- the Flipper's files ---

    private boolean fileAsk(Browser b, byte[] request, FileLink job, String note) {
        if (!connected) { b.note.setText("Not connected."); return false; }
        if (!ble.hasShell()) { b.note.setText("This Flipper has no phone link."); return false; }
        if (request == null) { b.note.setText("The path is too long for a request."); return false; }
        if (fb != null && fb != b && fileJob != null) fb.note.setText("Left for a request on another tab.");
        fb = b;
        fileJob = job;
        b.note.setText(note);
        ble.writeLink(ZarataGatt.CH_FILES, request);
        // an answer that does not start: say what to look at, the request stays open
        ui.postDelayed(() -> {
            if (fileJob == job && job.entries.isEmpty() && job.size < 0)
                b.note.setText("No answer yet. Is Zarata open on the Flipper, with Phone link on? Press OK there if it asks.");
        }, 6000);
        return true;
    }

    private void fileList(Browser b, String dir) {
        if (fileAsk(b, FileLink.request(true, dir), FileLink.listing(), "Listing… (press OK on the Flipper if it asks)")) {
            b.dir = dir;
            b.path.setText(dir);
            b.list.removeAllViews();
        }
    }

    private void fileFetch(Browser b, String name) {
        if (fileAsk(b, FileLink.request(false, FileLink.join(b.dir, name)), FileLink.fetching(), "Fetching " + name + "…"))
            fileName = name;
    }

    private void fileRecord(byte[] r) {
        FileLink job = fileJob;
        final Browser b = fb;
        if (job == null || b == null) return;
        int what = job.feed(r);
        if (what == FileLink.MORE) {
            if (job.size > 0 && r.length > 0 && r[0] == 'D' && job.data.size() / 1024 != (job.data.size() - r.length + 1) / 1024)
                b.note.setText("Fetching " + fileName + ": " + job.data.size() + " of " + job.size + " bytes");
            return;
        }
        fileJob = null;
        if (what == FileLink.FAILED) { b.note.setText("The Flipper says: " + FileLink.why(job.status) + "."); return; }
        if (what == FileLink.LISTED) {
            java.util.Collections.sort(job.entries, (p, q) -> p.dir != q.dir ? (p.dir ? -1 : 1) : p.name.compareTo(q.name));
            for (FileLink.Entry e : job.entries) {
                Button row = button(b.list, e.dir ? e.name + "/" : e.name + "   " + e.size + " B",
                        v -> { if (e.dir) fileList(b, FileLink.join(b.dir, e.name)); else fileFetch(b, e.name); });
                row.setBackground(null);
                row.setAllCaps(false);
                row.setTypeface(android.graphics.Typeface.MONOSPACE);
                row.setGravity(android.view.Gravity.START | android.view.Gravity.CENTER_VERTICAL);
            }
            b.note.setText(job.entries.isEmpty() ? "An empty directory." : job.entries.size() + " entries. Tap a file to fetch it.");
            return;
        }
        byte[] got = job.data.toByteArray();
        File dir = new File(getExternalFilesDir(null), "flipper");
        File f = new File(dir, new File(fileName).getName());
        try {
            dir.mkdirs();
            try (FileOutputStream out = new FileOutputStream(f)) { out.write(got); }
        } catch (Exception e) {
            b.note.setText("Cannot save: " + e.getMessage());
            return;
        }
        if (Zrs1.parse(got) != null) {
            b.note.setText("Fetched " + fileName + " (" + got.length + " bytes): opened in the analysis.");
            load(Uri.fromFile(f));
            choose(0);
            return;
        }
        // not a log: show the start of it when it reads as text
        int n = Math.min(got.length, 2000), odd = 0;
        for (int i = 0; i < n; i++) if ((got[i] & 0xFF) < 9 || (got[i] & 0xFF) == 127) odd++;
        b.note.setText(fileName + ", " + got.length + " bytes"
                + (odd == 0 && n > 0 ? "\n\n" + new String(got, 0, n, java.nio.charset.StandardCharsets.UTF_8)
                        + (n < got.length ? "\n…" : "") : " (not text; kept in the app's folder, flipper/)"));
    }

    @Override public void onLink(int channel, byte[] bytes) {
        ui.post(() -> {
            if (channel == ZarataGatt.CH_FILES) fileRecord(bytes);
            if (channel == ZarataGatt.CH_SHELL) shellPrint(new String(bytes, java.nio.charset.StandardCharsets.ISO_8859_1));
        });
    }

    @Override public void onState(String text) { ui.post(() -> status.setText(text)); }

    @Override public void onReady(int mtu) {
        ui.post(() -> { connected = true; status.setText("Connected (MTU " + mtu + ")"); refresh(); });
    }

    @Override public void onDisconnected() {
        ui.post(() -> { connected = false; status.setText("Not connected"); refresh(); });
    }

    @Override public void onStream(byte[] frame) {
        ui.post(() -> {
            if (fileLog != null || !asm.feed(frame)) return;
            // a hole that stays open for 0.7 s: ask the Flipper to send from there again
            ui.removeCallbacks(askResume);
            if (asm.firstGap() < asm.size()) ui.postDelayed(askResume, 700);
            int n = asm.firstGap() - Zrs1.HEADER;
            Zrs1 h = asm.header();
            if (h != null && intervalMs == 0) {	// the header came: the pace of the readings, for the time axes
                intervalMs = h.intervalMs;
                status.setText("Live from the Flipper" + (h.intervalMs > 0 ? ", a reading every " + h.intervalMs + " ms" : ""));
            }
            if (n >= MIN_READINGS && n - analysed >= 300) analyse();
            else refresh();
        });
    }

    // --- files ---

    private void openFile() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType("*/*");
        startActivityForResult(i, REQ_OPEN);
    }

    @Override protected void onActivityResult(int req, int result, Intent data) {
        if (req != REQ_OPEN || result != RESULT_OK || data == null || data.getData() == null) return;
        load(data.getData());
    }

    /** Reads a log from a document or a file of the app's own folder, off the main thread. */
    private void load(final Uri uri) {
        worker.execute(() -> {
            byte[] log = null;
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                byte[] b = new byte[8192];
                for (int n; in != null && (n = in.read(b)) > 0 && out.size() <= MAX_FILE; ) out.write(b, 0, n);
                if (out.size() <= MAX_FILE) log = out.toByteArray();
            } catch (Exception e) { /* log stays null */ }
            final byte[] got = log;
            ui.post(() -> {
                Zrs1 h = got == null ? null : Zrs1.parse(got);
                if (h == null) { status.setText(got == null ? "Cannot read the file" : "Not a Zarata log (.zrs)"); return; }
                fileLog = got;
                generation++;
                intervalMs = h.intervalMs;
                freqHz = h.freqHz;
                clearPictures();
                status.setText(got.length - Zrs1.HEADER < MIN_READINGS ? "The analysis needs " + MIN_READINGS + " readings"
                        : h.intervalMs > 0 ? "A log file, a reading every " + h.intervalMs + " ms" : "A log file");
                analyse();
            });
        });
    }

    private void saveLog() {
        File dir = getExternalFilesDir(null);
        if (dir == null || asm.size() <= Zrs1.HEADER) return;
        File f = new File(dir, "zarata-" + System.currentTimeMillis() / 1000 + ".zrs");
        try (FileOutputStream out = new FileOutputStream(f)) {
            out.write(asm.toFileBytes());
            status.setText("Saved " + f.getAbsolutePath());
        } catch (Exception e) {
            status.setText("Cannot save: " + e.getMessage());
        }
    }

    // --- analysis, off the main thread ---

    private void analyse() {
        final double[] x = fileLog != null ? Zrs1.readings(fileLog, fileLog.length) : asm.readings();
        final boolean mi = useMi.isChecked();
        final int gen = generation;
        analysed = x.length;
        refresh();
        if (x.length < MIN_READINGS) return;
        final int every = intervalMs;
        worker.execute(() -> {
            final Analysis an = Analysis.run(x, mi, MIN_READINGS);
            if (an == null) return;
            final PageBitmap a = Render.attractor(x, an.tau, 400);
            final PageBitmap r = Render.recurrencePlot(an.recurrence);
            ui.post(() -> {
                if (gen != generation) return;	// another log was started or opened meanwhile
                tau = an.tau; dim = an.dim; attractor = a; recurrence = r; last = an;
                picA.show(a);
                picR.show(r);
                for (ChartView c : charts) c.show(an, every);
                orbit.show(x, an.tau, an.pecuzal == null ? null : an.pecuzal.delays);
                refresh();
            });
        });
    }
}
