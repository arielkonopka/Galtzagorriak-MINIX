/*
 * gmtime - convert the calendar time into broken down time
 */
/* $Header: gmtime.c,v 1.4 91/04/22 13:20:27 ceriel Exp $ */

/* Galtzagorriak: the conversion is _tm_gmtime() (tzcode.c, in the shared
 * libc).  Here is the struct tm it fills, which localtime() uses too, as it
 * always did.
 */

#include	<time.h>
#include	"loc_time.h"

struct tm _br_time;

struct tm *
gmtime(const time_t *timer)
{
	return _tm_gmtime(timer, &_br_time);
}
