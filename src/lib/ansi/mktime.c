/*
 * mktime - convert local time into calendar time
 */
/* $Header: mktime.c,v 1.5 91/04/22 13:20:54 ceriel Exp $ */

#include	<time.h>
#include	"loc_time.h"

/* Galtzagorriak: the conversion is _tm_mktime() (tzcode.c, in the shared
 * libc), for the zone of this process.
 */
time_t
mktime(struct tm *timep)
{
	_tzset();			/* set timezone and dst info  */
	return _tm_mktime(timep, &_tz);
}
