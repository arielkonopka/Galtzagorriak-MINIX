/* test_app.c - host tests of libapp (spec R7b.4): the timer rules
 * (AC7b.1.1, AC7b.1.3, AC7b.1.4), UTC and a local zone with daylight
 * saving (Phase 2d), the file format, the spool and settings.
 *	make -C flipper/lib/app test
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "app.h"

static int fails, checks;

#define CHECK(c, what) check((c) != 0, what, __LINE__)
static void check(int ok, const char *what, int line)
{
	checks++;
	if (!ok) {
		fails++;
		printf("FAIL line %d: %s\n", line, what);
	}
}

static void zone(const char *tz)
{
	setenv("TZ", tz, 1);
	tzset();
}

/* 2026-11-16 is a Monday. */
static time_t utc(int y, int mo, int d, int h, int mi, int s)
{
	struct tm tm;
	char *old = getenv("TZ"), save[64];

	strncpy(save, old ? old : "UTC0", sizeof save - 1);
	save[sizeof save - 1] = 0;
	zone("UTC0");
	memset(&tm, 0, sizeof tm);
	tm.tm_year = y - 1900; tm.tm_mon = mo - 1; tm.tm_mday = d;
	tm.tm_hour = h; tm.tm_min = mi; tm.tm_sec = s;
	tm.tm_isdst = 0;
	{
		time_t t = mktime(&tm);
		zone(save);
		return t;
	}
}

static void parse(struct app_timer *t, const char *text)
{
	char buf[APP_FILE_MAX];

	strcpy(buf, text);
	strcpy(t->id, "t");
	if (timer_parse(t, buf) != 0) {
		printf("FAIL: does not parse:\n%s", text);
		fails++;
	}
}

static const char water[] =
	"Filetype: Galtzagorriak Timer\nVersion: 1\nKind: interval\n"
	"Days: Mo Tu We Th Fr\nStart: 09:00\nEnd: 17:00\nEvery: 30\n"
	"Category: reminder\nMissed: skip\nAction: notify\n"
	"Title: Water\nText: Drink a glass of water\nSnooze: 5\n";

/* AC7b.1.1: every 30 min from 09:00 to 17:00 on weekdays. */
static void interval_week(const char *tz, int off_h)
{
	struct app_timer t;
	time_t c, start = utc(2026, 11, 16, 0, 0, 0), end;
	int n, incl, bad;

	zone(tz);
	for (incl = 0; incl <= 1; incl++) {
		parse(&t, water);
		t.incl = incl;
		end = start + 7 * 86400L;
		n = bad = 0;
		for (c = timer_next(&t, start); c != 0 && c < end;
						c = timer_next(&t, c)) {
			time_t local = c + off_h * 3600L;
			int wd = (int) ((local / 86400 + 4) % 7);	/* 1970-01-01: Thu */
			int m = (int) (local % 86400 / 60);

			if (wd == 0 || wd == 6 || m < 540 || m > 1020
			    || (m == 1020 && !incl) || m % 30 != 0) bad++;
			n++;
		}
		CHECK(bad == 0, "interval: only weekdays, inside the window");
		CHECK(n == (incl ? 85 : 80), "interval: 16 (17 inclusive) a day");
		CHECK(timer_next(&t, start) == utc(2026, 11, 16, 9 - off_h, 0, 0),
			"interval: first at Monday 09:00 local");
		c = utc(2026, 11, 20, 16 - off_h, 30, 0);	/* Friday */
		CHECK(timer_next(&t, c) == (incl ? c + 1800
				: utc(2026, 11, 23, 9 - off_h, 0, 0)),
			"interval: after Friday 16:30 (17:00) Monday 09:00");
		CHECK(timer_prev(&t, utc(2026, 11, 21, 12, 0, 0))
			== utc(2026, 11, 20, (incl ? 17 : 16) - off_h,
							incl ? 0 : 30, 0),
			"interval: prev from Saturday is Friday's last");
		CHECK(timer_prev(&t, utc(2026, 11, 17, 9 - off_h, 45, 0))
			== utc(2026, 11, 17, 9 - off_h, 30, 0),
			"interval: prev inside the window");
		CHECK(timer_prev(&t, utc(2026, 11, 17, 9 - off_h, 30, 0))
			== utc(2026, 11, 17, 9 - off_h, 30, 0),
			"interval: prev at an occurrence is itself");
	}
}

/* next and prev agree, over two weeks in steps of 7 min 13 s. */
static void sweep(const char *tz, const char *text)
{
	struct app_timer t;
	time_t s, n, p;
	int bad = 0;

	zone(tz);
	parse(&t, text);
	for (s = utc(2026, 3, 22, 0, 0, 0); s < utc(2026, 4, 5, 0, 0, 0);
								s += 433) {
		n = timer_next(&t, s);
		p = timer_prev(&t, s);
		if (n <= s || p > s || p == 0 || timer_prev(&t, n) != n
		    || timer_next(&t, p) != n || timer_prev(&t, n - 1) != p)
			bad++;
	}
	CHECK(bad == 0, "next/prev agree over two weeks");
}

static void daily_dst(void)
{
	struct app_timer t;

	zone("CET-1CEST,M3.5.0,M10.5.0/3");
	parse(&t, "Kind: daily\nTime: 08:00\nDays: all\nCategory: alarm\n");
	CHECK(timer_next(&t, utc(2026, 3, 28, 12, 0, 0))
		== utc(2026, 3, 29, 6, 0, 0),
		"daily 08:00 local: CEST after the spring change (06:00 UTC)");
	CHECK(timer_next(&t, utc(2026, 3, 27, 12, 0, 0))
		== utc(2026, 3, 28, 7, 0, 0), "daily 08:00 local: CET before");
	CHECK(timer_prev(&t, utc(2026, 10, 25, 7, 30, 0))
		== utc(2026, 10, 25, 7, 0, 0),
		"daily: prev on the autumn change day (CET again)");
	parse(&t, "Kind: daily\nTime: 07:15\nDays: Sa\n");
	CHECK(timer_next(&t, utc(2026, 11, 16, 0, 0, 0))
		== utc(2026, 11, 21, 6, 15, 0), "daily: only on Saturday");
	zone("UTC0");
	CHECK(timer_next(&t, utc(2026, 11, 21, 7, 15, 0))
		== utc(2026, 11, 28, 7, 15, 0), "daily: a week later in UTC");
}

