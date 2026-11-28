/*
 * tzcode - the time conversions and the TZ parser, without any state
 */
/* From misc.c 1.11, gmtime.c 1.4, localtime.c 1.3 and mktime.c 1.5
 * (91/04/22, ceriel; mktime fix: Michael A. Temari, 03/01/96).
 */

/* Galtzagorriak (flash savings, 2026-11-28): this code used to be in every
 * program that touches the time (2.9 KB each), with 562 B of variables.  It
 * is now once in the shared libc.  Nothing here has data of its own: the
 * zone a process uses is in a struct _tzctx and the broken down time in a
 * struct tm, both in the program (misc.c, gmtime.c), so a process that never
 * asks for the time pays nothing.  For that reason there are no tables and
 * no string constants in this file either: each one would cost a GOT word
 * in the libc area of every process.
 *
 * What went away with the variables:
 *   - the copy of the last TZ (240 B): a 32-bit FNV-1a hash of it;
 *   - the rule buffer (120 B): it was only written to, never read;
 *   - _ytab: mdays();
 *   - the branches for BSD and System V that were never built here.
 * Two errors of the original are corrected on the way (see date_of() and
 * dstget()); apart from them the results are the same, time for time
 * (tests/host tztest compares with the PC's C library).
 *
 * time_t is 64-bit and signed (spec R2d.4): the dates come from the
 * days-from-civil conversions (H. Hinnant, "chrono-compatible low-level
 * date algorithms", public domain), no year loops.
 */

#include	<time.h>
#include	<limits.h>
#include	<errno.h>
#include	<string.h>
#include	"loc_time.h"

#define	RULE_LEN	120
#define	MAXDAYS	0x7F000000L	/* |days| fitting days + 719468 in a long */
#define	MAXYEAR	5000000L

#define	ISDIGIT(c)	((c) >= '0' && (c) <= '9')

/* Days of a month (0 = January). */
static int
mdays(int leap, int month)
{
	if (month == 1) return 28 + leap;
	return 30 + ((0xAD5 >> month) & 1);
}

static const char *
parseZoneName(register char *buf, register const char *p)
{
	register int n = 0;

	if (*p == ':') return NULL;
	while (*p && !ISDIGIT(*p) && *p != ',' && *p != '-' && *p != '+') {
		if (n < TZ_LEN)
			*buf++ = *p;
		p++;
		n++;
	}
	if (n < 3) return NULL;				/* error */
	*buf = '\0';
	return p;
}

static const char *
parseTime(register long *tm, const char *p, register struct _dsttype *dst)
{
	register int n = 0;
	register const char *q = p;
	char ds_type = (dst ? dst->ds_type : '\0');

	if (dst) dst->ds_type = 'U';

	*tm = 0;
	while(*p >= '0' && *p <= '9') {
		n = 10 * n + (*p++ - '0');
	}
	if (q == p) return NULL;	/* "The hour shall be required" */
	if (n < 0 || n >= 24)	return NULL;
	*tm = n * 60 * 60;
	if (*p == ':') {
		p++;
		n = 0;
		while(*p >= '0' && *p <= '9') {
			n = 10 * n + (*p++ - '0');
		}
		if (q == p) return NULL;	/* format error */
		if (n < 0 || n >= 60)	return NULL;
		*tm += n * 60;
		if (*p == ':') {
			p++;
			n = 0;
			while(*p >= '0' && *p <= '9') {
				n = 10 * n + (*p++ - '0');
			}
			if (q == p) return NULL;	/* format error */
			if (n < 0 || n >= 60)	return NULL;
			*tm += n;
		}
	}
	if (dst) {
		dst->ds_type = ds_type;
		dst->ds_sec = *tm;
	}
	return p;
}

static const char *
parseDate(register const char *p, struct _dsttype *dstinfo)
{
	register const char *q;
	register int n = 0;
	int cnt = 0;
	char ds_type;

	if (*p != 'M') {
		if (*p == 'J') {
			p++;
			ds_type = 'J';
		}
		else	ds_type = 'Z';
		q = p;
		while(*p >= '0' && *p <= '9') {
			n = 10 * n + (*p++ - '0');
		}
		if (q == p) return NULL;	/* format error */
		if (n < (ds_type == 'J') || n > 365) return NULL;
		dstinfo->ds_type = ds_type;
		dstinfo->ds_date[0] = n;
		return p;
	}
	ds_type = 'M';
	do {
		p++;
		q = p;
		n = 0;
		while(*p >= '0' && *p <= '9') {
			n = 10 * n + (*p++ - '0');
		}
		if (q == p) return NULL;	/* format error */
		/* month 1-12, week 1-5, day 0-6 */
		if (n < (cnt < 2) || n > (cnt == 0 ? 12 : cnt == 1 ? 5 : 6))
			return NULL;
		dstinfo->ds_date[cnt] = n;
		cnt++;
	} while (cnt < 3 && *p == '.');
	if (cnt != 3) return NULL;
	dstinfo->ds_type = ds_type;
	return p;
}

