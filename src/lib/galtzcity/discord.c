/* SPDX-License-Identifier: GPL-3.0-or-later
 * discord - the Discordian calendar (discord.h).
 */
#include <string.h>
#include "discord.h"

static const char week[5][16] = { "Sweetmorn", "Boomtime", "Pungenday",
	"Prickle-Prickle", "Setting Orange" };
static const char season[5][14] = { "Chaos", "Discord", "Confusion",
	"Bureaucracy", "The Aftermath" };

void discord(int year, int yday, Discord *d)
{
	int leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);

	d->yold = (uint16_t) (year + 1166);
	if (leap && yday == 59) { d->season = d->day = d->week = 0; return; }
	if (leap && yday > 59) yday--;
	d->season = (uint8_t) (yday / 73);
	d->day = (uint8_t) (yday % 73 + 1);
	d->week = (uint8_t) (yday % 5);
}

const char *discord_week(int w)
{
	return week[(unsigned) w % 5];
}

static char *put(char *p, const char *s)
{
	while (*s) *p++ = *s++;
	return p;
}

static char *num(char *p, unsigned n)
{
	if (n >= 10) p = num(p, n / 10);
	*p++ = (char) ('0' + n % 10);
	return p;
}

int discord_text(const Discord *d, char *to)
{
	char *p = to;

	if (d->day == 0) p = put(p, "St. Tib's Day, ");
	else {
		p = put(put(p, week[d->week]), ", ");
		p = put(put(p, season[d->season]), " ");
		p = put(num(p, d->day), ", ");
	}
	p = put(num(p, d->yold), " YOLD");
	*p = 0;
	return (int) (p - to);
}