/* AC7b.1.4: the clock moves +2 h at 10:00:05 on a Monday. */
static void missed(void)
{
	struct app_timer t;
	time_t last = utc(2026, 11, 16, 10, 0, 5);

	zone("UTC0");
	parse(&t, water);
	CHECK(timer_due(&t, last, utc(2026, 11, 16, 12, 10, 0)) == TD_SKIP,
		"+2 h, Missed: skip: nothing fires");
	t.missed = 1;
	CHECK(timer_due(&t, last, utc(2026, 11, 16, 12, 10, 0)) == TD_LATE,
		"+2 h, Missed: fire-once: fires once");
	CHECK(timer_due(&t, last, utc(2026, 11, 16, 12, 0, 30)) == TD_FIRE,
		"+2 h onto 12:00: that one is on time");
	CHECK(timer_due(&t, last, utc(2026, 11, 16, 10, 20, 0)) == TD_NONE,
		"nothing between 10:00 and 10:20");
	CHECK(timer_due(&t, utc(2026, 11, 16, 10, 29, 59),
		utc(2026, 11, 16, 10, 30, 1)) == TD_FIRE, "alarm on time");
	CHECK(timer_next(&t, utc(2026, 11, 16, 12, 10, 0))
		== utc(2026, 11, 16, 12, 30, 0), "next after the jump");
	parse(&t, "Kind: once\nAt: 1790000000\nMissed: fire-once\n");
	CHECK(timer_due(&t, 1789999990, 1790000001) == TD_FIRE, "once: fires");
	CHECK(timer_due(&t, 1790000000, 1790000100) == TD_NONE,
		"once: not twice");
	CHECK(timer_due(&t, 1700000000, 1790090000) == TD_LATE,
		"once after power-off: fire-once");
	CHECK(timer_next(&t, 1790000000) == 0, "once: no next");
}

/* AC7b.1.3: do-not-disturb 22:00-07:00 holds reminders, not alarms. */
static void policy(void)
{
	struct notify_policy p;
	char conf[] = "# test\nVolume: 0\nVibro: yes\nLed: no\nDnd: 22:00-07:00\n";
	time_t night = utc(2026, 11, 16, 23, 0, 0);
	time_t morning = utc(2026, 11, 17, 6, 59, 0);
	time_t day = utc(2026, 11, 17, 7, 0, 0);

	zone("UTC0");
	notify_policy(&p, NULL);		/* defaults: no files here */
	CHECK(p.volume == 80 && p.vibro && p.led && p.dnd_from < 0,
		"policy defaults");
	notify_parse(&p, conf);
	CHECK(p.dnd_from == 1320 && p.dnd_to == 420, "Dnd: parsed");
	CHECK(notify_flags(&p, TC_REMINDER, NF_ALL, night) == 0,
		"reminder at 23:00: held back");
	CHECK(notify_flags(&p, TC_INFO, NF_ALL, morning) == 0,
		"info at 06:59: held back");
	CHECK(notify_flags(&p, TC_REMINDER, NF_ALL, day) == (NF_SHOW | NF_VIBRO),
		"reminder at 07:00: shown, no sound (Volume 0), no LED");
	CHECK(notify_flags(&p, TC_ALARM, NF_ALL, night) == (NF_SHOW | NF_ALL),
		"alarm at 23:00: rings with sound despite Volume 0");
	CHECK(notify_flags(&p, TC_ALARM, NF_OUT, night) == (NF_SHOW | NF_OUT),
		"7b.2: an alarm keeps every output, the screen too, in DND");
	CHECK(notify_flags(&p, TC_REMINDER, NF_SOUND | NF_SCREEN, day)
		== (NF_SHOW | NF_SCREEN), "a reminder: the screen flash kept");
	CHECK(notify_flags(&p, TC_ALARM, NF_VIBRO, night) == (NF_SHOW | NF_VIBRO),
		"vibro-only alarm: only vibrates");
	zone("CET-1CEST,M3.5.0,M10.5.0/3");
	CHECK(notify_flags(&p, TC_REMINDER, NF_ALL, utc(2026, 11, 16, 21, 30, 0))
		== 0, "Dnd in local time (22:30 CET)");
	{			/* the speaker volume (7b.2) */
		struct app_timer t;

		memset(&t, 0, sizeof t);
		p.volume = 40;
		CHECK(notify_volume(&p, &t, TC_ALARM) == 100,
			"volume: an alarm without Volume: 100, not the policy's");
		CHECK(notify_volume(&p, &t, TC_REMINDER) == 40,
			"volume: a reminder takes the policy's");
		CHECK(notify_volume(&p, NULL, TC_INFO) == 40,
			"volume: info without a timer: the policy's");
		t.volume = 70;
		CHECK(notify_volume(&p, &t, TC_ALARM) == 70,
			"volume: an alarm keeps its own Volume: 70");
		CHECK(notify_volume(&p, &t, TC_REMINDER) == 40,
			"volume: a reminder's own is capped by the policy");
		t.volume = 10;
		CHECK(notify_volume(&p, &t, TC_REMINDER) == 10,
			"volume: a lower own volume holds for a reminder");
		p.volume = 0;
		CHECK(notify_volume(&p, &t, TC_ALARM) == 10,
			"volume: an alarm with the global sound off");
	}
}