static const char *
parseRule(register const char *p, register struct _tzctx *c)
{
	long tod;	/* a time of day */

	if (!(p = parseDate(p, &c->tz_start))) return NULL;
	if (*p == '/') {
		p++;
		if (!(p = parseTime(&tod, p, &c->tz_start))) return NULL;
	}
	if (*p != ',') return NULL;
	p++;
	if (!(p = parseDate(p, &c->tz_end))) return NULL;
	if (*p == '/') {
		p++;
		if (!(p = parseTime(&tod, p, &c->tz_end))) return NULL;
	}
	if (*p) return NULL;
	return p;
}

/* The following routine parses timezone information in POSIX-format. For
 * the requirements, see IEEE Std 1003.1-1988 section 8.1.1.
 * The function returns as soon as it spots an error.
 * p is the value of TZ (the caller's getenv("TZ")), or NULL.
 */
void
_tm_tzset(register struct _tzctx *c, register const char *p)
{
	long tz, dst = 60 * 60, sign = 1;
	char name[TZ_LEN + 1];
	register const char *q;
	unsigned long h = TZ_NOHASH;

	if (!p) return;

	if (*p == ':') {
		/*
		 * According to POSIX, this is implementation defined.
		 * Since it depends on the particular operating system, we
		 * can do nothing.
		 */
		return;
	}

	for (q = p; *q; q++)
		h = (h ^ (unsigned char) *q) * 16777619UL;
	if (h == c->tz_hash) return;		/* nothing changed */

	c->tz_name[0][0] = '\0';
	c->tz_name[1][0] = '\0';
	c->tz_start.ds_type = 'U';
	c->tz_start.ds_sec = 2 * 60 * 60;
	c->tz_end.ds_type = 'U';
	c->tz_end.ds_sec = 2 * 60 * 60;

	if (q - p > 2 * RULE_LEN) return;
	c->tz_hash = h;

	if (!(p = parseZoneName(name, p))) return;

	if (*p == '-') {
		sign = -1;
		p++;
	} else if (*p == '+') p++;

	if (!(p = parseTime(&tz, p, NULL))) return;
	tz *= sign;
	c->tz_timezone = tz;
	strncpy(c->tz_name[0], name, TZ_LEN);

	if (!(c->tz_daylight = (*p != '\0'))) return;

	name[0] = '\0';
	if (!(p = parseZoneName(name, p))) return;
	strncpy(c->tz_name[1], name, TZ_LEN);

	if (*p && (*p != ','))
		if (!(p = parseTime(&dst, p, NULL))) return;
	c->tz_dst_off = dst;		/* dst was initialized to 1 hour */
	if (*p) {
		if (*p != ',') return;
		p++;
		if (strlen(p) > RULE_LEN) return;
		if (!(p = parseRule(p, c))) return;
	}
}

static int
last_sunday(register int day, register struct tm *timep)
{
	int first = FIRSTSUNDAY(timep);

	if (day >= 58 && LEAPYEAR(YEAR0 + timep->tm_year)) day++;
	if (day < first) return first;
	return day - (day - first) % 7;
}

static int
date_of(register struct _dsttype *dst, struct tm *timep)
{
	int leap = LEAPYEAR(YEAR0 + timep->tm_year);
	int firstday, tmpday;
	register int day, month;

	if (dst->ds_type != 'M') {
		return dst->ds_date[0] -
			    (dst->ds_type == 'J'
				&& leap
				&& dst->ds_date[0] < 58);
	}
	day = 0;
	month = 1;
	while (month < dst->ds_date[0]) {
		day += mdays(leap, month - 1);
		month++;
	}
	firstday = (day + FIRSTDAYOF(timep)) % 7;
	tmpday = day;
	day += (dst->ds_date[2] - firstday + 7) % 7
		+ 7 * (dst->ds_date[1] - 1);
	/* Past the end of the month ("the last one", week 5)?  The month is
	 * ds_date[0], which is month here and month - 1 for mdays().  (The
	 * original took _ytab[leap][month], the days of the month AFTER it:
	 * when the last Sunday of March or October was the 31st, the change
	 * to and from summer time came a week early.)
	 */
	if (day >= tmpday + mdays(leap, month - 1)) day -= 7;
	return day;
}

