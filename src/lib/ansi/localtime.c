/*
 * localtime - convert a calendar time into broken down time
 */
/* $Header: localtime.c,v 1.3 91/04/22 13:20:36 ceriel Exp $ */

#include	<time.h>
#include	"loc_time.h"

/* Galtzagorriak: the conversion is _tm_local() (tzcode.c, in the shared
 * libc); the result is in gmtime()'s struct tm.  NULL if the time is out
 * of gmtime()'s range.
 */
struct tm *
localtime(const time_t *timer)
{
	_tzset();
	return _tm_local(timer, &_br_time, &_tz);
}