static void format(void)
{
	struct app_timer t, u;
	char buf[APP_FILE_MAX];
	static const char *const bad[] = {
		"Kind: weekly\n", "Kind: interval\nStart: 09:00\nEnd: 08:00\nEvery: 5\n",
		"Kind: interval\nStart: 09:00\nEnd: 10:00\nEvery: 0\n",
		"Kind: daily\nTime: 24:10\n", "Kind: daily\nTime: 7\n",
		"Kind: daily\nTime: 07:00\nDays: Xx\n", "Kind: once\nAt: 12ab\n",
		"Kind: once\nAt: 5\nAction: run\nProgram: ../bin/sh\n",
		"Kind: once\nAt: 5\nCategory: urgent\n", "Kind: once\nAt: 5\nSnooze: 99\n",
		"Kind: once\nAt: 5\nSound: maybe\n", "Kind: once\n",
		"Kind: once\nAt: 5\nAction: run\n",
		"Kind: once\nAt: 5\nVolume: 0\n", "Kind: once\nAt: 5\nVolume: 101\n",
	};
	unsigned i;

	parse(&t, water);
	t.missed = 1;
	CHECK(timer_format(&t, buf, sizeof buf) > 0, "format");
	strcpy(u.id, "t");
	CHECK(timer_parse(&u, buf) == 0 && memcmp(&t, &u, sizeof t) == 0,
		"format and parse again: the same timer");
	CHECK(t.days == 0x3E && t.every == 30 && t.start == 540 && t.end == 1020
		&& t.cat == TC_REMINDER && t.snooze == 5 && t.flags == NF_ALL,
		"fields");
	parse(&t, "Kind: once\nAt: 1790000000\nAction: run\nProgram: /usr/bin/x\n"
		  "Category: alarm\nVibro: no\nDays: weekend\n");
	CHECK(timer_format(&t, buf, sizeof buf) > 0, "format once/run");
	CHECK(timer_parse(&u, buf) == 0 && u.at == 1790000000 && u.action == TA_RUN
		&& strcmp(u.prog, "/usr/bin/x") == 0 && u.cat == TC_ALARM,
		"once/run fields");
	CHECK(timer_format(&t, buf, 40) == -1, "format: too small -> -1");
	parse(&t, "Kind: daily\nTime: 07:00\nCategory: alarm\nVolume: 35\n"
		  "Mode: escalating\n");
	CHECK(t.volume == 35 && timer_format(&t, buf, sizeof buf) > 0
		&& strstr(buf, "\nVolume: 35\n") != NULL
		&& timer_parse(&u, buf) == 0 && u.volume == 35,
		"Volume: 35 parsed, formatted, parsed again");
	parse(&t, "Kind: daily\nTime: 07:00\nCategory: alarm\nVibe: rhythm\n");
	CHECK(t.vibe == 1 && timer_format(&t, buf, sizeof buf) > 0
		&& strstr(buf, "\nVibe: rhythm\n") != NULL
		&& timer_parse(&u, buf) == 0 && u.vibe == 1,
		"Vibe: rhythm parsed, formatted, parsed again");
	parse(&t, "Kind: daily\nTime: 07:00\nCategory: alarm\nVibe: insistent\n");
	CHECK(t.vibe == 0 && timer_format(&t, buf, sizeof buf) > 0
		&& strstr(buf, "Vibe") == NULL, "Vibe: insistent, the default, not written");
	strcpy(buf, "Kind: daily\nTime: 07:00\nVibe: loud\n");
	CHECK(timer_parse(&u, buf) == -1,
		"Vibe: an unknown value refused");
	parse(&t, "Kind: once\nAt: 1700000000\nTry: 3\nRetry: 1700000060\n");
	CHECK(t.tries == 3 && t.retry == 1700000060
		&& timer_format(&t, buf, sizeof buf) > 0
		&& strstr(buf, "\nTry: 3\n") != NULL
		&& strstr(buf, "\nRetry: 1700000060\n") != NULL
		&& timer_parse(&u, buf) == 0 && u.tries == 3
		&& u.retry == 1700000060, "#272: Try and Retry round-trip");
	parse(&t, water);
	CHECK(t.tries == 0 && t.retry == 0 && timer_format(&t, buf, sizeof buf) > 0
		&& strstr(buf, "Try") == NULL && strstr(buf, "Retry") == NULL,
		"#272: no retry state, nothing written");
	parse(&t, water);
	CHECK(t.volume == 0 && timer_format(&t, buf, sizeof buf) > 0
		&& strstr(buf, "Volume") == NULL, "no Volume: the default, not written");
	for (i = 0; i < sizeof bad / sizeof *bad; i++) {
		strcpy(buf, bad[i]);
		if (timer_parse(&u, buf) != -1) {
			printf("FAIL: accepted:\n%s", bad[i]);
			fails++;
		}
		checks++;
	}
	CHECK(app_id_ok("water-1") && !app_id_ok(".last") && !app_id_ok("a/b")
		&& !app_id_ok("fifteen-chars-x") && !app_id_ok(""),
		"timer ids");
	CHECK(ff_hm("9:05") == 545 && ff_hm("23:59") == 1439
		&& ff_hm("12:60") == -1 && ff_hm("ab") == -1, "HH:MM");
}

static int count_cb(struct app_timer *t, void *arg)
{
	(*(int *) arg)++;
	return 0;
}

