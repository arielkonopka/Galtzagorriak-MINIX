/* tztest - the libc's time zone code (src/lib/ansi/tzcode.c and the
 * per-program part: misc.c, gmtime.c, localtime.c, mktime.c) on the PC,
 * against the PC's own C library.
 *
 * The MINIX functions are built as gz_gmtime(), gz_localtime(),
 * gz_mktime() and gz_tzname[] (the Makefile renames them), so both
 * libraries are in one program:
 *
 *   - every rule of /usr/share/zones (the zones of Settings > Time), every
 *     10 minutes from 2019 to 2033 (once a day for a zone without summer
 *     time; a rule that several zones share once): the same local time as
 *     the PC's;
 *   - mktime() brings every such local time back, but for the hour that
 *     the clocks repeat in autumn;
 *   - known dates: the weeks and the hour that the original got wrong
 *     (the last Sunday of a month on the 31st; the end of summer time);
 *   - gmtime() far outside 1970-2106;
 *   - TZ values the parser must refuse, and a change of TZ on the way.
 */
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct tm *gz_gmtime(const time_t *);
struct tm *gz_localtime(const time_t *);
time_t gz_mktime(struct tm *);
extern char *gz_tzname[2];

static int fails, checks;

static void check(int ok, const char *what)
{
	checks++;
	if (!ok) {
		fails++;
		printf("FAIL: %s\n", what);
	}
}

static void zone(const char *tz)
{
	setenv("TZ", tz, 1);
	tzset();
}

static int same(const struct tm *a, const struct tm *b)
{
	return a->tm_sec == b->tm_sec && a->tm_min == b->tm_min
		&& a->tm_hour == b->tm_hour && a->tm_mday == b->tm_mday
		&& a->tm_mon == b->tm_mon && a->tm_year == b->tm_year
		&& a->tm_wday == b->tm_wday && a->tm_yday == b->tm_yday
		&& (a->tm_isdst > 0) == (b->tm_isdst > 0);
}

/* One rule, 2019-01-01 to 2033-01-01 UTC, every 10 minutes. */
static void rule(const char *label, const char *tz)
{
	struct tm pc, gz, before, after, back;
	time_t t, u;
	long bad_local = 0, bad_back = 0;
	char what[200];
	/* Without summer time one time a day will do (at changing hours) */
	long step = strchr(tz, ',') != NULL ? 600 : 86400 + 3600;

	zone(tz);
	for (t = 1546300800L; t < 1988150400L; t += step) {
		localtime_r(&t, &pc);
		gz = *gz_localtime(&t);
		if (!same(&pc, &gz)) {
			if (!bad_local++)
				printf("%s (%s): %lld is %02d:%02d dst %d, "
					"the PC says %02d:%02d dst %d\n",
					label, tz, (long long) t, gz.tm_hour,
					gz.tm_min, gz.tm_isdst, pc.tm_hour,
					pc.tm_min, pc.tm_isdst);
			continue;
		}
		/* Not near a change of the clocks: mktime() knows which */
		u = t - 3600;
		localtime_r(&u, &before);
		u = t + 3600;
		localtime_r(&u, &after);
		if (before.tm_isdst != pc.tm_isdst
					|| after.tm_isdst != pc.tm_isdst)
			continue;
		back = gz;
		back.tm_isdst = -1;
		if (gz_mktime(&back) != t || !same(&back, &gz)) bad_back++;
	}
	snprintf(what, sizeof(what), "%s (%s): local time as the PC's", label,
									tz);
	check(bad_local == 0, what);
	snprintf(what, sizeof(what), "%s (%s): mktime() back", label, tz);
	check(bad_back == 0, what);
}

static int local_is(time_t t, int mo, int d, int h, int mi, int dst)
{
	struct tm *tm = gz_localtime(&t);

	return tm->tm_mon == mo - 1 && tm->tm_mday == d && tm->tm_hour == h
		&& tm->tm_min == mi && tm->tm_isdst == dst;
}

