package org.galtzagorriak.zarata.core;

import java.util.Arrays;
import java.util.List;
import java.util.Random;

/** Host tests of the core, run by Android/test.sh with plain java (no test library). */
public final class CoreTest {
    private static int checks, failed;

    private static void check(boolean ok, String what) {
        checks++;
        if (!ok) { failed++; System.out.println("FAIL " + what); }
    }

    private static byte[] cat(byte[]... parts) {
        int n = 0;
        for (byte[] p : parts) n += p.length;
        byte[] out = new byte[n];
        n = 0;
        for (byte[] p : parts) { System.arraycopy(p, 0, out, n, p.length); n += p.length; }
        return out;
    }

    private static double[] round3(double[] a) {
        double[] r = new double[a.length];
        for (int i = 0; i < a.length; i++) r[i] = Math.rint(a[i] * 1000) / 1000;
        return r;
    }

    private static byte[] u32(long v) {
        return new byte[] { (byte) v, (byte) (v >> 8), (byte) (v >> 16), (byte) (v >> 24) };
    }

    private static byte[] header() {
        return cat(new byte[] { 'Z', 'R', 'S', '1' }, u32(433_920_000), new byte[] { 33, 0, 0, 0 }, u32(1_700_000_000));
    }

    private static byte[] frame(int off, byte[] log, int from, int to) {
        return cat(u32(off), Arrays.copyOfRange(log, from, to));
    }