static void spool(void)
{
	struct app_timer t, u;
	char val[16];
	int n = 0;

	if (system("rm -rf " APP_ROOT " && mkdir -p " APP_TIMERS
			" " APP_DATA) != 0) fails++;
	parse(&t, water);
	strcpy(t.id, "water");
	CHECK(timer_add(&t) == 0, "timer_add");
	CHECK(timer_read("water", &u) == 0 && u.every == 30, "timer_read");
	{
		struct stat st;
		CHECK(stat(APP_TIMERS "/water", &st) == 0
			&& (st.st_mode & 0777) == 0600, "timer file mode 0600");
	}
	strcpy(t.id, "two");
	CHECK(timer_add(&t) == 0, "timer_add 2");
	CHECK(timer_list(count_cb, &n) == 2 && n == 2, "timer_list");
	CHECK(timer_remove("two") == 0 && timer_list(NULL, NULL) == 1,
		"timer_remove");
	/* The public note: when, and nothing else, for everybody. */
	{
		struct stat st;
		char b[APP_FILE_MAX];
		mode_t um = umask(077);
		time_t at = utc(2026, 11, 16, 10, 5, 0), w;

		CHECK(timer_public("water", &u) == -1, "no public note yet");
		CHECK(timer_read("water", &t) == 0, "timer_read again");
		w = timer_next(&t, at);
		CHECK(timer_publish(&t) == 0 && w != 0, "timer_publish");
		umask(um);
		CHECK(stat(APP_TIMERS "/.water", &st) == 0
			&& (st.st_mode & 0777) == 0644, "public note mode 0644");
		CHECK(ff_load(APP_TIMERS "/.water", b, sizeof b) > 0
			&& strstr(b, "Title: \nText: \n") != NULL
			&& strstr(b, "Log:") == NULL && strstr(b, "Tone:") == NULL
			&& strstr(b, "ater") == NULL, "public note: no text in it");
		CHECK(timer_public("water", &u) == 0
			&& timer_next(&u, at) == w, "public note: the same time");
		CHECK(timer_read("water", &u) == 0 && u.text[0] != 0,
			"the timer itself keeps its text");
		CHECK(timer_list(NULL, NULL) == 1, "the note is not a timer");
		CHECK(rename(APP_TIMERS "/water", APP_TIMERS "/w") == 0
			&& timer_public("water", &u) == -1
			&& rename(APP_TIMERS "/w", APP_TIMERS "/water") == 0
			&& timer_public("water", &u) == 0,
			"a note whose timer is gone does not count");
		timer_unpublish("water");
		CHECK(timer_public("water", &u) == -1, "timer_unpublish");
		strcpy(u.id, "fourteen-chars");
		CHECK(timer_publish(&u) == -1, "no room for the dot: refused");
	}
	strcpy(t.id, "../x");
	CHECK(timer_add(&t) == -1, "timer_add: bad id refused");
	CHECK(settings_set("remind", "Count", "3") == 0
		&& settings_set("remind", "Sound", "yes") == 0
		&& settings_set("remind", "Count", "4") == 0, "settings_set");
	CHECK(settings_get("remind", "Count", val, sizeof val) == 0
		&& strcmp(val, "4") == 0 && settings_get("remind", "Sound", val,
		sizeof val) == 0 && strcmp(val, "yes") == 0, "settings_get");
	CHECK(settings_get("remind", "None", val, sizeof val) == -1,
		"settings_get: missing key");
	CHECK(settings_set("remind", "A:b", "1") == -1
		&& settings_set("remind", "A", "1\nB: 2") == -1,
		"settings_set: refuses ':' in keys, newlines in values");
}

static unsigned hz(const unsigned char *n, int i)
{
	return n[4*i] | n[4*i+1] << 8;
}

static unsigned ms(const unsigned char *n, int i)
{
	return n[4*i+2] | n[4*i+3] << 8;
}

/* Own chirps (#480): the text both ways, the notes, the ranges. */
static void chirps(void)
{
	unsigned char n[4 * TUNE_MAX], m[4 * TUNE_MAX];
	struct tune_chirp c, d;
	char txt[128];
	int i, k, bad = 0;
	long sum;

	tune_chirp_read(&c, NULL);		/* the defaults */
	CHECK(c.shape == 0 && c.a == 2100 && c.b == 4000 && c.rate == 2
		&& c.duty == 80 && c.bal == 50 && c.len == 2, "chirp defaults");
	k = tune_chirp_text(txt, sizeof txt, &c);
	tune_chirp_read(&d, txt);
	CHECK(k == (int) strlen(txt) && c.a == d.a && c.b == d.b
		&& c.shape == d.shape && c.rate == d.rate && c.duty == d.duty
		&& c.bal == d.bal && c.len == d.len
		&& strncmp(txt, "Chirp: sweep\nA: 2100\n", 21) == 0,
		"chirp text and back");
	k = tune_parse(txt, n, TUNE_MAX);
	CHECK(k > 0 && k <= TUNE_MAX && k == tune_chirp(&c, m, TUNE_MAX)
		&& memcmp(n, m, 4 * k) == 0 && hz(n, 0) == 2100,
		"tune_parse takes a chirp");
	for (i = 0, sum = 0; i < k; i++) sum += ms(n, i);
	CHECK(sum == 2000, "chirp: rate 2, 2 s: 2000 ms");
	/* jump 700/1500, 4 a second, 70 % sound, 30 % of it on A, 3 s:
	 * 250 ms a cycle = A 52, B 123, quiet 75 */
	k = tune_parse("Chirp: jump\nA: 700\nB: 1500\nRate: 4\nDuty: 70\n"
		       "Balance: 30\nLength: 3\n", n, TUNE_MAX);
	CHECK(k == 36 && hz(n, 0) == 700 && ms(n, 0) == 52 && hz(n, 1) == 1500
		&& ms(n, 1) == 123 && hz(n, 2) == 0 && ms(n, 2) == 75,
		"chirp jump notes");
	/* out of range: into the piezo's range; many cycles: cut to max */
	tune_chirp_read(&c, "Chirp: sweep\nA: 50\nB: 9000\nRate: 99\n"
			    "Duty: 100\nBalance: 0\nLength: 9\n");
	CHECK(c.a == TC_HZMIN && c.b == TC_HZMAX && c.rate == 20
		&& c.duty == 100 && c.bal == 10 && c.len == 5, "chirp ranges");
	k = tune_chirp(&c, n, TUNE_MAX);
	for (i = 0; i < k; i++)
		if (hz(n, i) != 0 && (hz(n, i) < 200 || hz(n, i) > 4000)) bad = 1;
	CHECK(k > 0 && k <= TUNE_MAX && !bad, "chirp: at most max, in range");
	CHECK(tune_chirp_text(txt, 20, &c) == -1, "chirp text: small buffer");
}

/* The user's sheet, bars 3 to 19 (the cello an octave up), in 32nds: a
 * held note with its tie is one length; the quarter C of bar 8 sounds 6
 * of its 8 before the repeated C (the rest of 2). */
