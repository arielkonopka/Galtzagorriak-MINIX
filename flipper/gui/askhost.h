/* askhost - the rules of updask -b, the question about a new Bluetooth host
 * (#733): which keys are a yes, and when it may buzz.  Pure C, no I/O;
 * tests/hostask tests it on the PC.
 */
#ifndef ASKHOST_H
#define ASKHOST_H

#include <stdio.h>
#include <string.h>
#include "gui.h"

/* The question comes over the locked screen too, and one press in a pocket
 * must not let a host in: Right, then OK, with no other key between. */
#define AH_KEYS		(KEY_RIGHT | KEY_OK | KEY_BACK)	/* as clicks */
#define AH_HINT0	"Right, then OK:allow Back:refuse"
#define AH_HINT1	"Now OK:allow  Back:refuse"

/* Key k (0: none) at *step (0 at the start, 1 after Right): 1 allowed, -1
 * refused, 0 not yet. */
static int ah_key(int *step, int k)
{
	if (k == KEY_BACK) return -1;
	if (k == KEY_OK && *step) return 1;
	if (k != 0) *step = k == KEY_RIGHT;
	return 0;
}

/* A settings file's "Key: value" lines (t) at the day's minute min: the
 * AH_* bits that hold the vibration back.  st: the bits of the file before
 * it, which this one's lines change. */
#define AH_NOVIBRO	1
#define AH_DND		2

static int ah_quiet(const char *t, int min, int st)
{
	int a, b, c, d;

	for (; t != 0; t = strchr(t, '\n')) {
		if (*t == '\n') t++;
		if (strncmp(t, "Vibro:", 6) == 0) {
			for (t += 6; *t == ' ' || *t == '\t'; t++) ;
			if (strncmp(t, "no", 2) == 0 || strncmp(t, "off", 3) == 0)
				st |= AH_NOVIBRO;
			else st &= ~AH_NOVIBRO;
		} else if (strncmp(t, "Dnd:", 4) == 0) {
			st &= ~AH_DND;
			if (sscanf(t + 4, "%d:%d-%d:%d", &a, &b, &c, &d) != 4)
				continue;		/* off */
			a = a * 60 + b;
			c = c * 60 + d;
			if (a < c ? min >= a && min < c
				  : a > c && (min >= a || min < c)) st |= AH_DND;
		}
	}
	return st;
}

#endif
