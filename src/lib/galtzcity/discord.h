/* SPDX-License-Identifier: GPL-3.0-or-later
 * discord - the Discordian calendar, by which Loti's story is told.
 *
 * A year has five seasons of 73 days and a week has five days.  The leap day
 * is St. Tib's Day: it stands between the 59th and the 60th of Chaos and
 * belongs to no week.  The year (YOLD) is the common one plus 1166.
 */
#ifndef DISCORD_H
#define DISCORD_H

#include <stdint.h>

#define DISCORD_TEXT	48		/* room for the longest date */

typedef struct {
	uint16_t yold;
	uint8_t season;			/* 0..4 */
	uint8_t day;			/* 1..73; 0: St. Tib's Day */
	uint8_t week;			/* 0..4 */
} Discord;

/* year: the common one; yday: 0..365, as in struct tm. */
void discord(int year, int yday, Discord *d);
const char *discord_week(int week);	/* "Sweetmorn" ... */
/* "Boomtime, The Aftermath 65, 3192 YOLD" into to; its length. */
int discord_text(const Discord *d, char *to);

#endif