static const unsigned char ref_bolero[][2] = {
	/* 3 */ {72, 12},{71, 2},{72, 2},{74, 2},{72, 2},{71, 2},{69, 2},
	/* 4 */ {72, 4},{72, 2},{69, 2},{72, 12},{71, 2},{72, 2},
	/* 5 */ {69, 2},{67, 2},{64, 2},{65, 2},{67, 18},
	/* 6 */ {65, 2},{64, 2},{62, 2},{64, 2},{65, 2},{67, 2},{69, 2},{67, 16},
	/* 7 */ {67, 2},{69, 2},{71, 2},{69, 2},{67, 2},{65, 2},{64, 2},{62, 2},
	/* 8 */ {64, 2},{62, 2},{60, 6},{0, 2},{60, 2},{62, 2},{64, 4},{65, 4},
	/* 9, 10 */ {62, 8},{67, 32},{0, 8},
	/* 11 */ {74, 14},{72, 2},{71, 2},{69, 2},{71, 2},{72, 2},
	/* 12 */ {74, 2},{72, 2},{71, 6},{72, 2},{71, 2},{69, 2},{72, 2},{71, 2},{69, 2},{65, 6},
	/* 13 */ {65, 2},{65, 2},{65, 4},{69, 4},{72, 2},{69, 2},{71, 2},{67, 2},
	/* 14 */ {65, 4},{65, 2},{65, 2},{65, 4},{69, 4},{71, 2},{67, 2},{69, 2},{65, 2},
	/* 15 */ {62, 4},{62, 2},{60, 2},{62, 12},{62, 2},{62, 2},
	/* 16 */ {62, 4},{65, 4},{69, 2},{65, 2},{67, 2},{64, 2},{62, 4},{62, 2},{60, 2},
	/* 17 */ {62, 12},{62, 2},{60, 2},{62, 4},{64, 2},{65, 2},
	/* 18 */ {67, 16},{67, 2},{65, 2},{64, 2},{62, 2},
	/* 19 */ {60, 4},{0, 16},
};
/* Jingle Bells, the user's sheet (trumpet in B flat, written G major),
 * at concert pitch an octave up: written D4 E4 G4 A4 B4 C5 D5 E5 sound
 * C5 D5 F5 G5 A5 B-flat5 C6 D6 (72 74 77 79 81 82 84 86); in 32nds. */
#define JB_V1	{72, 4},{81, 4},{79, 4},{77, 4},{72, 12},{72, 4}
#define JB_V2	{72, 4},{81, 4},{79, 4},{77, 4},{74, 12},{74, 4}
#define JB_C1	{81, 4},{81, 4},{81, 8},{81, 4},{81, 4},{81, 8}
#define JB_C2	{81, 4},{84, 4},{77, 6},{79, 2},{81, 8},{0, 8}
#define JB_C3	{82, 4},{82, 4},{82, 6},{82, 2},{82, 4},{81, 4},{81, 4},{81, 2},{81, 2}
static const unsigned char ref_bells[][2] = {
	/* 1, 2 */ JB_V1, JB_V2,
	/* 3 */ {74, 4},{82, 4},{81, 4},{79, 4},{84, 12},{84, 4},
	/* 4 */ {86, 4},{84, 4},{82, 4},{79, 4},{81, 12},{72, 4},
	/* 5, 6 */ JB_V1, JB_V2,
	/* 7 */ {74, 4},{82, 4},{81, 4},{79, 4},{84, 4},{84, 4},{84, 4},{84, 4},
	/* 8 */ {86, 4},{84, 4},{82, 4},{79, 4},{77, 8},{84, 8},
	/* 9-11 */ JB_C1, JB_C2, JB_C3,
	/* 12 */ {81, 4},{79, 4},{79, 4},{81, 4},{79, 8},{84, 8},
	/* 13-15 */ JB_C1, JB_C2, JB_C3,
	/* 16 */ {84, 4},{84, 4},{82, 4},{79, 4},{77, 8},{77, 16},
};
static const unsigned char ref_toccata[][2] = {
	{83, 1},{81, 1},{83, 14},{81, 2},{79, 2},{78, 2},{76, 2},{75, 2},
	{76, 22},{0, 8},{71, 1},{69, 1},{71, 14},{69, 2},{67, 2},{66, 2},
	{64, 2},{63, 2},{64, 22},{0, 8},{76, 2},{74, 2},{72, 2},{71, 2},
	{69, 2},{67, 2},{66, 2},{63, 2},{64, 32},
};
static const unsigned char ref_rising[][2] = {
	{72, 8},{72, 2},{74, 2},{75, 8},{75, 2},{77, 2},{79, 6},{77, 4},
	{75, 2},{75, 2},{72, 8},{84, 2},{84, 6},{84, 4},{84, 2},{82, 10},
	{84, 2},{79, 18},{84, 4},{84, 2},{84, 10},{72, 2},{75, 2},{75, 8},
	{77, 2},{79, 2},{79, 4},{77, 4},{75, 2},{75, 2},{72, 6},{0, 2},
	{79, 2},{79, 2},{77, 6},{75, 4},{72, 2},{67, 6},{67, 2},{70, 2},
	{72, 12},
};

/* The melodies against the music itself: the notes as MIDI numbers and
 * lengths in the tune's smallest unit (written down again, apart from the
 * RTTTL), rendered by tune_parse and compared: every pitch within half a
 * Hz of 440 * 2^((m - 69) / 12), every length within 4 ms of the exact
 * one.  A 1-unit rest after a note is the gap before a repeated note; the
 * tie of two same-pitch pieces is one note. */
static int melody(const char *name, const char *src,
		  const unsigned char ref[][2], int nref, int bpm, int base)
{
	unsigned char n[4 * (TUNE_MAX + 1)];
	int c, i, k = 0, bad = 0, gap, open = 0;
	unsigned lh = 0, lm = 0, hzs[TUNE_MAX], mss[TUNE_MAX];
	double unit = 240000.0 / bpm / base;

	/* room for one note more: a tune of TUNE_MAX notes fits, a longer
	 * one would be cut on the speaker */
	c = tune_parse(src, n, TUNE_MAX + 1);
	if (c < 1 || c > TUNE_MAX) { printf("FAIL: %s parse %d\n", name, c); return 1; }
	for (i = 0; i < c; i++) {
		unsigned f = hz(n, i), m = ms(n, i);

		gap = f == 0 && k > 0 && hzs[k - 1] != 0 && m <= unit + 1.5
		      && i + 1 < c;
		if (gap) { mss[k - 1] += m; open = 0; continue; }
		if (k > 0 && open && f == hzs[k - 1]) { mss[k - 1] += m; continue; }
		hzs[k] = f; mss[k] = m; k++;
		open = f != 0;
	}
	(void) lh; (void) lm;
	if (k != nref) { printf("FAIL: %s has %d notes, the score %d\n", name, k, nref); return 1; }
	for (i = 0; i < k; i++) {
		double want = ref[i][0] ? 440.0 * pow(2.0, (ref[i][0] - 69) / 12.0) : 0;
		double wms = ref[i][1] * unit;

		if (fabs(hzs[i] - want) > 0.51 || fabs(mss[i] - wms) > 4.0) {
			printf("FAIL: %s note %d: %u Hz %u ms, wanted %.2f Hz %.1f ms\n",
				name, i, hzs[i], mss[i], want, wms);
			bad = 1;
		}
	}
	return bad;
}