/*
 * The default dst transitions are those for Western Europe (except Great
 * Britain).
 * timep is either a time of the normal zone (std, from _tm_local()) or the
 * caller's own idea of the local time (mktime() with tm_isdst < 0).
 */
static unsigned
dstget(register struct tm *timep, register struct _tzctx *c, int std)
{
	int begindst, enddst;
	register struct _dsttype *dsts = &c->tz_start, *dste = &c->tz_end;
	int do_dst = 0;

	timep->tm_isdst = c->tz_daylight;
	if (!c->tz_daylight) return 0;

	if (dsts->ds_type != 'U')
		begindst = date_of(dsts, timep);
	else begindst = last_sunday(89, timep);	/* last Sun before Apr */
	if (dste->ds_type != 'U')
		enddst = date_of(dste, timep);
	else enddst = last_sunday(272, timep);	/* last Sun in Sep */

	/* assume begindst != enddst (otherwise it would be no use) */
	if (begindst < enddst) {		/* northern hemisphere */
		if (timep->tm_yday > begindst && timep->tm_yday < enddst)
			do_dst = 1;
	} else {				/* southern hemisphere */
		if (timep->tm_yday > begindst || timep->tm_yday < enddst)
			do_dst = 1;
	}

	if (!do_dst
	    && (timep->tm_yday == begindst || timep->tm_yday == enddst)) {
		long dsttranssec;	/* transition when day is this old */
		long cursec;

		if (timep->tm_yday == begindst)
			dsttranssec = dsts->ds_sec;
		else	dsttranssec = dste->ds_sec;
		cursec = ((timep->tm_hour * 60) + timep->tm_min) * 60L
			    + timep->tm_sec;

		/* The rule gives the end in summer time: a normal time
		 * is that much earlier.  (The original compared it as it
		 * was, so summer time lasted an hour too long.)
		 */
		if ((timep->tm_yday == begindst && cursec >= dsttranssec)
		    || (timep->tm_yday == enddst
			&& cursec + (std ? c->tz_dst_off : 0) < dsttranssec))
			do_dst = 1;
	}
	if (do_dst) return c->tz_dst_off;
	timep->tm_isdst = 0;
	return 0;
}

/* gmtime() into the caller's struct tm.  Times from 1970 to 2106 take a
 * 32-bit path; others divide in 64 bits.  Out of range (beyond about
 * +-5 million years): NULL, as POSIX (EOVERFLOW; ERANGE here).
 */
struct tm *
_tm_gmtime(register const time_t *timer, register struct tm *timep)
{
	time_t time = *timer;
	unsigned long dayclock, doe, yoe, doy, mp;
	long days, era, y;

	if ((unsigned long long) time <= 0xFFFFFFFFULL) {
		/* 1970-2106: 32-bit division only */
		dayclock = (unsigned long) time % SECS_DAY;
		days = (long) ((unsigned long) time / SECS_DAY);
	} else {
		long long d = time / SECS_DAY;
		long long r = time % SECS_DAY;

		if (r < 0) { r += SECS_DAY; d--; }
		if (d > MAXDAYS || d < -MAXDAYS) {
			errno = ERANGE;	/* no EOVERFLOW in MINIX */
			return NULL;
		}
		days = (long) d;
		dayclock = (unsigned long) r;
	}

	timep->tm_sec = dayclock % 60;
	timep->tm_min = (dayclock % 3600) / 60;
	timep->tm_hour = dayclock / 3600;
	timep->tm_wday = (int) ((days % 7 + 11) % 7);	/* day 0 was a thursday */

	/* civil_from_days: eras of 400 years from 0000-03-01 */
	days += 719468;
	era = (days >= 0 ? days : days - 146096) / 146097;
	doe = (unsigned long) (days - era * 146097);		/* [0, 146096] */
	yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	y = (long) yoe + era * 400;
	doy = doe - (365 * yoe + yoe / 4 - yoe / 100);		/* [0, 365] */
	mp = (5 * doy + 2) / 153;				/* March = 0 */
	timep->tm_mday = (int) (doy - (153 * mp + 2) / 5 + 1);
	if (mp < 10) {
		timep->tm_mon = (int) mp + 2;
		timep->tm_yday = (int) doy + 59 + LEAPYEAR(y);
	} else {
		timep->tm_mon = (int) mp - 10;
		y++;
		timep->tm_yday = (int) doy - 306;
	}
	timep->tm_year = (int) (y - YEAR0);
	timep->tm_isdst = 0;

	return timep;
}