    public static void main(String[] args) {
        // the header
        Zrs1 h = Zrs1.parse(header());
        check(h != null && h.freqHz == 433_920_000 && h.intervalMs == 33 && h.startUnix == 1_700_000_000, "header parses");
        check(Zrs1.parse(new byte[16]) == null, "no magic, no header");
        check(Zrs1.parse(new byte[] { 'Z', 'R', 'S', '1' }) == null, "short header");

        // the assembler: frames out of order, twice, with a hole
        byte[] data = new byte[40];
        for (int i = 0; i < 40; i++) data[i] = (byte) (-60 - i % 5);
        byte[] log = cat(header(), data);
        StreamAssembler a = new StreamAssembler();
        check(a.feed(frame(0, log, 0, 20)), "frame 0");
        check(a.feed(frame(36, log, 36, 56)), "frame 36 (20..35 skipped)");
        check(a.firstGap() == 20 && !a.complete() && a.size() == 56, "the hole is seen");
        check(a.header() != null, "the header is there");
        check(a.readings().length == 4, "readings stop at the hole");
        check(a.feed(frame(20, log, 20, 36)) && a.feed(frame(20, log, 20, 36)), "the hole filled, and a duplicate");
        check(a.complete() && Arrays.equals(log, a.toFileBytes()), "the log is whole");
        check(a.readings().length == 40 && a.readings()[39] == -64.0, "40 readings");
        check(!a.feed(new byte[] { 1, 2 }), "a short frame is refused");
        check(!a.feed(cat(u32(StreamAssembler.MAX_LOG), new byte[] { 1 })), "an offset past the limit is refused");
        StreamAssembler nohdr = new StreamAssembler();
        nohdr.feed(frame(8, log, 8, 30));
        check(nohdr.header() == null && nohdr.readings().length == 0, "no header before its bytes came");
        // a big frame far away grows the buffer
        StreamAssembler far = new StreamAssembler();
        check(far.feed(cat(u32(10000), new byte[200])) && far.size() == 10200 && far.firstGap() == 0, "far frame");

        // "no reading" bytes
        byte[] gaps = cat(header(), new byte[] { -128, -50, -128, -70 });
        check(Arrays.equals(new double[] { -50, -50, -50, -70 }, Zrs1.readings(gaps, gaps.length)), "missing readings filled");
        byte[] none = cat(header(), new byte[] { -128, -128 });
        check(Zrs1.readings(none, none.length).length == 0, "no valid reading");
        check(Zrs1.readings(header(), 16).length == 0, "header only");

        // CONTROL and SHOW bytes
        check(Arrays.equals(new byte[] { 1, 0x00, 0x2F, 0x2F, 0x19 }, Proto.start(0x192F2F00L)), "start");
        check(Arrays.equals(new byte[] { 3, 0x10, 0x01, 0, 0 }, Proto.resume(0x110)), "resume");
        check(Arrays.equals(new byte[] { 2 }, Proto.stop()), "stop");
        byte[] page = new byte[1024];
        for (int i = 0; i < 1024; i++) page[i] = (byte) i;
        List<byte[]> w = Proto.bitmap(page, 128);
        check(w.size() == 8 && w.get(3)[0] == 2 && w.get(1)[1] == (byte) 0x80 && w.get(1)[2] == 0 && w.get(7).length == 131, "bitmap chunks");
        check(w.get(2)[1] == 0 && w.get(2)[2] == 1 && w.get(2)[3] == 0, "offset 256 little-endian");
        List<byte[]> odd = Proto.bitmap(page, 241);
        check(odd.size() == 5 && odd.get(4).length == 3 + 1024 - 4 * 241, "bitmap chunks at MTU 247");
        check(Proto.hint("hi!!").length == 5 && Proto.hint("xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx").length == 21, "hint length");
        check(Proto.hint("aąb")[2] == '?', "hint: non-ASCII");
        List<byte[]> pts = Proto.points(new int[] { 1, 2, 3, 4, 200, 1 }, 100);
        check(pts.size() == 1 && Arrays.equals(new byte[] { 1, 1, 2, 3, 4 }, pts.get(0)), "points, one outside dropped");
        check(Proto.points(new int[] { 1, 1, 2, 2, 3, 3 }, 2).size() == 2, "points split");
        check(Proto.picture(page, "t", 128).size() == 11 && Proto.picture(page, null, 128).size() == 10, "picture frames");

        // the page layout: bit 0 is the top pixel
        PageBitmap b = new PageBitmap();
        b.set(5, 0); b.set(5, 9); b.set(-1, 0); b.set(128, 0); b.set(0, 64);
        check(b.data[5] == 1 && b.data[128 + 5] == 2 && b.get(5, 9) && !b.get(5, 8) && !b.get(200, 0), "page layout");
        PageBitmap l = new PageBitmap();
        l.line(0, 0, 127, 63);
        check(l.get(0, 0) && l.get(127, 63) && l.get(64, 32), "line");

        // analysis: a noisy sine of period 50
        Random rnd = new Random(42);
        double[] sine = new double[1500];
        for (int i = 0; i < sine.length; i++) sine[i] = 20 * Math.sin(2 * Math.PI * i / 50.0) - 70 + rnd.nextGaussian() * 0.5;
        int tmi = PhaseSpace.tauFromMutualInformation(sine, 100), tac = PhaseSpace.tauFromAutocorrelation(sine, 100);
        // the MI of a sine has a broad flat floor: only ask for a lag below half a period
        check(tmi >= 2 && tmi <= 25, "tau from MI: " + tmi);
        check(tac >= 8 && tac <= 18, "tau from autocorrelation: " + tac);
        check(Math.abs(PhaseSpace.autocorrelation(sine, 50)[50] - 1) < 0.1, "autocorrelation at one period");
        check(PhaseSpace.fnnFraction(sine, 1, 12) > 0.2, "FNN m=1: " + PhaseSpace.fnnFraction(sine, 1, 12));
        check(PhaseSpace.fnnFraction(sine, 2, 12) < 0.1, "FNN m=2: " + PhaseSpace.fnnFraction(sine, 2, 12));
        check(PhaseSpace.dimensionFromFnn(sine, 12, 6, 0.1) == 2, "dimension 2");
        check(Double.isNaN(PhaseSpace.fnnFraction(new double[5], 1, 1)), "FNN: too few points");
        double[] flat = new double[300];
        check(PhaseSpace.tauFromMutualInformation(flat, 100) == 1 && PhaseSpace.tauFromAutocorrelation(flat, 100) == 1, "a constant series");
        check(PhaseSpace.embed(sine, 3, 12).length == 1500 - 24 && PhaseSpace.embed(new double[3], 3, 5).length == 0, "embed");

        // drawing
        PageBitmap img = Render.attractor(sine, 12, 400);
        check(!img.isEmpty(), "attractor drawn");
        boolean[][] rm = PhaseSpace.recurrence(sine, 2, 12, 0.1, 400);
        check(rm.length > 300 && rm[7][7], "recurrence matrix, diagonal set");
        check(!Render.recurrencePlot(rm).isEmpty(), "recurrence plot drawn");
        check(Render.attractor(new double[1], 12, 400).isEmpty() && Render.recurrencePlot(new boolean[0][]).isEmpty(), "nothing to draw");
        check(!Render.attractor(flat, 1, 400).isEmpty(), "a constant series draws a dot");

        // whole-dBm readings, as the radio gives them: exact repeats must still count
        double[] whole = new double[sine.length];
        for (int i = 0; i < whole.length; i++) whole[i] = Math.rint(sine[i]);
        double w1 = PhaseSpace.fnnFraction(whole, 1, 12), w2 = PhaseSpace.fnnFraction(whole, 2, 12);
        check(w1 > 0.2, "FNN of whole dBm, m=1: " + w1);
        check(w2 < 0.1, "FNN of whole dBm, m=2: " + w2);
        check(PhaseSpace.fnnFraction(flat, 1, 1) == 0.0, "FNN of a constant series is 0");

        // the Lyapunov exponent and the correlation dimension: Lorenz against a sine
        double[] lz = new double[6000];
        {
            double X = 1, Y = 1, Z = 1, dt = 0.002;
            for (int i = 0, k = 0; k < lz.length; i++) {
                double dX = 10 * (Y - X), dY = X * (28 - Z) - Y, dZ = X * Y - 8.0 / 3 * Z;
                X += dX * dt; Y += dY * dt; Z += dZ * dt;
                if (i > 5000 && i % 10 == 0) lz[k++] = X;	// a reading every 0.02 time units
            }
        }
        Chaos cl = Chaos.run(lz, 3, 8);
        double perUnit = cl.lyapunov / 0.02;
        System.out.println("  Lorenz: lambda " + perUnit + " per time unit (0.9 in the books), D2 " + cl.dimension
                + " (2.05), fit " + cl.fitFrom + ".." + cl.fitTo);
        check(perUnit > 0.6 && perUnit < 1.6, "Lorenz: Lyapunov exponent " + perUnit);
        check(cl.dimension > 1.7 && cl.dimension < 2.4, "Lorenz: correlation dimension " + cl.dimension);
        Chaos cs = Chaos.run(sine, 3, 12);
        System.out.println("  sine: lambda " + cs.lyapunov + " per reading, D2 " + cs.dimension);
        check(Math.abs(cs.lyapunov) < cl.lyapunov / 3, "sine: next to no divergence, " + cs.lyapunov + " against " + cl.lyapunov);
        check(cs.dimension > 0.8 && cs.dimension < 1.5, "sine: dimension about 1, " + cs.dimension);
        check(Chaos.run(new double[100], 3, 12) == null, "too short for the exponent");
        Chaos cf = Chaos.run(flat, 2, 1);
        check(cf != null && Double.isNaN(cf.dimension), "a constant series has no dimension to fit");
        check(Chaos.resolution(whole) == 1.0, "whole dBm: resolution 1");

        // the frequency chooser: only what the radio can listen on
        check(Bands.allowed(433_920_000L) && !Bands.allowed(666_000_000L) && !Bands.allowed(299_999_999L), "allowed");
        check(Bands.nearest(666_000_000L) == 779_000_000L && Bands.nearest(500_000_000L) == 464_000_000L
                && Bands.nearest(1) == 300_000_000L && Bands.nearest(2_000_000_000L) == 928_000_000L, "nearest edge");
        check(Bands.at(-1) == 300_000_000L && Bands.at(0) == 300_000_000L && Bands.at(1) == 928_000_000L
                && Bands.at(7) == 928_000_000L, "the ends of the line");
        boolean inside = true, back = true;
        for (int k = 0; k <= 2000; k++) {
            long f = Bands.at(k / 2000.0);
            if (!Bands.allowed(f) || f % Bands.STEP != 0) inside = false;
            if (Math.abs(Bands.at(Bands.place(f)) - f) > Bands.STEP) back = false;
        }
        check(inside, "every place on the line is an allowed frequency on the grid");
        check(back, "place and at agree");
        check(Bands.at((Bands.end(0) + Bands.start(1)) / 2 - 0.001) == 348_000_000L
                && Bands.at((Bands.end(0) + Bands.start(1)) / 2 + 0.001) == 387_000_000L, "a gap gives the nearer edge");
        check(Bands.step(433_920_000L, 25_000) == 433_945_000L && Bands.step(347_990_000L, 25_000) == 348_000_000L
                && Bands.step(348_000_000L, 25_000) == 387_000_000L && Bands.step(387_000_000L, -1_000_000) == 348_000_000L
                && Bands.step(928_000_000L, 1_000_000) == 928_000_000L && Bands.step(300_000_000L, -25_000) == 300_000_000L,
                "steps stop at an edge and then jump the gap");
        check(Bands.mhz(433_920_000L).equals("433.920") && Bands.mhz(868_300_000L).equals("868.300"), "MHz text");

        // the projection for the picture that turns
        double[][] sym = { { 2, 1, 0 }, { 1, 2, 0 }, { 0, 0, 5 } }, vec = new double[3][3];
        double[] ev = Projection.jacobi(sym, vec);
        Arrays.sort(ev);
        check(Math.abs(ev[0] - 1) < 1e-9 && Math.abs(ev[1] - 3) < 1e-9 && Math.abs(ev[2] - 5) < 1e-9, "Jacobi eigenvalues 1, 3, 5");
        Projection p3 = Projection.of(lz, 3, 8, 3000);
        check(p3 != null && !p3.principal && p3.points.length > 2000 && p3.points[0].length == 3, "3 dimensions as they are");
        check(Math.abs(p3.share[0] + p3.share[1] + p3.share[2] - 1) < 1e-9, "3 dimensions: the shares add up to 1");
        Projection p5 = Projection.of(lz, 5, 8, 3000);
        double reach = 0;
        for (double[] q3 : p5.points) for (double c3 : q3) reach = Math.max(reach, Math.abs(c3));
        check(p5.principal && Math.abs(reach - 1) < 1e-9, "5 dimensions: scaled to the unit box");
        check(p5.share[0] >= p5.share[1] && p5.share[1] >= p5.share[2] && p5.share[0] + p5.share[1] + p5.share[2] > 0.9
                && p5.share[0] + p5.share[1] + p5.share[2] <= 1 + 1e-9, "5 dimensions: three axes show most of it: "
                + (p5.share[0] + p5.share[1] + p5.share[2]));
        // a sine is a flat ellipse in any embedding: the third principal axis shows next to nothing
        Projection ps = Projection.of(sine, 6, 12, 3000);
        check(ps.share[2] < 0.01, "sine in 6 dimensions: flat, third share " + ps.share[2]);
        boolean ortho = p5.axes.length == 3 && p5.axes[0].length == 5;
        for (int r = 0; ortho && r < 3; r++) for (int q = r; q < 3; q++) {
            double dot = 0;
            for (int k = 0; k < 5; k++) dot += p5.axes[r][k] * p5.axes[q][k];
            if (Math.abs(dot - (r == q ? 1 : 0)) > 1e-9) ortho = false;
        }
        check(ortho, "the picture's three directions are at right angles: each of the 5 axes is drawn no longer than 1");
        check(p3.axes[0][0] == 1 && p3.axes[1][1] == 1 && p3.axes[2][2] == 1 && p3.axes[0][1] == 0, "3 dimensions keep their own axes");
        // turning the embedding: a hidden dimension comes in, the directions stay at right angles
        Projection pt = Projection.of(lz, 5, 8, 3000);
        double first = pt.points[100][0], w0 = pt.share[0];
        check(pt.hidden() == 2 && Projection.of(lz, 3, 8, 3000).hidden() == 0, "hidden dimensions");
        pt.turn(0, 0, 0.7);
        pt.turn(1, 1, -1.3);
        boolean still = true;
        for (int r = 0; r < 3; r++) for (int q = r; q < 3; q++) {
            double dot = 0;
            for (int k = 0; k < 5; k++) dot += pt.axes[r][k] * pt.axes[q][k];
            if (Math.abs(dot - (r == q ? 1 : 0)) > 1e-9) still = false;
        }
        check(still && Math.abs(pt.points[100][0] - first) > 1e-6 && pt.share[0] < w0, "a turn moves the points and shows a narrower direction");
        pt.turn(1, 1, 1.3);
        pt.turn(0, 0, -0.7);
        check(Math.abs(pt.points[100][0] - first) < 1e-9 && Math.abs(pt.share[0] - w0) < 1e-9, "turning back brings the first view");
        pt.turn(0, 0, Math.PI / 2);
        check(pt.share[0] < pt.share[1] && pt.share[0] < pt.share[2], "a quarter turn swaps the widest direction for a hidden, narrower one");
        pt.turn(0, 5, 1);
        pt.turn(3, 0, 1);
        check(Math.abs(pt.points[100][1] - Projection.of(lz, 5, 8, 3000).points[100][1]) < 1e-9, "a turn that names no such direction does nothing");
        check(Projection.of(sine, 2, 12, 100) == null && Projection.of(new double[20], 4, 12, 100) == null, "no projection");
        check(Projection.of(flat, 4, 1, 100) != null, "a constant series projects to one point");

        // PECUZAL: delays one at a time, by the continuity statistic and the fall of L
        check(Pecuzal.needed(8) == 6 && Pecuzal.needed(13) == 9, "binomial quantiles 6 of 8, 9 of 13");
        check(Arrays.equals(Pecuzal.maxima(new double[] { 0, 2, 1, 3, 3, 1, 0 }), new int[] { 1, 3 }), "maxima, a flat top too");
        check(Arrays.equals(Pecuzal.maxima(new double[] { 0, 1, 2 }), new int[] { 2 }), "no peak: the largest");
        Pecuzal pl = Pecuzal.run(lz, 100, 8, 400, 0);
        System.out.println("  Lorenz PECUZAL: delays " + Arrays.toString(pl.delays) + ", L falls by " + Arrays.toString(pl.decrease));
        // the paper's example has 0, 18, 9 at a step of 0.01: here the step is 0.02
        check(Arrays.equals(pl.delays, new int[] { 0, 9, 5 }) || Arrays.equals(pl.delays, new int[] { 0, 9, 4 }), "Lorenz: delays 0, 9, 5 (0, 18, 9 in the paper at half the step)");
        check(pl.totalDecrease() < -0.5, "Lorenz: L falls well");
        check(pl.continuity.length >= pl.delays.length - 1 && pl.continuity[0].length == 101, "a continuity curve per cycle");
        Pecuzal psn = Pecuzal.run(sine, 60, 12, 400, 0);
        System.out.println("  sine PECUZAL: delays " + Arrays.toString(psn.delays));
        check(psn.delays.length == 2, "sine: two delays");
        double[] white = new double[4000];
        java.util.Random wn = new java.util.Random(5);
        for (int i = 0; i < white.length; i++) white[i] = wn.nextGaussian();
        Pecuzal pw = Pecuzal.run(white, 50, 1, 400, 0);
        System.out.println("  white noise PECUZAL: delays " + Arrays.toString(pw.delays));
        check(pw.delays.length == 1, "white noise: no embedding");
        check(pw.refused > 0 && pw.refusedChange >= 0, "white noise: the best delay would not lower L: " + pw.refusedChange);
        check(pl.refused < 0 || pl.refusedChange >= 0, "Lorenz: what was refused did not lower L");
        // whole dBm: the scatter keeps equal readings apart, and the answer stays
        double[] lzdb = new double[lz.length];
        for (int i = 0; i < lz.length; i++) lzdb[i] = Math.rint(-75 + lz[i]);
        Pecuzal pq = Pecuzal.run(lzdb, 100, 8, 400, Pecuzal.NOISY);
        System.out.println("  Lorenz in whole dB PECUZAL: delays " + Arrays.toString(pq.delays) + " " + Arrays.toString(pq.decrease));
        check(pq.delays.length >= 3 && pq.delays.length <= 5, "Lorenz in whole dB: 3 to 5 delays");
        check(Pecuzal.run(new double[100], 50, 1, 400, 0) == null, "too short: null");
        check(PhaseSpace.embed(new double[] { 1, 2, 3, 4, 5 }, new int[] { 0, 3, 1 })[1][1] == 5, "uneven delays");

        // the whole analysis, and the axis ticks
        Analysis an = Analysis.run(sine, false, 200);
        check(an != null && an.tau == tac && an.dim == 2 && an.fnn.length == 6 && an.fnn[0] > 0.2 && an.fnn[1] < 0.1, "analysis of the sine");
        check(an.delayCurve.length == 101 && Math.abs(an.delayCurve[0] - 1) < 1e-9, "autocorrelation curve");
        check(an.orbit.length > 1000 && an.orbit[0].length == 2 && an.recurrence.length > 300, "orbit and recurrence");
        check(an.min < -88 && an.max > -52, "range");
        check(Analysis.run(new double[100], true, 200) == null, "too few readings");
        check(Analysis.run(flat, true, 200) != null, "a constant series is analysed without a crash");
        check(Arrays.equals(new double[] { -90, -80, -70, -60, -50 }, Analysis.ticks(-91.3, -48.2, 5)), "ticks by 10");
        check(Arrays.equals(new double[] { 0, 0.2, 0.4, 0.6, 0.8, 1.0 }, round3(Analysis.ticks(0, 1, 5))), "ticks by 0.2");
        check(Analysis.ticks(3, 3, 5).length == 1, "no range, one tick");
        check(Analysis.label(-70).equals("-70") && Analysis.label(0.25).equals("0.25") && Analysis.label(0.30000000000000004).equals("0.3"), "labels");

        // the files channel
        check(Arrays.equals(new byte[] { 'L', '/', 'e', 't', 'c' }, FileLink.request(true, "/etc")), "a list request");
        check(FileLink.request(false, "/" + new String(new char[FileLink.MAX_PATH])) == null, "a path too long for a request");
        check(FileLink.request(false, "/" + new String(new char[FileLink.MAX_PATH - 1]).replace('\0', 'a')).length == ZarataGatt.SHOW_CHUNK - 1, "the longest request fits a value");
        FileLink fl = FileLink.listing();
        check(fl.feed(new byte[] { 'E', 'd', 0, 0, 0, 0, 'b', 'i', 'n' }) == FileLink.MORE
                && fl.feed(new byte[] { 'E', 'f', 0x34, 0x12, 0, 0, 'r', 'c' }) == FileLink.MORE
                && fl.feed(new byte[] { 'Z', 0 }) == FileLink.LISTED, "a listing ends at Z");
        check(fl.entries.size() == 2 && fl.entries.get(0).dir && fl.entries.get(0).name.equals("bin")
                && !fl.entries.get(1).dir && fl.entries.get(1).size == 0x1234 && fl.entries.get(1).name.equals("rc"), "its entries");
        fl = FileLink.fetching();
        check(fl.feed(new byte[] { 'I', 5, 0, 0, 0 }) == FileLink.MORE && fl.feed(new byte[] { 'D', 1, 2, 3 }) == FileLink.MORE
                && fl.feed(new byte[] { 'D', 4, 5 }) == FileLink.MORE && fl.feed(new byte[] { 'Z', 0 }) == FileLink.FETCHED
                && Arrays.equals(new byte[] { 1, 2, 3, 4, 5 }, fl.data.toByteArray()), "a file arrives whole");
        fl = FileLink.fetching();
        fl.feed(new byte[] { 'I', 5, 0, 0, 0 });
        fl.feed(new byte[] { 'D', 1, 2, 3 });
        check(fl.feed(new byte[] { 'Z', 0 }) == FileLink.FAILED && fl.status == -1, "a file that came short fails");
        fl = FileLink.listing();
        check(fl.feed(new byte[] { 'Z', 13 }) == FileLink.FAILED && fl.status == 13, "a refusal");
        check(FileLink.parent("/home/flipper").equals("/home") && FileLink.parent("/home").equals("/") && FileLink.parent("/").equals("/")
                && FileLink.join("/", "etc").equals("/etc") && FileLink.join("/etc", "rc").equals("/etc/rc"), "paths");

        // a file for the Flipper
        check(Arrays.equals(new byte[] { 'P', '/', 'h', '/', 'a' }, FileLink.put("/h/a")), "a put request");
        byte[] big = new byte[1000];
        for (int i = 0; i < big.length; i++) big[i] = (byte) i;
        fl = FileLink.storing(big);
        check(fl.next() == null && fl.taken() == -1, "nothing is sent before the Flipper opened the file");
        check(fl.feed(new byte[] { 'A', 0, 0, 0, 0 }) == FileLink.MORE && fl.taken() == 0, "the Flipper opened it");
        java.io.ByteArrayOutputStream wire = new java.io.ByteArrayOutputStream();
        int ahead = 0, most = 0, counted = 0;
        byte[] rec, end = null;
        for (int guard = 0; guard < 1000 && end == null; guard++) {
            while ((rec = fl.next()) != null) {
                if (rec[0] == 'C') { end = rec; break; }
                wire.write(rec, 1, rec.length - 1);
                ahead = wire.size() - counted;
                most = Math.max(most, ahead);
            }
            if (end == null) {		// the Flipper counts one record more
                counted = Math.min(wire.size(), counted + ZarataGatt.SHOW_CHUNK - 2);
                fl.feed(new byte[] { 'A', (byte) counted, (byte) (counted >> 8), 0, 0 });
            }
        }
        check(Arrays.equals(big, wire.toByteArray()) && most <= FileLink.WINDOW + ZarataGatt.SHOW_CHUNK - 2 && most > 0, "the bytes go whole, a window ahead at most");
        check(end != null && Arrays.equals(new byte[] { 'C', (byte) 0xE8, 3, 0, 0 }, end) && fl.next() == null, "the size closes it, once");
        check(fl.feed(new byte[] { 'Z', 0 }) == FileLink.STORED, "kept");
        fl = FileLink.storing(new byte[0]);
        fl.feed(new byte[] { 'A', 0, 0, 0, 0 });
        check(Arrays.equals(new byte[] { 'C', 0, 0, 0, 0 }, fl.next()), "an empty file is only closed");
        fl = FileLink.storing(big);
        check(fl.feed(new byte[] { 'Z', 13 }) == FileLink.FAILED && fl.status == 13, "a put refused");
        fl = FileLink.storing(big);
        fl.feed(new byte[] { 'A', 0, 0, 0, 0 });
        fl.next();
        check(fl.feed(new byte[] { 'Z', 0 }) == FileLink.FAILED && fl.status == -1, "an end before the close is a failure");

        // what a card file says
        String tag = "Filetype: Flipper NFC device\nVersion: 4\nDevice type: NTAG215\nUID: 04 11 22 33 44 55 66\nATQA: 44 00\nSAK: 00\nPages total: 135\n"
                + "Page 0: 04 11 22 BF\nPage 1: 33 44 55 66\nPage 2: 44 48 00 00\nPage 3: E1 10 3E 00\n"
                + "Page 4: 03 16 D1 01\nPage 5: 12 55 02 65\nPage 6: 78 61 6D 70\nPage 7: 6C 65 2E 6F\nPage 8: 72 67 2F 61\nPage 9: 3F 62 3D 31\nPage 10: FE 00 00 00\nPage 11: 00 00 00 00\n";
        check("NTAG215".equals(CardText.value(tag, "Device type")) && CardText.value(tag, "Nothing") == null && CardText.pages(tag).length == 48, "a card file's values and pages");
        check(CardText.ndef(CardText.pages(tag)).equals(java.util.Arrays.asList("https://www.example.org/a?b=1")), "the link in a tag's NDEF message");
        check(CardText.summary(tag).equals("NTAG215, UID 04 11 22 33 44 55 66\nhttps://www.example.org/a?b=1"), "a tag's summary");
        byte[] msg = { 0x03, 15, (byte) 0x91, 1, 4, 'T', 2, 'e', 'n', 'H', (byte) 0x51, 1, 3, 'U', 5, '1', '2', (byte) 0xFE };
        byte[] two = new byte[16 + msg.length];
        System.arraycopy(msg, 0, two, 16, msg.length);
        check(CardText.ndef(two).equals(java.util.Arrays.asList("H", "tel:12")), "a text and a phone number, two records");
        check(CardText.ndef(new byte[64]).isEmpty() && CardText.ndef(new byte[] { 1, 2, 3 }).isEmpty()
                && CardText.ndef(java.util.Arrays.copyOf(CardText.pages(tag), 30)).isEmpty(), "no message, or a cut one: nothing, and no crash");
        check(CardText.summary("Filetype: Flipper RFID key\nVersion: 1\nKey type: EM4100\nData: 01 02 03 04 05\n").equals("EM4100, 01 02 03 04 05")
                && CardText.summary("hello\n").isEmpty()
                && CardText.summary("Filetype: Flipper NFC device\nDevice type: NTAG213\nUID: 04 01 02 03 04 05 06\nPage 0: 04 01 02 8F\nPage 1: 03 04 05 06\nPage 2: 00 48 00 00\nPage 3: E1 10 12 00\nPage 4: 00 00 00 00\n")
                        .equals("NTAG213, UID 04 01 02 03 04 05 06\nno NDEF message in its pages"), "other cards' summaries");

        // the clock
        check(Arrays.equals(new byte[] { 'S', (byte) 0xE9, 3, 0, 0 }, ClockLink.set(1000_500L)) && Arrays.equals(new byte[] { 'Q' }, ClockLink.ask()), "clock requests");
        check(ClockLink.told(new byte[] { 'T', 1, 2, 3, 4 }) == 0x04030201L && ClockLink.told(new byte[] { 'Z', 0 }) == -1
                && ClockLink.status(new byte[] { 'Z', 13 }) == 13 && ClockLink.status(new byte[] { 'T', 1, 2, 3, 4 }) == -1, "clock answers");
        ClockLink ck = new ClockLink();
        long day = 86_400_000L, t0 = 1_800_000_000_000L;
        check(Double.isNaN(ck.driftPpm(0)) && ck.since() == null, "no drift without measurements");
        ck.add(t0 / 1000, t0 + 40, true);			// just set: the Flipper is 40 ms behind (the link's delay)
        check(ck.entries.get(0).offsetMs == -40 && ck.entries.get(0).base && Double.isNaN(ck.driftPpm(0)), "one measurement is no drift");
        ck.add((t0 + day) / 1000 + 2, t0 + day + 40 + 272, false);	// a day later: 1.728 s ahead of where it was
        check(Math.abs(ck.driftPpm(600_000) - 20.0) < 0.01 && Double.isNaN(ck.driftPpm(2 * day)), "20 ppm fast over a day");
        ck.add((t0 + 2 * day) / 1000 + 3600, t0 + 2 * day, false);	// an hour off: set elsewhere
        check(ck.entries.get(2).base && ck.since() == ck.entries.get(2) && Double.isNaN(ck.driftPpm(0)), "a jump starts a new count");
        ck.add((t0 + 3 * day) / 1000 + 3599, t0 + 3 * day + 864, false);
        check(Math.abs(ck.driftPpm(0) + 21.574) < 0.01, "a slow clock has a negative drift");
        ClockLink again = ClockLink.load(ck.save());
        check(again.entries.size() == 4 && again.entries.get(2).base && !again.entries.get(3).base
                && again.entries.get(3).offsetMs == ck.entries.get(3).offsetMs && Math.abs(again.driftPpm(0) - ck.driftPpm(0)) < 1e-9
                && ClockLink.load("x;1,2;;").entries.isEmpty() && ClockLink.load(null).entries.isEmpty(), "the log is kept as text");

        // the statistics
        check(Math.abs(Stats.chi2Q(3.841, 1) - 0.05) < 2e-4 && Math.abs(Stats.chi2Q(18.307, 10) - 0.05) < 2e-4
                && Math.abs(Stats.chi2Q(2, 2) - Math.exp(-1)) < 1e-12 && Stats.chi2Q(0, 4) == 1, "chi-square tail");
        check(Math.abs(Stats.normalCdf(1.96) - 0.975) < 1e-4 && Math.abs(Stats.normalCdf(-1.96) - 0.025) < 1e-4
                && Math.abs(Stats.normalCdf(0) - 0.5) < 1e-12, "normal distribution function");
        java.util.Random sr = new java.util.Random(7);
        double[] gauss = new double[4000], wholeDb = new double[4000], unif = new double[4000], ar = new double[4000];
        for (int i = 0; i < gauss.length; i++) {
            gauss[i] = -70 + 3 * sr.nextGaussian();
            wholeDb[i] = Math.rint(-70 + 3 * sr.nextGaussian());
            unif[i] = -80 + 20 * sr.nextDouble();
            ar[i] = (i == 0 ? 0 : 0.8 * ar[i - 1]) + sr.nextGaussian();
        }
        Stats sg = Stats.run(gauss), sw = Stats.run(wholeDb), su = Stats.run(unif), sa = Stats.run(ar);
        System.out.println("  normal: chi2 p " + sg.chiSquare.p + ", JB p " + sg.jarqueBera.p + ", runs p " + sg.runs.p + ", LB p " + sg.ljungBox.p);
        System.out.println("  normal in whole dB: chi2 " + sw.chiSquare.stat + " df " + sw.chiSquare.df + " p " + sw.chiSquare.p + ", bins " + sw.counts.length);
        check(Math.abs(sg.mean + 70) < 0.2 && Math.abs(sg.sd - 3) < 0.15 && Math.abs(sg.skewness) < 0.15 && Math.abs(sg.kurtosis) < 0.3
                && Math.abs(sg.median + 70) < 0.2, "moments of a normal sample");
        check(sg.chiSquare.p > 0.01 && sg.jarqueBera.p > 0.01 && sg.runs.p > 0.01 && sg.ljungBox.p > 0.01, "a normal sample passes the four tests");
        check(sw.binStep == 1 && sw.chiSquare.p > 0.01 && sw.counts.length < 30, "readings in wholeDb dB are binned on their grid and pass");
        int total = 0;
        double exp = 0;
        for (int i = 0; i < sw.counts.length; i++) { total += sw.counts[i]; exp += sw.expected[i]; }
        check(total == 4000 && Math.abs(exp - 4000) < 1e-6, "the histogram holds every reading, the expected as many");
        check(su.chiSquare.p < 1e-6 && su.jarqueBera.p < 1e-6 && su.runs.p > 0.01 && su.counts.length <= Stats.MAX_BINS, "a uniform sample is not normal, but in no order");
        check(sa.ljungBox.p < 1e-6 && sa.runs.p < 1e-6 && sa.runs.stat < 0, "a series that follows itself fails both tests of order");
        Stats sf = Stats.run(new double[500]);
        check(sf != null && sf.sd == 0 && sf.chiSquare == null && sf.jarqueBera == null && sf.runs == null && sf.ljungBox == null
                && Stats.run(new double[0]) == null, "a constant series has no tests");

        // the tools channel
        check(Arrays.equals(new byte[] { 'R', 'g', 'p', 'i', 'o' }, ToolLink.request("gpio")), "a tool request");
        check(ToolLink.request("") == null && ToolLink.request(new String(new char[ToolLink.MAX_LINE + 1]).replace('\0', 'a')) == null
                && ToolLink.request(new String(new char[ToolLink.MAX_LINE]).replace('\0', 'a')).length == ZarataGatt.SHOW_CHUNK - 1, "the longest command line fits a value");
        ToolLink tl = new ToolLink();
        check(!tl.started && tl.feed(new byte[] { 'S' }) == ToolLink.MORE && tl.started, "the start is told");
        check(tl.feed(new byte[] { 'O', 'E', 'M', ' ' }) == ToolLink.MORE && tl.feed(new byte[] { 'O', '1', '\r', '\n' }) == ToolLink.MORE
                && tl.feed(new byte[] { 'Z', 0 }) == ToolLink.DONE && tl.status == 0 && tl.text().equals("EM 1\n"), "a tool's output and end");
        tl = new ToolLink();
        check(tl.feed(new byte[] { 'Z', (byte) 255 }) == ToolLink.MORE && !tl.started, "the stop of a command given up before is not this one's end");
        check(tl.feed(new byte[] { 'S' }) == ToolLink.MORE && tl.feed(new byte[] { 'Z', (byte) 255 }) == ToolLink.DONE
                && tl.status == ToolLink.STOPPED && tl.started, "a stopped tool");
        tl = new ToolLink();
        check(tl.feed(new byte[] { 'Z', 13 }) == ToolLink.DONE && tl.status == ToolLink.REFUSED, "a refusal needs no start");
        check(ToolLink.word("a.rfid") && !ToolLink.word("my card.rfid") && !ToolLink.word("") && !ToolLink.word("-f"), "words of a command line");
        check(ToolLink.arg("/home/flipper/lfrfid/a.rfid").equals("lfrfid/a.rfid") && ToolLink.arg("/etc/rc").equals("/etc/rc"), "a file as a tool takes it");
        java.util.List<ToolLink.Pin> pins = ToolLink.pins("pa7 (pin  2)  1\npc0 (pin 16)  0\ngpio: no\n");
        check(pins.size() == 2 && pins.get(0).port.equals("pa7") && pins.get(0).header.equals("2") && pins.get(0).level == '1'
                && pins.get(1).port.equals("pc0") && pins.get(1).header.equals("16") && pins.get(1).level == '0', "gpio's pins");
        java.util.List<String> sig = ToolLink.signals("Power                NEC address 0x04 command 0x08\nVol_up               raw, 67 durations at 38000 Hz\n"
                + "Odd                  unknown protocol\nA_very_long_name_of_a_signal Samsung32 address 0x07 command 0x02\nir: x: no\n");
        check(sig.size() == 4 && sig.get(0).equals("Power") && sig.get(1).equals("Vol_up") && sig.get(2).equals("Odd")
                && sig.get(3).equals("A_very_long_name_of_a_signal"), "ir list's signals");

        System.out.println("zarata android core: " + checks + " checks, " + failed + " failed");
        System.exit(failed == 0 ? 0 : 1);
    }
}