static void melodies(void)
{
	int b;

	b = melody("bolero", tune_builtin("bolero"), ref_bolero, sizeof ref_bolero / 2, 84, 32);
	fails += b; checks++;
	b = melody("toccata", tune_builtin("toccata"), ref_toccata, sizeof ref_toccata / 2, 72, 32);
	fails += b; checks++;
	b = melody("rising", tune_builtin("rising"), ref_rising, sizeof ref_rising / 2, 144, 16);
	fails += b; checks++;
	/* Bolero's vibro track: the snare's two bars, 10 and 14 strokes,
	 * eighths and sixteenth triplets at 84 */
	{
		unsigned char v[4 * 32];
		int c = tune_parse(tune_vibe("bolero"), v, 32), i, bad = 0;
		long sum = 0;

		for (i = 0; i < c; i++) {
			sum += ms(v, i);
			if (hz(v, i) == 0 || (ms(v, i) != 357 && ms(v, i) != 119))
				bad = 1;
		}
		CHECK(c == 24 && !bad && sum > 4270 && sum < 4300
			&& tune_vibe("troll") == tune_vibe("bolero")
			&& tune_vibe("chime") == NULL && tune_vibe(NULL) == NULL,
			"bolero vibro track: 24 strokes, two bars of 3/4 at 84");
	}
	b = melody("bells", tune_season(12, 24), ref_bells,
		   sizeof ref_bells / 2, 100, 32);
	fails += b; checks++;
	CHECK(tune_season(12, 6) == tune_season(12, 24)
		&& tune_season(12, 25) && tune_season(12, 26)
		&& !tune_season(12, 5) && !tune_season(12, 7)
		&& !tune_season(12, 23) && !tune_season(12, 27)
		&& !tune_season(1, 6) && !tune_season(11, 24)
		&& tune_builtin("bells") == NULL,
		"Jingle Bells on 6, 24, 25, 26 December only, not a choice");
	/* the removed tune still plays: as the Bolero */
	CHECK(tune_builtin("troll") == tune_builtin("bolero")
		&& tune_builtin("bolero") != NULL, "troll is the Bolero now");
}