/* mktime() for the zone in c.  Years beyond about +-5 million give
 * (time_t) -1.
 */
time_t
_tm_mktime(register struct tm *timep, struct _tzctx *c)
{
	register long day, y, era;
	unsigned long yoe, doe, mp;
	register int tm_year;
	int yday, month;
	time_t seconds;
	unsigned dst;

	timep->tm_min += timep->tm_sec / 60;
	timep->tm_sec %= 60;
	if (timep->tm_sec < 0) {
		timep->tm_sec += 60;
		timep->tm_min--;
	}
	timep->tm_hour += timep->tm_min / 60;
	timep->tm_min = timep->tm_min % 60;
	if (timep->tm_min < 0) {
		timep->tm_min += 60;
		timep->tm_hour--;
	}
	day = timep->tm_hour / 24;
	timep->tm_hour= timep->tm_hour % 24;
	if (timep->tm_hour < 0) {
		timep->tm_hour += 24;
		day--;
	}
	timep->tm_year += timep->tm_mon / 12;
	timep->tm_mon %= 12;
	if (timep->tm_mon < 0) {
		timep->tm_mon += 12;
		timep->tm_year--;
	}
	day += (timep->tm_mday - 1);
	while (day < 0) {
		if(--timep->tm_mon < 0) {
			timep->tm_year--;
			timep->tm_mon = 11;
		}
		day += mdays(LEAPYEAR(YEAR0 + timep->tm_year), timep->tm_mon);
	}
	while (day >= mdays(LEAPYEAR(YEAR0 + timep->tm_year), timep->tm_mon)) {
		day -= mdays(LEAPYEAR(YEAR0 + timep->tm_year), timep->tm_mon);
		if (++(timep->tm_mon) == 12) {
			timep->tm_mon = 0;
			timep->tm_year++;
		}
	}
	timep->tm_mday = day + 1;
	if (timep->tm_year > MAXYEAR || timep->tm_year < -MAXYEAR)
		return (time_t)-1;

	/* days_from_civil, with the year starting on March 1 */
	y = (long) timep->tm_year + YEAR0 - (timep->tm_mon < 2);
	era = (y >= 0 ? y : y - 399) / 400;
	yoe = (unsigned long) (y - era * 400);			/* [0, 399] */
	mp = timep->tm_mon < 2 ? timep->tm_mon + 10 : timep->tm_mon - 2;
	doe = yoe * 365 + yoe / 4 - yoe / 100
		+ (153 * mp + 2) / 5 + timep->tm_mday - 1;	/* [0, 146096] */
	day = era * 146097 + (long) doe - 719468;	/* days since 1970 */

	tm_year = timep->tm_year + YEAR0;
	yday = month = 0;
	while (month < timep->tm_mon) {
		yday += mdays(LEAPYEAR(tm_year), month);
		month++;
	}
	yday += (timep->tm_mday - 1);
	timep->tm_yday = yday;
	timep->tm_wday = (int) ((day % 7 + 11) % 7);	/* day 0 was thursday */

	seconds = (time_t) day * SECS_DAY
		+ ((timep->tm_hour * 60L) + timep->tm_min) * 60L + timep->tm_sec;

	/* Now adjust according to timezone and daylight saving time */
	seconds += c->tz_timezone;

	if (timep->tm_isdst < 0)
		dst = dstget(timep, c, 0);
	else if (timep->tm_isdst)
		dst = c->tz_dst_off;
	else dst = 0;
	seconds -= dst;

	return seconds;
}

/* localtime() for the zone in c, into the caller's struct tm.
 * We must be careful, since an int can't represent all the seconds in a day.
 * Hence the adjustment of minutes when adding timezone and dst information.
 * This assumes that both must be expressable in multiples of a minute.
 * Furthermore, it is assumed that both fit into an integer when expressed as
 * minutes (this is about 22 days, so this should not cause any problems).
 */
struct tm *
_tm_local(const time_t *timer, register struct tm *timep, struct _tzctx *c)
{
	unsigned dst;

	if (!_tm_gmtime(timer, timep))		/* tm->tm_isdst == 0 */
		return NULL;
	timep->tm_min -= c->tz_timezone / 60;
	timep->tm_sec -= c->tz_timezone % 60;
	_tm_mktime(timep, c);

	dst = dstget(timep, c, 1);
	if (dst) {
		timep->tm_min += dst / 60;
		timep->tm_sec += dst % 60;
		_tm_mktime(timep, c);
	}
	return timep;
}
