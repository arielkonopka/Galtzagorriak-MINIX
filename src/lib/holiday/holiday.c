#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "holiday.h"

static int doy(int year, int mon, int day)
{
	static const short cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243,
				       273, 304, 334 };
	int leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;

	return cum[mon - 1] + day + (leap && mon > 2);
}

void hol_easter(int year, int *mon, int *day)
{
	int a = year % 19, b = year / 100, c = year % 100;
	int d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
	int h = (19 * a + b - d - g + 15) % 30;
	int i = c / 4, k = c % 4;
	int l = (32 + 2 * e + 2 * i - h - k) % 7;
	int m = (a + 11 * h + 22 * l) / 451;
	int t = h + l - 7 * m + 114;

	*mon = t / 31;
	*day = t % 31 + 1;
}

int hol_match(const char *line, const char *cc, int year, int mon, int day,
	      char *name, int max)
{
	const char *p = line, *q;
	size_t n;
	int m, d, off, em, ed;

	while (*p == ' ' || *p == '\t') p++;
	if (*p == '#' || *p == 0 || *p == '\n') return 0;
	for (q = p; *q > ' '; q++) ;
	n = (size_t) (q - p);
	if (!(n == 1 && *p == '*') && !(strlen(cc) == n && strncmp(p, cc, n) == 0))
		return 0;
	while (*q == ' ' || *q == '\t') q++;
	if (q[0] == 'E' && (q[1] == '+' || q[1] == '-')) {
		off = atoi(q + 1);
		hol_easter(year, &em, &ed);
		if (doy(year, mon, day) != doy(year, em, ed) + off) return 0;
		for (q++; *q > ' '; q++) ;
	} else {
		if (q[0] < '0' || q[0] > '9' || q[2] != '-') return 0;
		m = atoi(q);
		d = atoi(q + 3);
		if (m != mon || d != day) return 0;
		for (; *q > ' '; q++) ;
	}
	while (*q == ' ' || *q == '\t') q++;
	for (n = 0; *q && *q != '\n' && *q != '\r' && (int) n < max - 1; q++)
		name[n++] = *q;
	name[n] = 0;
	return n > 0;
}

int hol_today(const char *file, const char *cc, int year, int mon, int day,
	      char *out, int max)
{
	char line[96];
	FILE *f;
	int hit = 0;

	if ((f = fopen(file, "r")) == NULL) return 0;
	while (!hit && fgets(line, sizeof line, f) != NULL)
		hit = hol_match(line, cc, year, mon, day, out, max);
	fclose(f);
	return hit;
}