int main(void)
{
	static const char *refused[] = {
		":Europe/Madrid", "ab1", "A-1", "ABC", "ABC-", "CET-25",
		"CET-1:60", "bad", "", NULL
	};
	static char seen[128][64];
	char line[128], label[64], tz[64], big[400];
	struct tm *g, pc;
	FILE *f;
	time_t t;
	int i, n = 0, nseen = 0, r;
	unsigned long long s = 88172645463325252ULL;

	/* Every zone of the table */
	f = fopen(TZ_SRC, "r");
	if (f == NULL) {
		perror(TZ_SRC);
		return 1;
	}
	while (fgets(line, sizeof(line), f) != NULL) {
		if (line[0] == '#' || sscanf(line, "%63s %63s", label, tz) != 2)
			continue;
		n++;
		for (i = 0; i < nseen && strcmp(seen[i], tz) != 0; i++)
			;
		if (i < nseen || nseen == 128) continue;
		strcpy(seen[nseen++], tz);
		rule(label, tz);
	}
	fclose(f);
	check(n >= 50, "the zone table was read");

	/* Known dates, Europe/Madrid.  2019: March 31 is a Sunday. */
	zone("CET-1CEST,M3.5.0,M10.5.0/3");
	check(local_is(1553428800L, 3, 24, 13, 0, 0),
		"2019-03-24 12:00 UTC is 13:00 CET (not yet summer time)");
	check(local_is(1553993999L, 3, 31, 1, 59, 0)
		&& local_is(1553994000L, 3, 31, 3, 0, 1),
		"2019-03-31: 01:59 CET, then 03:00 CEST");
	/* 2027: October 31 is a Sunday. */
	check(local_is(1824379200L, 10, 24, 14, 0, 1),
		"2027-10-24 12:00 UTC is 14:00 CEST (still summer time)");
	check(local_is(1824944399L, 10, 31, 2, 59, 1)
		&& local_is(1824944400L, 10, 31, 2, 0, 0),
		"2027-10-31: 02:59 CEST, then 02:00 CET");
	check(strcmp(gz_tzname[0], "CET") == 0
		&& strcmp(gz_tzname[1], "CEST") == 0, "tzname: CET, CEST");

	/* A change of TZ is seen, also back to a value used before */
	zone("EST5EDT,M3.2.0,M11.1.0");
	r = local_is(1553428800L, 3, 24, 8, 0, 1);
	zone("CET-1CEST,M3.5.0,M10.5.0/3");
	r = r && local_is(1553428800L, 3, 24, 13, 0, 0);
	zone("UTC0");
	r = r && local_is(1553428800L, 3, 24, 12, 0, 0)
		&& strcmp(gz_tzname[0], "UTC") == 0;
	check(r, "TZ changed three times");

	/* Refused values: no zone name is left, the time is as it was (the
	 * parser stops at the error); none may read or write out of bounds
	 * (the sanitizers). */
	for (i = 0; refused[i] != NULL; i++) {
		zone("UTC0");
		t = 1553428800L;
		(void) gz_localtime(&t);
		zone(refused[i]);
		g = gz_localtime(&t);
		if (g == NULL || g->tm_hour != 12 || g->tm_isdst != 0) break;
	}
	check(refused[i] == NULL, "refused TZ values: UTC stays");
	memset(big, 'A', sizeof(big) - 1);
	big[sizeof(big) - 1] = '\0';
	zone(big);
	t = 1553428800L;
	g = gz_localtime(&t);
	check(g != NULL && g->tm_hour == 12, "a TZ of 399 characters");
	zone("LONGNAMEXYZW-3LONGDSTNAMEQQ,M4.1.0,M9.5.6/23:59:59");
	(void) gz_localtime(&t);
	check(strcmp(gz_tzname[0], "LONGNAMEXY") == 0
		&& strcmp(gz_tzname[1], "LONGDSTNAM") == 0,
		"zone names are cut at 10 characters");

	/* gmtime() over +-3 million years against the PC's */
	zone("UTC0");
	r = 1;
	for (i = 0; i < 200000 && r; i++) {
		s ^= s << 13; s ^= s >> 7; s ^= s << 17;
		t = (time_t) ((long long) (s % 200000000000000ULL)
						- 100000000000000LL);
		g = gz_gmtime(&t);
		gmtime_r(&t, &pc);
		r = g != NULL && same(g, &pc);
		if (r) {
			pc = *g;
			r = gz_mktime(&pc) == t;
		}
	}
	check(r, "gmtime() and mktime() over +-3 million years");
	t = (time_t) 0x7FFFFFFFFFFFFFFFLL;
	check(gz_gmtime(&t) == NULL && gz_localtime(&t) == NULL,
		"a time out of range: NULL");

	printf("tztest: %d checks, %d failed (%d zones, %d rules)\n", checks,
							fails, n, nseen);
	return fails != 0;
}
