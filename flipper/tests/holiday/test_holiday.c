#include <stdio.h>
#include <string.h>
#include "holiday.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)

static int on(const char *line, const char *cc, int y, int m, int d, const char *want)
{
	char n[40];
	int r = hol_match(line, cc, y, m, d, n, sizeof n);

	return want ? r && strcmp(n, want) == 0 : !r;
}

int main(void)
{
	int m, d;
	static const int ey[][3] = { {2024, 3, 31}, {2025, 4, 20}, {2026, 4, 5},
				     {2027, 3, 28}, {2038, 4, 25}, {2000, 4, 23} };
	unsigned i;
	char n[40];
	FILE *f;

	for (i = 0; i < sizeof ey / sizeof ey[0]; i++) {
		hol_easter(ey[i][0], &m, &d);
		CHECK(m == ey[i][1] && d == ey[i][2], "easter dates");
	}
	CHECK(on("PL 11-11 Niepodleglosc", "PL", 2026, 11, 11, "Niepodleglosc"), "fixed");
	CHECK(on("PL 11-11 Niepodleglosc", "DE", 2026, 11, 11, NULL), "other country");
	CHECK(on("* 12-03 Euskararen Eguna", "PL", 2026, 12, 3, "Euskararen Eguna"), "star");
	CHECK(on("PL 11-11 X", "PL", 2026, 11, 12, NULL), "other day");
	CHECK(on("PL E+1 Poniedzialek Wielkanocny", "PL", 2026, 4, 6, "Poniedzialek Wielkanocny"), "Easter Monday");
	CHECK(on("PL E+60 Boze Cialo", "PL", 2026, 6, 4, "Boze Cialo"), "Corpus Christi 2026");
	CHECK(on("PL E+60 Boze Cialo", "PL", 2024, 5, 30, "Boze Cialo"), "Corpus Christi 2024 (leap year)");
	CHECK(on("PL E-2 Wielki Piatek", "PL", 2026, 4, 3, "Wielki Piatek"), "Good Friday");
	CHECK(on("# PL 01-01 x", "PL", 2026, 1, 1, NULL), "comment");
	CHECK(on("", "PL", 2026, 1, 1, NULL), "empty");
	CHECK(on("PL 1-1 x", "PL", 2026, 1, 1, NULL), "malformed date is no match");
	CHECK(on("PLX 01-01 x", "PL", 2026, 1, 1, NULL), "country must match whole");
	hol_match("PL 01-01 A very long holiday name that never fits", "PL", 2026, 1, 1, n, 10);
	CHECK(strlen(n) == 9, "name is cut to the buffer");
	f = fopen("/tmp/holiday-test", "w");
	fputs("# test\nPL 05-03 Konstytucji\n* 05-03 Gwiazdka\nPL E+0 Wielkanoc\n", f);
	fclose(f);
	CHECK(hol_today("/tmp/holiday-test", "PL", 2026, 5, 3, n, sizeof n) && !strcmp(n, "Konstytucji"), "first line wins");
	CHECK(hol_today("/tmp/holiday-test", "DE", 2026, 5, 3, n, sizeof n) && !strcmp(n, "Gwiazdka"), "star for others");
	CHECK(hol_today("/tmp/holiday-test", "PL", 2026, 4, 5, n, sizeof n), "Easter from the file");
	CHECK(!hol_today("/tmp/holiday-test", "PL", 2026, 5, 4, n, sizeof n), "no holiday");
	CHECK(!hol_today("/tmp/no-such-file", "PL", 2026, 5, 3, n, sizeof n), "no file");
	remove("/tmp/holiday-test");
	if (fails == 0) puts("holiday: all ok");
	return fails != 0;
}