/* Tones (7b.2): built-in, RTTTL, FMF; the alarm's fields. */
static void tunes(void)
{
	unsigned char n[4 * TUNE_MAX];
	struct app_timer t, u;
	char buf[APP_FILE_MAX];
	int i, c;

	for (i = 0; tune_names[i] != NULL; i++) {
		c = tune_parse(tune_builtin(tune_names[i]), n, TUNE_MAX);
		if (c < 1) printf("FAIL: built-in tone %s\n", tune_names[i]);
		fails += c < 1;
		checks++;
	}
	/* the watch tunes sit on the piezo's range (200 Hz .. 4 kHz) */
	for (i = 0; tune_names[i] != NULL; i++) {
		int j, bad = 0;

		c = tune_parse(tune_builtin(tune_names[i]), n, TUNE_MAX);
		for (j = 0; j < c; j++) {
			unsigned f = n[4 * j] | n[4 * j + 1] << 8;

			if (f != 0 && (f < 200 || f > 4000)) bad = 1;
		}
		if (bad) printf("FAIL: tone %s outside 200..4000 Hz\n", tune_names[i]);
		fails += bad;
		checks++;
	}
	CHECK(tune_builtin("watch") != NULL && tune_builtin("hourly") != NULL
		&& tune_builtin("jingle") != NULL, "the 1980s watch tunes");
	CHECK(tune_builtin("nope") == NULL, "unknown tone");
	/* d=4 at 120 bpm: 500 ms; a4 440 Hz; 8c#6: 1109 Hz, 250 ms */
	c = tune_parse("t:d=4,o=5,b=120:a4,8c#6,p,4e.,16b#", n, TUNE_MAX);
	CHECK(c == 5 && hz(n, 0) == 440 && ms(n, 0) == 500 && hz(n, 1) == 1109
		&& ms(n, 1) == 250 && hz(n, 2) == 0 && hz(n, 3) == 659
		&& ms(n, 3) == 750 && hz(n, 4) == 1047 && ms(n, 4) == 125,
		"RTTTL notes");
	c = tune_parse("Filetype: Flipper Music Format\nVersion: 0\nBPM: 60\n"
		"Duration: 8\nOctave: 4\nNotes: A, 4C5, P, 2G#3.\n", n, TUNE_MAX);
	CHECK(c == 4 && hz(n, 0) == 440 && ms(n, 0) == 500 && hz(n, 1) == 523
		&& ms(n, 1) == 1000 && hz(n, 2) == 0 && hz(n, 3) == 208
		&& ms(n, 3) == 3000, "FMF notes");
	CHECK(tune_parse("t:d=4,o=5,b=120:a,b,c,d,e,f,g,a", n, 3) == 3,
		"at most max notes");
	CHECK(tune_parse("just text", n, TUNE_MAX) == -1
		&& tune_parse("t:x=4:a", n, TUNE_MAX) == -1
		&& tune_parse("t:d=4,o=5,b=120:a,z", n, TUNE_MAX) == -1
		&& tune_parse("t:b=0:a", n, TUNE_MAX) == -1, "bad tunes");
	/* chords (the user's wish, 2026-12-07): '+' joins pitches; all but
	 * the last carry TUNE_CHORD | the step, a= sets it (default 25) */
	c = tune_parse("t:d=4,o=5,b=120:c+d#+g,8a4,2c5+e5", n, TUNE_MAX);
	CHECK(c == 6 && hz(n, 0) == 523 && ms(n, 0) == (TUNE_CHORD | 25)
		&& hz(n, 1) == 622 && ms(n, 1) == (TUNE_CHORD | 25)
		&& hz(n, 2) == 784 && ms(n, 2) == 500
		&& hz(n, 3) == 440 && ms(n, 3) == 250
		&& hz(n, 4) == 523 && ms(n, 4) == (TUNE_CHORD | 25)
		&& hz(n, 5) == 659 && ms(n, 5) == 1000, "RTTTL chords");
	c = tune_parse("t:d=4,o=5,b=120,a=15:4c.+e", n, TUNE_MAX);
	CHECK(c == 2 && ms(n, 0) == (TUNE_CHORD | 15) && ms(n, 1) == 750,
		"a chord's dot, a=15");
	CHECK(tune_parse("t:a=1:c+e", n, TUNE_MAX) == 2
		&& ms(n, 0) == (TUNE_CHORD | 5)
		&& tune_parse("t:a=500:c+e", n, TUNE_MAX) == 2
		&& ms(n, 0) == (TUNE_CHORD | 100), "the step is 5 to 100 ms");
	c = tune_parse("Filetype: Flipper Music Format\nVersion: 0\nBPM: 60\n"
		"Duration: 4\nOctave: 5\nArpeggio: 40\nNotes: C+E+G, A\n", n,
		TUNE_MAX);
	CHECK(c == 4 && ms(n, 0) == (TUNE_CHORD | 40) && ms(n, 2) == 1000
		&& ms(n, 3) == 1000, "FMF chords, Arpeggio:");
	CHECK(tune_parse("t:d=4,o=5,b=120:a,b,c+e+g", n, 4) == 2
		&& tune_parse("t:d=4,o=5,b=120:a,c+e", n, 2) == 1,
		"a chord that does not fit is left out whole");
	CHECK(tune_parse("t:d=4,o=5,b=120:c+p", n, TUNE_MAX) == -1
		&& tune_parse("t:d=4,o=5,b=120:p+c", n, TUNE_MAX) == -1,
		"no rest in a chord");
	c = tune_parse("t:d=1,o=5,b=1:c", n, TUNE_MAX);
	CHECK(c == 1 && ms(n, 0) == TUNE_CHORD - 1, "a note is at most 32767 ms");
	chirps();

	parse(&t, "Kind: daily\nTime: 07:00\nCategory: alarm\nTone: rise\n"
		  "Ring: 15\nRamp: yes\nSnooze: 9\nTitle: Wake\n");
	CHECK(strcmp(t.tone, "rise") == 0 && t.ring == 15 && t.ramp == 1,
		"Tone, Ring, Ramp");
	CHECK(timer_format(&t, buf, sizeof buf) > 0, "format alarm");
	strcpy(u.id, "t");
	CHECK(timer_parse(&u, buf) == 0 && memcmp(&t, &u, sizeof t) == 0,
		"alarm: format and parse again");
	parse(&t, "Kind: interval\nStart: 09:00\nEnd: 17:00\nEvery: 30\n"
		  "Category: reminder\nLog: remind\nTone: /home/f/a.fmf\n");
	CHECK(strcmp(t.log, "remind") == 0 && strcmp(t.tone, "/home/f/a.fmf")
		== 0, "Log, Tone: a file");
	CHECK(timer_format(&t, buf, sizeof buf) > 0 && (strcpy(u.id, "t"),
		timer_parse(&u, buf)) == 0 && memcmp(&t, &u, sizeof t) == 0,
		"reminder: format and parse again");
	strcpy(buf, "Kind: once\nAt: 5\nTone: nope\n");
	CHECK(timer_parse(&u, buf) == -1, "unknown built-in tone refused");
	strcpy(buf, "Kind: once\nAt: 5\nTone: /a/../b\n");
	CHECK(timer_parse(&u, buf) == -1, "tone path with .. refused");
	strcpy(buf, "Kind: once\nAt: 5\nTone: alarm/tone.rtttl\n");
	CHECK(timer_parse(&u, buf) == 0 && strcmp(u.tone, "alarm/tone.rtttl")
		== 0, "Tone: a file under APP_DATA");
	strcpy(buf, "Kind: once\nAt: 5\nTone: alarm/../x\n");
	CHECK(timer_parse(&u, buf) == -1, "Tone under APP_DATA with .. refused");
	strcpy(buf, "Kind: once\nAt: 5\nRing: 61\n");
	CHECK(timer_parse(&u, buf) == -1, "Ring over 60 refused");
	strcpy(buf, "Kind: once\nAt: 5\nLog: ../x\n");
	CHECK(timer_parse(&u, buf) == -1, "bad Log refused");

	/* 7b.2: ring settings. */
	parse(&t, "Kind: daily\nTime: 06:30\nCategory: alarm\n"
		  "Mode: escalating\nStep: 20\nOut: vibro, led,screen\n"
		  "Sound: single\n");
	CHECK(t.ramp == 1 && t.step == 20 && t.single == 1
		&& t.flags == (NF_VIBRO | NF_LED | NF_SCREEN),
		"Mode, Step, Out, Sound: single");
	CHECK(timer_format(&t, buf, sizeof buf) > 0
		&& strstr(buf, "\nOut: vibro,led,screen\n") != NULL
		&& strstr(buf, "\nSound: single\n") != NULL
		&& strstr(buf, "\nMode: escalating\nStep: 20\n") != NULL,
		"ring settings written");
	strcpy(u.id, "t");
	CHECK(timer_parse(&u, buf) == 0 && memcmp(&t, &u, sizeof t) == 0,
		"ring settings: format and parse again");
	parse(&t, "Kind: once\nAt: 5\nOut: none\nSound: multi\n"
		  "Mode: steady\n");
	CHECK(t.flags == 0 && t.single == 0 && t.ramp == 0, "Out: none, steady");
	CHECK(timer_format(&t, buf, sizeof buf) > 0
		&& strstr(buf, "\nOut: none\nSound: multi\n") != NULL
		&& strstr(buf, "Mode:") == NULL, "Out: none written");
	parse(&t, "Kind: once\nAt: 5\nOut: sound\nSound: yes\nVibro: yes\n");
	CHECK(t.flags == (NF_SOUND | NF_VIBRO), "older Sound:/Vibro: after Out:");
	parse(&t, "Kind: once\nAt: 5\nOut: led\nSound: single\n");
	CHECK(t.flags == NF_LED && t.single, "Sound: single keeps Out:");
	parse(&t, "Kind: once\nAt: 5\nRamp: yes\n");
	CHECK(t.ramp == 1 && t.flags == NF_ALL, "Ramp: yes = escalating");
	strcpy(buf, "Kind: once\nAt: 5\nOut: sound,horn\n");
	CHECK(timer_parse(&u, buf) == -1, "unknown output refused");
	strcpy(buf, "Kind: once\nAt: 5\nMode: loud\n");
	CHECK(timer_parse(&u, buf) == -1, "unknown Mode refused");
	strcpy(buf, "Kind: once\nAt: 5\nStep: 4\n");
	CHECK(timer_parse(&u, buf) == -1, "Step under 5 refused");
	strcpy(buf, "Kind: once\nAt: 5\nStep: 121\n");
	CHECK(timer_parse(&u, buf) == -1, "Step over 120 refused");
}

