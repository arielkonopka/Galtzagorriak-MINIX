/*
 * misc - the time zone of this process
 */
/* $Header: misc.c,v 1.11 91/04/22 13:20:45 ceriel Exp $ */

/* Galtzagorriak: the parser and the conversions that were here are in
 * tzcode.c, once in the shared libc.  What is left is the state, in the
 * programs that use the time: the zone (64 B) and POSIX's tzname[].
 */

#include	<time.h>
#include	<stdlib.h>
#include	"loc_time.h"

/* The names probably contain the wrong value, and we cannot obtain the
 * right value from the system. TZ is the only help.
 */
struct _tzctx _tz = {
	0,				/* GMT */
	60 * 60,
	TZ_NOHASH,
	{ 2 * 60 * 60, { 0, 0, 0 }, 'U' },
	{ 2 * 60 * 60, { 0, 0, 0 }, 'U' },
	0,
	{ "GMT", "GDT" }
};

char	*tzname[2] = { _tz.tz_name[0], _tz.tz_name[1] };

void
_tzset(void)
{
	_tm_tzset(&_tz, getenv("TZ"));
}
