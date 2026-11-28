/*
 * tmnames - the names of the days and the months (asctime, strftime)
 */
/* From misc.c 1.11 (91/04/22, ceriel).  Arrays of characters, not of
 * pointers: constants, so they stay in flash (the pointers were 76 B of
 * RAM in every program that uses the time).
 */

#include	<time.h>
#include	"loc_time.h"

const char _days[7][10] = {
			"Sunday", "Monday", "Tuesday", "Wednesday",
			"Thursday", "Friday", "Saturday"
		};

const char _months[12][10] = {
			"January", "February", "March",
			"April", "May", "June",
			"July", "August", "September",
			"October", "November", "December"
		};
