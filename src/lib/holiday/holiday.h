/* Today's holiday from a text file (#493): the lock screen shows it in place of
 * the unlock hint.  One line per day:
 *	CC MM-DD Name		a fixed day (CC = country code of /etc/flipper/region, or *)
 *	CC E+N Name		N days after Easter Sunday (E-2: Good Friday)
 * "#" starts a comment.  Names are ASCII (the 4x6 font).  The first matching
 * line wins, so a country's lines go before the "*" ones. */
#ifndef HOLIDAY_H
#define HOLIDAY_H

/* Easter Sunday of the Gregorian year: month 3 or 4, day.  */
void hol_easter(int year, int *mon, int *day);

/* 1 and the name copied to name[max] when the line is for cc and the day. */
int hol_match(const char *line, const char *cc, int year, int mon, int day,
	      char *name, int max);

/* The first matching line of FILE: 1 and the name in out, else 0. */
int hol_today(const char *file, const char *cc, int year, int mon, int day,
	      char *out, int max);

#endif
