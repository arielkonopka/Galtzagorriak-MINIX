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
import org.galtzagorriak.zarata.core.Stats;
import org.galtzagorriak.zarata.core.StreamAssembler;
import org.galtzagorriak.zarata.core.CardText;
import org.galtzagorriak.zarata.core.ClockLink;
import org.galtzagorriak.zarata.core.FileLink;
import org.galtzagorriak.zarata.core.ToolLink;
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

    private TextView status, tReadings, tFreq, tDelay, tDim, tLyap, tCorr, tPec, tMean, tSd, tSkew, tKurt, tTests;
    private Analysis last;
    private ChartView[] charts;
    private TextView shellOut;
    private android.widget.EditText shellIn;
    private final StringBuilder shellText = new StringBuilder();
    /**
     * The current file of a subject (RFID, NFC, ...), shared by all its pages: what was read from a
     * card, opened from the Flipper or from the phone last. Any page may replace it, keep it on the
     * phone or on the Flipper, and the pages that write or emulate use it. With it, the list of the
     * Flipper's directory it was opened from.
     */
    private static final class Browser {
        LinearLayout list;
        TextView path;
        String dir;
        android.widget.EditText name, edit;	// its name, and its text to change (shown for a text)
        byte[] got;				// its bytes as they came
        String at;				// where the Flipper has these bytes, null when it has not
        String asked;				// the Flipper's file a fetch asked for
        byte[] sent;				// the bytes a put carries
        java.util.function.Consumer<String> then;	// what waits for the put: it gets the path
        String said = "";			// the last word on a request
        String key;				// its name in what the app keeps between runs
        final java.util.ArrayList<TextView> bars = new java.util.ArrayList<>();	// its line on each page
        final java.util.ArrayList<TextView> abouts = new java.util.ArrayList<>();	// what the card says, on each page
        Runnable after;				// what waits for a fetch to end
        boolean fetching;			// a file of the Flipper is on its way
    }
    // The Flipper's clock against the phone's, kept between runs: the drift comes from it.
    private ClockLink clock;
    private boolean clockAfterSet, clockAsked;
    private TextView tClock, tOffset, tDrift, clockNote, clockLog;
    private int shownPage;
    private boolean made;		// the screen is whole: what it shows may be kept
    private Browser docFor;		// the file a document of the phone was asked for
    private final java.util.ArrayList<Browser> subjects = new java.util.ArrayList<>();
    private static final int REQ_COPY = 3, REQ_SEND = 4, MAX_EDIT = 16000, MAX_SEND = 1 << 20;
    /** The part of a page that runs a command of the Flipper and shows what it printed. */
    private static final class Tool {
        TextView note, out;
        java.util.function.BiConsumer<Integer, String> done;
    }
    private Tool tp;			// the page whose command runs
    private ToolLink toolJob;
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
        LinearLayout radio = col, measures = page("Measurements", pad), stats = page("Statistics", pad), space = page("Phase space", pad),
                screen = page("Flipper's screen", pad), logs = page("Files", pad);

        // The radio's files: a log of the phone's own, and the recordings on the Flipper's card.
        text(logs, "A log on this phone: open one for the analysis, or keep the one received now.");
        row = row(logs);
        even(button(row, "Open .zrs", v -> openFile()));
        save = button(row, "Save .zrs", v -> saveLog());
        even(save);
        filesPage(logs, pad, subject("/home/flipper/zarata"), "The recordings on the Flipper: a tap fetches one and opens it in the analysis.");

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

        row = row(stats);
        tMean = tile(row, "Mean, dBm");
        tSd = tile(row, "Deviation, dB");
        tSkew = tile(row, "Skewness");
        tKurt = tile(row, "Excess kurtosis");

        int[] kinds = { ChartView.HISTOGRAM, ChartView.SERIES, ChartView.PORTRAIT, ChartView.RECURRENCE, ChartView.DELAY, ChartView.FNN,
                ChartView.DIVERGENCE, ChartView.CORRELATION, ChartView.CONTINUITY };
        charts = new ChartView[kinds.length];
        for (int i = 0; i < kinds.length; i++) {
            charts[i] = new ChartView(this, kinds[i]);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT);
            lp.topMargin = pad / 2;
            col = kinds[i] == ChartView.SERIES ? radio : kinds[i] == ChartView.HISTOGRAM ? stats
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

        tTests = text(stats, "");
        tTests.setTextSize(15);
        tTests.setLineSpacing(0, 1.25f);
        tTests.setTextIsSelectable(true);
        text(stats, "The tests are read at the 5 % level. The two of the distribution take the readings as independent; "
                + "the two of the order say whether they are.");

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

        // The Flipper's other readers (the user, 2026-12-17: the phone as the Flipper's large display
        // and terminal): each subject has one current file, and pages that read, write and emulate it.
        group("RFID");
        Browser doc = subject("/home/flipper/lfrfid");
        filesPage(page("Files", pad), pad, doc, "The 125 kHz cards saved on the Flipper.");
        readPage(pad, doc, "Hold a 125 kHz card or tag to the Flipper's back, then Read (it looks for 20 s).", "rfid -n 40", ".rfid");
        usePage("Write", pad, doc, "Writes the current file to a blank T5577 tag held to the Flipper's back.", "Write to the tag", "rfid write -f");
        usePage("Emulate", pad, doc, "The Flipper is the card of the current file, for a reader, until Stop.", "Emulate", "rfid emulate -f");
        group("NFC");
        doc = subject("/home/flipper/nfc");
        filesPage(page("Files", pad), pad, doc, "The NFC cards and tags saved on the Flipper.");
        readPage(pad, doc, "Hold a card or a tag to the Flipper's back, then Read (one look: with no card it says so at once).", "nfc -r", ".nfc");
        usePage("Write", pad, doc, "Writes the current file to a card or tag held to the Flipper's back, as the Flipper's NFC app does.", "Write to the card", "nfc -w");
        usePage("Emulate", pad, doc, "The Flipper is the card of the current file, for a reader, for a minute or until Stop.", "Emulate", "nfc emulate -t 60 -f");
        group("1-Wire");
        doc = subject("/home/flipper/ibutton");
        filesPage(page("Files", pad), pad, doc, "The iButton keys saved on the Flipper.");
        readPage(pad, doc, "Hold a key to the Flipper's contacts, then Read (it waits 20 s).", "ikey read -n 80", ".ibtn");
        usePage("Write", pad, doc, "Writes the current file to a blank held on the contacts.", "Write to the blank", "ikey write");
        usePage("Emulate", pad, doc, "The Flipper is the key of the current file, for a reader on the contacts, for a minute or until Stop.",
                "Emulate", "ikey emulate -t 60");
        group("Infrared");
        doc = subject("/home/flipper/infrared");
        filesPage(page("Files", pad), pad, doc, "The infrared remotes saved on the Flipper.");
        remotePage(pad, doc);
        learnPage(pad, doc);
        group("GPIO");
        pinsPage(pad);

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

        clockPage(pad);

        // The files: a directory of the Flipper, a tap fetches a file; a log (.zrs) is opened in the analysis.
        filesPage(page("Files", pad), pad, subject("/home/flipper"), "Files on the Flipper, as Zarata's user there may read them.");

        setContentView(top);
        int page = getPreferences(MODE_PRIVATE).getInt("page", 0);
        choose(page >= 0 && page < pages.getChildCount() ? page : 0);
        made = true;
        refresh();
        if (getIntent() != null && getIntent().getData() != null) load(getIntent().getData());
    }

    /** Keeps each subject's current file, as it is now, for the next time the screen is made. */
    @Override protected void onPause() {
        super.onPause();
        keep();
    }

    private void keep() {
        if (!made) return;
        File dir = new File(getFilesDir(), "current");
        dir.mkdirs();
        android.content.SharedPreferences.Editor e = getPreferences(MODE_PRIVATE).edit();
        for (Browser b : subjects) {
            byte[] c = current(b);
            File f = new File(dir, b.key);
            if (c == null) { f.delete(); continue; }
            try (FileOutputStream out = new FileOutputStream(f)) {
                out.write(c);
            } catch (Exception x) { f.delete(); continue; }
            e.putString("name" + b.key, b.name.getText().toString());
            if (b.at != null && java.util.Arrays.equals(c, b.got)) e.putString("at" + b.key, b.at); else e.remove("at" + b.key);
        }
        e.putInt("page", shownPage);
        e.apply();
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
        if (made && index != shownPage) getPreferences(MODE_PRIVATE).edit().putInt("page", index).apply();
        shownPage = index;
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

    /** The current file's bytes: its text as it was changed here, null when there is none. */
    private byte[] current(Browser b) {
        return b.edit.getVisibility() == View.VISIBLE
                ? b.edit.getText().toString().getBytes(java.nio.charset.StandardCharsets.UTF_8) : b.got;
    }

    /** Writes the current file's line on every page of its subject: the file, and the last word on it. */
    private void shown(Browser b) {
        byte[] c = current(b);
        String n = b.name.getText().toString().trim();
        String line = c == null ? "No current file: read one, or open one on the Files page."
                : "Current file: " + (n.isEmpty() ? "(no name)" : n) + ", " + c.length + " bytes"
                        + (b.at != null && java.util.Arrays.equals(c, b.got) ? ", as on the Flipper" : ", not on the Flipper");
        for (TextView t : b.bars) t.setText(b.said.isEmpty() ? line : line + "\n" + b.said);
        // what the card says, large: its kind and number, and for an NFC tag the link or text it carries
        String about = c == null || c.length > MAX_EDIT ? "" : CardText.summary(new String(c, java.nio.charset.StandardCharsets.UTF_8));
        for (TextView t : b.abouts) {
            if (!about.contentEquals(t.getText())) t.setText(about);
            t.setVisibility(about.isEmpty() ? View.GONE : View.VISIBLE);
        }
    }

    private void say(Browser b, String word) {
        b.said = word;
        shown(b);
    }

    /** Makes these bytes the subject's current file; at is where the Flipper has them, or null. */
    private void setCurrent(Browser b, String name, byte[] got, String at) {
        b.got = got;
        b.at = at;
        b.name.setText(name);
        int odd = 0;
        for (byte v : got) if ((v & 0xFF) < 9 || (v & 0xFF) == 127) odd++;
        boolean text = odd == 0 && got.length <= MAX_EDIT;
        b.edit.setText(text ? new String(got, java.nio.charset.StandardCharsets.UTF_8) : "");
        b.edit.setVisibility(text ? View.VISIBLE : View.GONE);
        shown(b);
        keep();		// at once: a screen can end without a word
    }

    /** The current file of a subject, not yet on a page; home is its directory on the Flipper. */
    private Browser subject(String home) {
        final Browser b = new Browser();
        b.dir = home;
        b.list = new LinearLayout(this);
        b.list.setOrientation(LinearLayout.VERTICAL);
        b.path = new TextView(this);
        b.path.setText(home);
        b.path.setTypeface(android.graphics.Typeface.MONOSPACE);
        b.name = new android.widget.EditText(this);
        b.name.setHint("file name");
        b.name.setSingleLine(true);
        b.edit = new android.widget.EditText(this);
        b.edit.setTypeface(android.graphics.Typeface.MONOSPACE);
        b.edit.setTextSize(13);
        b.edit.setHorizontallyScrolling(true);
        b.edit.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_FLAG_MULTI_LINE
                | android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        b.edit.setVisibility(View.GONE);
        android.text.TextWatcher w = new android.text.TextWatcher() {
            @Override public void beforeTextChanged(CharSequence c, int a, int n, int m) { }
            @Override public void onTextChanged(CharSequence c, int a, int n, int m) { }
            @Override public void afterTextChanged(android.text.Editable e) { shown(b); }
        };
        b.edit.addTextChangedListener(w);
        b.name.addTextChangedListener(w);
        // what it held when the app's screen was closed: Android may end a screen that is left
        b.key = home.replace('/', '_');
        subjects.add(b);
        File kept = new File(new File(getFilesDir(), "current"), b.key);
        android.content.SharedPreferences prefs = getPreferences(MODE_PRIVATE);
        if (kept.isFile() && kept.length() <= MAX_SEND) {
            try (java.io.FileInputStream in = new java.io.FileInputStream(kept)) {
                byte[] got = new byte[(int) kept.length()];
                int n = 0;
                for (int r; n < got.length && (r = in.read(got, n, got.length - n)) > 0; ) n += r;
                if (n == got.length) {
                    b.said = "Kept from the last time.";
                    setCurrent(b, prefs.getString("name" + b.key, ""), got, prefs.getString("at" + b.key, null));
                }
            } catch (Exception e) { /* none kept */ }
        }
        return b;
    }

    /** At the top of each page of a subject: its current file, and the two ways to keep it. */
    private void bar(LinearLayout col, final Browser b) {
        TextView t = text(col, "");
        t.setTextSize(15);
        t.setTextIsSelectable(true);
        b.bars.add(t);
        LinearLayout row = row(col);
        even(button(row, "Save to phone", v -> {
            if (fileJob != null && fb == b && b.fetching) {
                b.after = () -> ((Button) v).performClick();	// the file is on its way: saved when it is here
                say(b, "The file is still coming from the Flipper: it is saved when it is here.");
                return;
            }
            if (current(b) == null) { say(b, "Nothing to save yet."); return; }
            docFor = b;
            Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("application/octet-stream");
            i.putExtra(Intent.EXTRA_TITLE, b.name.getText().toString().trim());
            startActivityForResult(i, REQ_COPY);
        }));
        even(button(row, "Save to Flipper", v -> toFlipper(b, true, null)));
        TextView about = text(col, "");
        about.setTextSize(18);
        about.setTextIsSelectable(true);
        about.setAutoLinkMask(android.text.util.Linkify.WEB_URLS | android.text.util.Linkify.EMAIL_ADDRESSES);
        about.setLinksClickable(true);
        b.abouts.add(about);
        shown(b);
    }

    /**
     * Has the Flipper hold the current file, then gives its path there to then. A file the Flipper
     * already has unchanged is not sent again, unless it is to be saved anew (under another name).
     */
    private void toFlipper(final Browser b, boolean anew, java.util.function.Consumer<String> then) {
        byte[] bytes = current(b);
        if (bytes == null) { say(b, "No current file yet."); return; }
        String n = b.name.getText().toString().trim();
        boolean same = b.at != null && java.util.Arrays.equals(bytes, b.got);
        if (same && (!anew || b.at.equals(FileLink.join(b.dir, n)))) {
            if (then != null) then.accept(b.at); else say(b, "The Flipper has it already, as " + b.at + ".");
            return;
        }
        if (n.isEmpty() || n.indexOf('/') >= 0) { say(b, "The file needs a name (Files page), without '/'."); return; }
        String path = FileLink.join(b.dir, n);
        if (fileAsk(b, FileLink.put(path), FileLink.storing(bytes), "Sending " + bytes.length + " bytes to the Flipper… (press OK there if it asks)")) {
            fileName = path;
            b.sent = bytes;
            b.then = then;
        }
    }

    /** The Files page of a subject: the current file to name and change, the phone's files and the Flipper's. */
    private void filesPage(LinearLayout col, int pad, final Browser b, String what) {
        final String home = b.dir;
        bar(col, b);
        col.addView(b.name);
        LinearLayout row = row(col);
        even(button(row, "Open from phone", v -> {
            docFor = b;
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("*/*");
            startActivityForResult(i, REQ_SEND);
        }));
        even(button(row, "New", v -> { setCurrent(b, "", new byte[0], null); say(b, "A new text: name it, write it below, save it."); }));
        col.addView(b.edit);
        text(col, what + " A tap opens a file as the current one. The first request waits for OK on the Flipper.");
        row = row(col);
        even(button(row, "Up", v -> fileList(b, FileLink.parent(b.dir))));
        even(button(row, "Refresh", v -> fileList(b, b.dir)));
        even(button(row, "Home", v -> fileList(b, home)));
        col.addView(b.path);
        col.addView(b.list);
    }

    /** What the documents of the phone answered: where to keep the current file, or which file becomes it. */
    private void document(int req, final Uri uri) {
        final Browser b = docFor;
        if (b == null) return;
        if (req == REQ_COPY) {
            byte[] bytes = current(b);
            try (java.io.OutputStream out = getContentResolver().openOutputStream(uri)) {
                out.write(bytes);
                say(b, "Saved on the phone (" + bytes.length + " bytes).");
            } catch (Exception e) {
                say(b, "Cannot save: " + e.getMessage());
            }
            return;
        }
        String shown = null;
        try (android.database.Cursor c = getContentResolver().query(uri, new String[] { android.provider.OpenableColumns.DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst()) shown = c.getString(0);
        } catch (Exception e) { /* no name: the user gives one */ }
        final String name = shown == null ? "" : shown.replace('/', '_');
        worker.execute(() -> {
            byte[] bytes = null;
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                ByteArrayOutputStream out = new ByteArrayOutputStream();
                byte[] buf = new byte[8192];
                for (int n; in != null && (n = in.read(buf)) > 0 && out.size() <= MAX_SEND; ) out.write(buf, 0, n);
                if (in != null && out.size() <= MAX_SEND) bytes = out.toByteArray();
            } catch (Exception e) { /* bytes stay null */ }
            final byte[] got = bytes;
            ui.post(() -> {
                if (got == null) { say(b, "Cannot read that file, or it is larger than 1 MB."); return; }
                b.said = "Opened from the phone.";
                setCurrent(b, name, got, null);
            });
        });
    }

    // --- the Flipper's readers: pages that run rfid, ikey, ir and gpio there ---

    private Tool tool(LinearLayout col, int pad) {
        Tool t = new Tool();
        t.note = text(col, "");
        t.out = new TextView(this);
        t.out.setTypeface(android.graphics.Typeface.MONOSPACE);
        t.out.setTextSize(17);		// read from across a room
        t.out.setTextIsSelectable(true);
        t.out.setPadding(0, pad / 2, 0, pad / 2);
        col.addView(t.out);
        return t;
    }

    private void toolRun(Tool t, String line, java.util.function.BiConsumer<Integer, String> done) {
        if (!connected) { t.note.setText("Not connected."); return; }
        if (!ble.hasShell()) { t.note.setText("This Flipper has no phone link."); return; }
        byte[] r = ToolLink.request(line);
        if (r == null) { t.note.setText("Too long for a request: " + line); return; }
        if (toolJob != null) {		// one at a time: the Flipper hears no second request beside a command
            t.note.setText(tp == t ? "The command before has not ended: Stop ends it." : "A command of another page has not ended: stop it there first.");
            return;
        }
        final ToolLink job = new ToolLink();
        tp = t;
        toolJob = job;
        t.done = done;
        t.out.setText("");
        t.note.setText("Asked for: " + line + "\nPress OK on the Flipper if it asks.");
        ble.writeLink(ZarataGatt.CH_TOOL, r);
        ui.postDelayed(() -> {
            if (toolJob == job && !job.started)
                t.note.setText("No answer yet. Is Zarata open on the Flipper at its list, with Phone link on? Press OK there if it asks.");
        }, 6000);
    }

    /** Stops the page's command; one the Flipper never started is given up here. */
    private void toolStop(Tool t) {
        if (toolJob == null || tp != t) return;
        if (connected) ble.writeLink(ZarataGatt.CH_TOOL, ToolLink.stop());
        if (!toolJob.started) { toolJob = null; t.note.setText("Given up."); }
    }

    private void toolRecord(byte[] r) {
        ToolLink job = toolJob;
        Tool t = tp;
        if (job == null || t == null) return;
        boolean ran = job.started;
        int what = job.feed(r);
        if (r.length > 0 && r[0] == 'O') t.out.setText(job.text());
        if (what == ToolLink.MORE) {
            if (job.started && !ran) t.note.setText("Running on the Flipper…");
            return;
        }
        toolJob = null;
        t.note.setText(ToolLink.why(job.status));
        if (t.done != null) t.done.accept(job.status, job.text());
    }

    /** Runs a command on the current file, once the Flipper has it. */
    private void onCurrent(final Browser b, final Tool t, final String command, final java.util.function.BiConsumer<Integer, String> done) {
        if (current(b) == null) { t.note.setText("No current file: read one, or open one on the Files page."); return; }
        toFlipper(b, false, path -> {
            if (!ToolLink.word(ToolLink.arg(path))) { t.note.setText("A name with a space in it cannot be given to the command: rename the file."); return; }
            toolRun(t, command + " " + ToolLink.arg(path), done);
        });
    }

    /** A page that reads what is held to a reader: it becomes the current file (kept on the Flipper as last, or as named). */
    private void readPage(int pad, final Browser b, String what, final String command, final String ext) {
        LinearLayout col = page("Read", pad);
        bar(col, b);
        text(col, what);
        final android.widget.EditText name = new android.widget.EditText(this);
        name.setHint("name on the Flipper (empty: last)");
        name.setSingleLine(true);
        col.addView(name);
        final Tool[] t = { null };
        final String home = b.dir;
        LinearLayout row = row(col);
        even(button(row, "Read", v -> {
            String n = name.getText().toString().trim();
            if (!n.isEmpty() && (!ToolLink.word(n) || n.indexOf('/') >= 0)) { t[0].note.setText("A name of letters and digits, please: no spaces, no '/'."); return; }
            final String file = FileLink.join(home, (n.isEmpty() ? "last" : n) + ext);
            toolRun(t[0], command + " -o " + ToolLink.arg(file), (status, said) -> {
                if (status != 0) return;
                t[0].note.setText("Read: it becomes the current file.");
                fileFetch(b, file);
            });
        }));
        even(button(row, "Stop", v -> toolStop(t[0])));
        t[0] = tool(col, pad);
    }

    /** A page that gives the current file to a command: write it to a blank, or be it for a reader. */
    private void usePage(String title, int pad, final Browser b, String what, String verb, final String command) {
        LinearLayout col = page(title, pad);
        bar(col, b);
        text(col, what);
        final Tool[] t = { null };
        LinearLayout row = row(col);
        even(button(row, verb, v -> onCurrent(b, t[0], command, null)));
        even(button(row, "Stop", v -> toolStop(t[0])));
        t[0] = tool(col, pad);
    }

    /** Infrared: the signals of the current remote file as buttons; a tap sends one. */
    private void remotePage(int pad, final Browser b) {
        LinearLayout col = page("Remote", pad);
        bar(col, b);
        text(col, "The current file as a remote: list its signals, tap one to send it.");
        final Tool[] t = { null };
        final LinearLayout keys = new LinearLayout(this);
        keys.setOrientation(LinearLayout.VERTICAL);
        LinearLayout row = row(col);
        even(button(row, "Signals", v -> onCurrent(b, t[0], "ir list", (status, text) -> {
            keys.removeAllViews();
            if (status != 0 || b.at == null) return;
            final String file = ToolLink.arg(b.at);
            LinearLayout line = null;
            for (final String name : ToolLink.signals(text)) {
                if (line == null || line.getChildCount() == 3) line = row(keys);
                Button k = button(line, name, w -> {
                    if (!ToolLink.word(name)) t[0].note.setText("A signal with a space in its name cannot be sent from here.");
                    else toolRun(t[0], "ir send " + file + " " + name, null);
                });
                even(k);
                k.setTextSize(16);
            }
            t[0].out.setText("");
            t[0].note.setText(keys.getChildCount() == 0 ? "No signals in this file." : "Tap a signal to send it.");
        })));
        even(button(row, "Stop", v -> toolStop(t[0])));
        col.addView(keys);
        t[0] = tool(col, pad);
    }

    /** Infrared: one frame of a remote pointed at the Flipper, added to the current file under a name. */
    private void learnPage(int pad, final Browser b) {
        LinearLayout col = page("Learn", pad);
        bar(col, b);
        text(col, "Point a remote at the Flipper, tap Learn and press the remote's key once: the signal is added to the "
                + "current file (with none, to learned.ir).");
        final android.widget.EditText name = new android.widget.EditText(this);
        name.setHint("signal (a name, as Power)");
        name.setSingleLine(true);
        col.addView(name);
        final Tool[] t = { null };
        final String home = b.dir;
        LinearLayout row = row(col);
        even(button(row, "Learn", v -> {
            final String n = name.getText().toString().trim();
            if (!ToolLink.word(n)) { t[0].note.setText("A name for the signal, please: no spaces."); return; }
            final java.util.function.Consumer<String> learn = path -> {
                if (!ToolLink.word(ToolLink.arg(path))) { t[0].note.setText("A file name with a space in it cannot be given to the command."); return; }
                toolRun(t[0], "ir learn " + ToolLink.arg(path) + " " + n, (status, said) -> { if (status == 0) fileFetch(b, path); });
            };
            if (current(b) == null) learn.accept(FileLink.join(home, "learned.ir")); else toFlipper(b, false, learn);
        }));
        even(button(row, "Stop", v -> toolStop(t[0])));
        t[0] = tool(col, pad);
    }

    /** GPIO: the header's pins, their levels, and what each is to be. */
    private void pinsPage(int pad) {
        LinearLayout col = page("Pins", pad);
        text(col, "The pins of the Flipper's header. in, up and down make a pin an input (free, pulled up, pulled down); "
                + "0 and 1 drive it, so mind what is wired to it; off lets it go.");
        final Tool[] t = { null };
        final LinearLayout table = new LinearLayout(this);
        table.setOrientation(LinearLayout.VERTICAL);
        final Runnable[] list = { null };
        list[0] = () -> toolRun(t[0], "gpio", (status, text) -> {
            if (status != 0) return;
            table.removeAllViews();
            for (final ToolLink.Pin pin : ToolLink.pins(text)) {
                TextView line = text(table, pin.port.toUpperCase(java.util.Locale.ROOT) + "   pin " + pin.header + "   reads " + pin.level);
                line.setTextSize(20);
                line.setTypeface(android.graphics.Typeface.MONOSPACE);
                LinearLayout row = row(table);
                for (final String mode : new String[] { "in", "up", "down", "0", "1", "off" })
                    even(button(row, mode, v -> toolRun(t[0], "gpio " + pin.port + " " + mode,
                            (st, said) -> { if (st == 0) list[0].run(); })));
            }
            if (table.getChildCount() > 0) { t[0].out.setText(""); t[0].note.setText("Read just now. Refresh reads the levels again."); }
        });
        LinearLayout row = row(col);
        even(button(row, "Refresh", v -> list[0].run()));
        even(button(row, "Stop", v -> toolStop(t[0])));
        col.addView(table);
        t[0] = tool(col, pad);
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

    /** One line of the tests' table: the statistic, p, and what it says at the 5 % level. */
    private static String test(String name, Stats.Test t, String kept, String rejected) {
        if (t == null) return name + ": cannot be made on these readings";
        String p = t.p < 0.0001 ? "p < 0.0001" : String.format(java.util.Locale.ROOT, "p = %.4f", t.p);
        String stat = t.df > 0 ? String.format(java.util.Locale.ROOT, "\u03c7\u00b2 = %.1f, %d d.f.", t.stat, t.df)
                : String.format(java.util.Locale.ROOT, "z = %+.2f", t.stat);
        return name + ": " + stat + ", " + p + "\n    \u2192 " + (t.p < 0.05 ? rejected : kept);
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
        Stats st = pics && last != null ? last.stats : null;
        tMean.setText(st == null ? "-" : String.format(java.util.Locale.ROOT, "%.1f", st.mean));
        tSd.setText(st == null ? "-" : String.format(java.util.Locale.ROOT, "%.2f", st.sd));
        tSkew.setText(st == null ? "-" : String.format(java.util.Locale.ROOT, "%+.2f", st.skewness));
        tKurt.setText(st == null ? "-" : String.format(java.util.Locale.ROOT, "%+.2f", st.kurtosis));
        tTests.setText(st == null ? "The tests come with the analysis." :
                "Is the distribution normal?\n"
                + test("Chi-square on the histogram", st.chiSquare, "as a normal distribution", "not a normal distribution") + "\n"
                + test("Jarque-Bera (skewness, kurtosis)", st.jarqueBera, "as a normal distribution", "not a normal distribution") + "\n\n"
                + "Does a reading tell the next?\n"
                + test("Runs about the median", st.runs, "in no order", "in an order: not independent") + "\n"
                + test("Ljung-Box, " + (st.ljungBox == null ? 0 : st.ljungBox.df) + " lags", st.ljungBox, "uncorrelated", "correlated in time"));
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

    // --- the Flipper's clock ---

    private void clockPage(int pad) {
        clock = ClockLink.load(getPreferences(MODE_PRIVATE).getString("clock", null));
        LinearLayout col = page("Clock", pad);
        text(col, "The Flipper's clock against this phone's. Measured now and then (also at each connection), the difference "
                + "shows how the Flipper's clock drifts. Set gives it the phone's time and starts a new count.");
        LinearLayout row = row(col);
        tClock = tile(row, "Flipper's clock");
        tOffset = tile(row, "Ahead of the phone");
        row = row(col);
        tDrift = tile(row, "Drift");
        row = row(col);
        even(button(row, "Measure", v -> clockAsk(false)));
        even(button(row, "Set from phone", v -> {
            if (!connected || !ble.hasShell()) { clockNote.setText("Not connected."); return; }
            clockNote.setText("Asked to set the clock: press OK on the Flipper if it asks.");
            ble.writeLink(ClockLink.CH, ClockLink.set(System.currentTimeMillis()));
        }));
        clockNote = text(col, "");
        clockLog = text(col, "");
        clockLog.setTypeface(android.graphics.Typeface.MONOSPACE);
        clockLog.setTextSize(12);
        clockLog.setTextIsSelectable(true);
        clockShow();
    }

    private void clockAsk(boolean afterSet) {
        if (!connected || !ble.hasShell()) { clockNote.setText("Not connected."); return; }
        clockAfterSet = afterSet;
        clockAsked = true;
        ble.writeLink(ClockLink.CH, ClockLink.ask());
        ui.postDelayed(() -> { if (clockAsked) clockNote.setText("No answer: is Zarata open on the Flipper, with Phone link on?"); }, 4000);
    }

    private void clockRecord(byte[] r) {
        long now = System.currentTimeMillis(), secs = ClockLink.told(r);
        int status = ClockLink.status(r);
        if (status == 0) { clockNote.setText("The clock is set; measuring…"); clockAsk(true); }
        else if (status > 0) clockNote.setText(status == 13 ? "Refused on the Flipper." : "The Flipper could not set its clock (status " + status + ").");
        if (secs < 0 || !clockAsked) return;
        clockAsked = false;
        ClockLink.Entry e = clock.add(secs, now, clockAfterSet);
        getPreferences(MODE_PRIVATE).edit().putString("clock", clock.save()).apply();
        tClock.setText(new java.text.SimpleDateFormat("HH:mm:ss", java.util.Locale.ROOT).format(new java.util.Date(secs * 1000)));
        clockNote.setText(clockAfterSet ? "Set from the phone: a new count starts here."
                : e.base && clock.entries.size() > 1 ? "The clock was set meanwhile: a new count starts here."
                : Double.isNaN(clock.driftPpm(10 * 60_000)) ? "Measured. The drift shows once two measurements of a count are 10 minutes apart." : "Measured.");
        clockShow();
    }

    private void clockShow() {
        java.text.SimpleDateFormat f = new java.text.SimpleDateFormat("yyyy-MM-dd HH:mm", java.util.Locale.ROOT);
        int n = clock.entries.size();
        tOffset.setText(n == 0 ? "-" : String.format(java.util.Locale.ROOT, "%+.2f s", clock.entries.get(n - 1).offsetMs / 1000.0));
        double ppm = clock.driftPpm(10 * 60_000);
        ClockLink.Entry from = clock.since();
        tDrift.setText(Double.isNaN(ppm) ? "-"
                : String.format(java.util.Locale.ROOT, "%+.1f ppm  (%+.2f s a day; %+.0f steps of rtc cal would mend it)",
                        ppm, ppm * 0.0864, -ppm / ClockLink.CAL_STEP_PPM));
        StringBuilder s = new StringBuilder(from == null ? "" : "Counted since " + f.format(new java.util.Date(from.atMs)) + "\n\n");
        for (int i = n - 1; i >= Math.max(0, n - 12); i--) {
            ClockLink.Entry e = clock.entries.get(i);
            s.append(f.format(new java.util.Date(e.atMs))).append(String.format(java.util.Locale.ROOT, "  %+8.2f s", e.offsetMs / 1000.0))
                    .append(e.base ? "  new count" : "").append('\n');
        }
        clockLog.setText(s);
    }

    // --- the Flipper's files ---

    private boolean fileAsk(Browser b, byte[] request, FileLink job, String note) {
        if (!connected) { say(b, "Not connected."); return false; }
        if (!ble.hasShell()) { say(b, "This Flipper has no phone link."); return false; }
        if (request == null) { say(b, "The path is too long for a request."); return false; }
        if (fb != null && fb != b && fileJob != null) say(fb, "Left for a request of another subject.");
        if (fb != null) { fb.fetching = false; fb.after = null; }
        fb = b;
        fileJob = job;
        b.then = null;
        say(b, note);
        ble.writeLink(ZarataGatt.CH_FILES, request);
        // an answer that does not start: say what to look at, the request stays open
        ui.postDelayed(() -> {
            if (fileJob == job && job.entries.isEmpty() && job.size < 0 && job.taken() < 0)
                say(b, "No answer yet. Is Zarata open on the Flipper, with Phone link on? Press OK there if it asks.");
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

    /** Opens a file of the Flipper as the subject's current file. */
    private void fileFetch(Browser b, String path) {
        String name = new File(path).getName();
        if (fileAsk(b, FileLink.request(false, path), FileLink.fetching(), "Fetching " + name + "…")) {
            fileName = name;
            b.asked = path;
            b.fetching = true;
        }
    }

    private void fileRecord(byte[] r) {
        FileLink job = fileJob;
        final Browser b = fb;
        if (job == null || b == null) return;
        int was = job.taken();
        int what = job.feed(r);
        for (byte[] more; (more = job.next()) != null; ) ble.writeLink(ZarataGatt.CH_FILES, more);
        if (what == FileLink.MORE && job.taken() / 1024 != was / 1024) say(b, "Sending: the Flipper has " + job.taken() + " bytes");
        if (what == FileLink.STORED) {
            fileJob = null;
            b.got = b.sent;
            b.at = fileName;
            say(b, "Saved on the Flipper as " + fileName + ".");
            java.util.function.Consumer<String> then = b.then;
            b.then = null;
            if (then != null) then.accept(fileName);
            return;
        }
        if (what == FileLink.MORE) {
            if (job.size > 0 && r.length > 0 && r[0] == 'D' && job.data.size() / 1024 != (job.data.size() - r.length + 1) / 1024)
                say(b, "Fetching " + fileName + ": " + job.data.size() + " of " + job.size + " bytes");
            return;
        }
        fileJob = null;
        b.fetching = false;
        Runnable after = b.after;
        b.after = null;
        if (what == FileLink.FAILED) { say(b, "The Flipper says: " + FileLink.why(job.status) + "."); return; }
        if (what == FileLink.LISTED) {
            java.util.Collections.sort(job.entries, (p, q) -> p.dir != q.dir ? (p.dir ? -1 : 1) : p.name.compareTo(q.name));
            for (FileLink.Entry e : job.entries) {
                Button row = button(b.list, e.dir ? e.name + "/" : e.name + "   " + e.size + " B",
                        v -> { if (e.dir) fileList(b, FileLink.join(b.dir, e.name)); else fileFetch(b, FileLink.join(b.dir, e.name)); });
                row.setBackground(null);
                row.setAllCaps(false);
                row.setTypeface(android.graphics.Typeface.MONOSPACE);
                row.setGravity(android.view.Gravity.START | android.view.Gravity.CENTER_VERTICAL);
            }
            say(b, job.entries.isEmpty() ? "An empty directory." : job.entries.size() + " entries. Tap a file to open it.");
            return;
        }
        byte[] got = job.data.toByteArray();
        if (Zrs1.parse(got) != null) {		// a log: the radio's current file, opened in the analysis
            File dir = new File(getExternalFilesDir(null), "flipper");
            File f = new File(dir, fileName);
            try {
                dir.mkdirs();
                try (FileOutputStream out = new FileOutputStream(f)) { out.write(got); }
            } catch (Exception e) {
                say(b, "Cannot keep the log: " + e.getMessage());
                return;
            }
            b.said = "Opened in the analysis.";
            setCurrent(b, fileName, got, b.asked);
            load(Uri.fromFile(f));
            choose(0);
            return;
        }
        b.said = "Opened from the Flipper.";
        setCurrent(b, fileName, got, b.asked);
        if (after != null) after.run();
    }

    @Override public void onLink(int channel, byte[] bytes) {
        ui.post(() -> {
            if (channel == ZarataGatt.CH_FILES) fileRecord(bytes);
            if (channel == ZarataGatt.CH_TOOL) toolRecord(bytes);
            if (channel == ClockLink.CH) clockRecord(bytes);
            if (channel == ZarataGatt.CH_SHELL) shellPrint(new String(bytes, java.nio.charset.StandardCharsets.ISO_8859_1));
        });
    }

    @Override public void onState(String text) { ui.post(() -> status.setText(text)); }

    @Override public void onReady(int mtu) {
        ui.post(() -> {
            connected = true;
            status.setText("Connected (MTU " + mtu + ")");
            refresh();
            ui.postDelayed(() -> { if (connected && ble.hasShell()) clockAsk(false); }, 1500);	// one measurement for each connection
        });
    }

    @Override public void onDisconnected() {
        ui.post(() -> {
            connected = false;
            status.setText("Not connected");
            if (toolJob != null && tp != null) tp.note.setText("The link went: the Flipper stops the command.");
            toolJob = null;
            refresh();
        });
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
        if (result != RESULT_OK || data == null || data.getData() == null) return;
        if (req == REQ_OPEN) load(data.getData());
        if (req == REQ_COPY || req == REQ_SEND) document(req, data.getData());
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