static void logs(void)
{
	char buf[128];

	CHECK(app_log("remind", "remind-1", 1790000000) == 0
		&& app_log("remind", "remind-2", 5) == 0, "app_log");
	CHECK(ff_load(APP_DATA "/remind/log", buf, sizeof buf) > 0
		&& strcmp(buf, "1790000000 remind-1\n5 remind-2\n") == 0,
		"the log lines");
	CHECK(app_log("../x", "a", 1) == -1 && app_log("remind", "a/b", 1)
		== -1, "app_log: bad names refused");
}

/* T23c: notify_post's record for the desktop (gui/desktop.c dk_parse). */
static void desk_record(void)
{
	char b[APP_DESK_LINE + 8], longt[200];
	int n;

	n = notify_record(b, sizeof b, TC_REMINDER, 21, 345, "Water", "Drink\ta glass");
	b[n > 0 ? n : 0] = 0;
	CHECK(strcmp(b, "notify\treminder\t21\t345\tWater\tDrink\\ta glass\n") == 0,
		"desktop record: reminder, the tab escaped");
	n = notify_record(b, sizeof b, TC_INFO, 0, 1, "a\\b", "x\ny");
	b[n > 0 ? n : 0] = 0;
	CHECK(strcmp(b, "notify\tinfo\t0\t1\ta\\\\b\tx\\ny\n") == 0,
		"desktop record: info, backslash and newline escaped");
	CHECK(notify_record(b, sizeof b, TC_ALARM, 0, 1, "Wake", "") == -1,
		"desktop record: alarms are not for the desktop (K.4)");
	memset(longt, '\t', sizeof longt - 1);
	longt[sizeof longt - 1] = 0;
	n = notify_record(b, sizeof b, TC_INFO, 65535, 32767, "T", longt);
	CHECK(n == APP_DESK_LINE - 1 && b[n - 1] == '\n' && b[n - 2] == 't'
		&& b[n - 3] == '\\', "desktop record: a long text cut whole, "
		"at most 128 B");
}

static void wavs(void)
{
	unsigned char h[64] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\1\0\1\0\x40\x1f\0\0\x40\x1f\0\0\1\0\x08\0data\x08\0\0\0";
	unsigned char pcm[16], out[64];
	struct wav_info w;
	struct wav_cvt c;
	int i, used, n;

	CHECK(wav_parse(h, 44, &w) == 0 && w.rate == 8000 && w.chans == 1 &&
	      w.bits == 8 && w.data_off == 44 && w.data_len == 8, "wav header");
	CHECK(wav_parse(h, 30, &w) == -1, "wav header cut short");
	CHECK(wav_parse((const unsigned char *)"RIFX0000WAVE", 12, &w) == -1,
							"not a wav");
	h[20] = 3;	/* float */
	CHECK(wav_parse(h, 44, &w) == -2, "wav float: unsupported");
	h[20] = 1;
	h[22] = 6;	/* 6 channels */
	CHECK(wav_parse(h, 44, &w) == -2, "wav 6 channels: unsupported");
	h[22] = 1;
	wav_parse(h, 44, &w);
	for (i = 0; i < 8; i++) pcm[i] = (unsigned char)(i * 30);
	memset(&c, 0, sizeof(c));
	c.w = w;
	n = wav_convert(&c, pcm, 8, out, 64, 8000, &used);
	CHECK(n == 8 && used == 8 && out[3] == 90 && out[7] == 210,
							"wav 8 kHz as is");
	memset(&c, 0, sizeof(c));
	c.w = w;
	n = wav_convert(&c, pcm, 8, out, 64, 16000, &used);
	CHECK(n == 16 && out[0] == 0 && out[1] == 0 && out[2] == 30,
							"wav doubled");
	memset(&c, 0, sizeof(c));
	c.w = w;
	n = wav_convert(&c, pcm, 8, out, 64, 4000, &used);
	CHECK(n == 4 && used == 8, "wav halved");
	memset(&c, 0, sizeof(c));
	c.w = w;
	n = wav_convert(&c, pcm, 8, out, 4, 8000, &used);
	CHECK(n <= 4 && used <= 4 && n >= 3, "wav output limited");
	CHECK(wav_convert(&c, pcm, 8, out, 64, 5, &used) == -1, "bad rate");
	/* 16 bit stereo: (-32768 + 32767) / 2 -> 128; full scale */
	w.bits = 16; w.chans = 2;
	memset(&c, 0, sizeof(c));
	c.w = w;
	memset(pcm, 0, sizeof(pcm));
	pcm[1] = 0x80; pcm[3] = 0x7f;	/* L = -32768, R = 32767 */
	pcm[5] = 0x7f; pcm[7] = 0x7f;	/* both max */
	n = wav_convert(&c, pcm, 9, out, 64, 8000, &used);
	CHECK(n == 2 && used == 8 && out[0] == 127 && out[1] == 255,
					"wav 16 bit stereo, whole frames only");
}

int main(void)
{
	desk_record();
	interval_week("UTC0", 0);
	interval_week("CET-1CEST,M3.5.0,M10.5.0/3", 1);
	sweep("UTC0", water);
	sweep("CET-1CEST,M3.5.0,M10.5.0/3", water);
	sweep("CET-1CEST,M3.5.0,M10.5.0/3",
	      "Kind: interval\nStart: 01:00\nEnd: 04:00\nEvery: 20\nInclusive: yes\n");
	sweep("CET-1CEST,M3.5.0,M10.5.0/3", "Kind: daily\nTime: 02:30\nDays: Su We\n");
	daily_dst();
	missed();
	policy();
	format();
	spool();
	tunes();
	melodies();
	wavs();
	logs();
	printf("libapp: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
