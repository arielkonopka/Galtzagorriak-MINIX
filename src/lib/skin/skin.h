/* Clock skins for the lock screen / desk clock (#493 follow-up): the layout
 * of the clock window is a small text file on the card, one command a line,
 * drawn once a minute.  Nothing is kept in RAM between draws: the file is
 * read line by line into a 96 byte buffer on the stack.
 *
 *	time X Y		HH:MM in 16x24 segment digits (80 px wide)
 *	text X Y STR		STR in the 4x6 font; X may be c: centred on the screen
 *	itext X Y STR		the same, light on dark
 *	days X Y		SU MO TU WE TH FR SA, today inverted (68 px wide)
 *	hline X0 X1 Y, vline X Y0 Y1, box X0 Y0 X1 Y1, fill X0 Y0 X1 Y1
 *	circle X Y N		a 4 px circle: N 1 the alarms, 2 the reminders
 *	pie X Y N		a 5 px pie: the time left to the next alarm (1) or reminder (2)
 *	# ...			a comment
 * In STR: %H %M the hour and minute, %d the day, %m the month (two digits),
 * %y the year, %a the weekday (SUN), %b the month (DEC), %1 and %2 the
 * desk clock's two lines, %h today's holiday, %% a percent sign.  A circle
 * or pie is drawn only when "Lock dots" is on.  A command that is not
 * understood is skipped; a file past SKIN_MAX bytes is cut there. */
#ifndef SKIN_H
#define SKIN_H

#define SKIN_MAX	1024

struct skin_ops {			/* the screen: gui_*, or a test's */
	void (*hline)(int x0, int x1, int y, int on);
	void (*vline)(int x, int y0, int y1, int on);
	void (*fill)(int x0, int y0, int x1, int y1, int on);
	void (*frame)(int x0, int y0, int x1, int y1);
	int (*text)(int x, int y, const char *s, int inverse);
	int (*seg)(int x, int y, const char *s);
	void (*circle)(int x, int y, int fill);
	void (*pie)(int x, int y, int ch);
};

struct skin_data {			/* what the skin shows */
	int hour, min, wday, mday, mon, year;	/* wday 0 = Sunday, mon 0..11 */
	int dots;			/* 0: none; else 1 + bits (1 alarms, 2 reminders armed) */
	char pie[2];			/* the pie letters of alarm and reminder */
	const char *l1, *l2, *hol;	/* the clock's lines, today's holiday */
};

/* Draw the skin file; the number of commands drawn, or -1 without the file. */
int skin_draw(const char *path, const struct skin_data *d,
	      const struct skin_ops *o);

#endif
