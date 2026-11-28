/*
 * loc_time.h - some local definitions
 */
/* $Header: loc_time.h,v 1.1 91/04/22 13:19:51 ceriel Exp $ */

#define	YEAR0		1900			/* the first year */
#define	EPOCH_YR	1970		/* EPOCH = Jan 1 1970 00:00:00 */
#define	SECS_DAY	(24L * 60L * 60L)
#define	LEAPYEAR(year)	(!((year) % 4) && (((year) % 100) || !((year) % 400)))
#define	YEARSIZE(year)	(LEAPYEAR(year) ? 366 : 365)
#define	FIRSTSUNDAY(timp)	(((timp)->tm_yday - (timp)->tm_wday + 420) % 7)
#define	FIRSTDAYOF(timp)	(((timp)->tm_wday - (timp)->tm_yday + 420) % 7)
#define	TIME_MAX	ULONG_MAX
#define	ABB_LEN		3
#define	TZ_LEN		10

/* The names of the days and months: constants (flash), in tmnames.c. */
extern const char _days[7][10];
extern const char _months[12][10];

/* Galtzagorriak: the time code itself (tzcode.c) is in the shared libc and
 * has no variables.  What a process knows about its zone is in one struct
 * _tzctx, which is in the program (misc.c), as is the struct tm that
 * gmtime() and localtime() return (gmtime.c): only the programs that use
 * the time carry them, 108 B with tzname[] instead of 562 B.
 */
struct _dsttype {
	long ds_sec;		/* usually 02:00:00 */
	short ds_date[3];	/* months, weeks, days */
	char ds_type;		/* Unknown, Julian, Zero-based or M */
};

struct _tzctx {
	long tz_timezone;	/* seconds west of Greenwich */
	long tz_dst_off;	/* what daylight saving adds, seconds */
	unsigned long tz_hash;	/* FNV-1a of the TZ value last parsed */
	struct _dsttype tz_start, tz_end;
	int tz_daylight;
	char tz_name[2][TZ_LEN + 1];	/* normal time, daylight saving */
};
#define	TZ_NOHASH	2166136261UL	/* the hash of "": nothing parsed */

extern struct _tzctx _tz;	/* misc.c */
extern struct tm _br_time;	/* gmtime.c */

void _tzset(void);		/* misc.c: _tm_tzset(&_tz, getenv("TZ")) */

/* tzcode.c (shared, no state) */
void _tm_tzset(struct _tzctx *c, const char *tz);
struct tm *_tm_gmtime(const time_t *timer, struct tm *timep);
struct tm *_tm_local(const time_t *timer, struct tm *timep, struct _tzctx *c);
time_t _tm_mktime(struct tm *timep, struct _tzctx *c);
