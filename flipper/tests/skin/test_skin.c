/* Host tests of the clock skin interpreter: a log of the drawing calls
 * stands in for the screen. */
#include <stdio.h>
#include <string.h>
#include "skin.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)

static char log_[8192];

static void add(const char *fmt, int a, int b, int c, int d, const char *s)
{
	char t[96];

	snprintf(t, sizeof t, fmt, a, b, c, d, s);
	strcat(log_, t);
	strcat(log_, "|");
}
static void t_hline(int x0, int x1, int y, int on) { add("h%d,%d,%d,%d%s", x0, x1, y, on, ""); }
static void t_vline(int x, int y0, int y1, int on) { add("v%d,%d,%d,%d%s", x, y0, y1, on, ""); }
static void t_fill(int x0, int y0, int x1, int y1, int on) { add("f%d,%d,%d,%d%s", x0, y0, x1, y1, on ? "" : "!"); }
static void t_frame(int x0, int y0, int x1, int y1) { add("b%d,%d,%d,%d%s", x0, y0, x1, y1, ""); }
static int t_text(int x, int y, const char *s, int inv) { add("t%d,%d,%d,%d:%s", x, y, inv, 0, s); return 0; }
static int t_seg(int x, int y, const char *s) { add("s%d,%d,%d,%d:%s", x, y, 0, 0, s); return 0; }
static void t_circle(int x, int y, int fill) { add("c%d,%d,%d,%d%s", x, y, fill, 0, ""); }
static void t_pie(int x, int y, int ch) { add("p%d,%d,%c,%d%s", x, y, ch, 0, ""); }

static const struct skin_ops ops = { t_hline, t_vline, t_fill, t_frame,
				     t_text, t_seg, t_circle, t_pie };

static int run(const char *skin, const struct skin_data *d)
{
	FILE *f = fopen("/tmp/skin-test", "w");
	int n;

	fputs(skin, f);
	fclose(f);
	log_[0] = 0;
	n = skin_draw("/tmp/skin-test", d, &ops);
	return n;
}

int main(void)
{
	struct skin_data d;
	int n;
	char big[2100];

	memset(&d, 0, sizeof d);
	d.hour = 7; d.min = 5; d.wday = 4; d.mday = 9; d.mon = 11; d.year = 2026;
	d.dots = 1 + 2; d.pie[0] = 'f'; d.pie[1] = '-';
	d.l1 = "Next Fri 07:00"; d.l2 = "Wake"; d.hol = "Euskararen Eguna";

	CHECK(skin_draw("/tmp/no-such-skin", &d, &ops) == -1, "no file");
	n = run("time 24 20\n", &d);
	CHECK(n == 1 && strcmp(log_, "s24,20,0,0:07:05|") == 0, "time");
	n = run("# c\n\n  text 8 47 %d.%m.%y %a %b %%\n", &d);
	CHECK(n == 1 && strcmp(log_, "t8,47,0,0:09.12.2026 THU DEC %|") == 0, "text codes");
	n = run("text c 10 %1\nitext 5 6 %2/%h\n", &d);
	CHECK(n == 2 && strcmp(log_, "t36,10,0,0:Next Fri 07:00|t5,6,1,0:Wake/Euskararen Eguna|") == 0,
	      "centred, inverse, lines");
	n = run("hline 1 2 3\nvline 4 5 6\nbox 1 2 3 4\nfill 5 6 7 8\n", &d);
	CHECK(n == 4 && strcmp(log_, "h1,2,3,1|v4,5,6,1|b1,2,3,4|f5,6,7,8|") == 0, "lines and boxes");
	n = run("fill 0 0 9999 123456\nhline 300 255 254\n", &d);
	CHECK(n == 2 && strcmp(log_, "f0,0,255,255|h255,255,254,1|") == 0,
	      "numbers past the screen are cut (no long fill)");
	n = run("days 29 11\n", &d);
	CHECK(n == 1 && strstr(log_, "f68,10,77,17|") != NULL && strstr(log_, "t69,11,1,0:TH|") != NULL
	      && strstr(log_, "t29,11,0,0:SU|") != NULL, "days: today inverted");
	n = run("circle 11 24 1\ncircle 11 34 2\npie 109 23 1\npie 109 33 2\n", &d);
	CHECK(n == 4 && strcmp(log_, "c11,24,0,0|c11,34,1,0|p109,23,f,0|p109,33,-,0|") == 0, "dots");
	d.dots = 1;
	run("circle 1 2 1\ncircle 3 4 2\n", &d);
	CHECK(strcmp(log_, "c1,2,0,0|c3,4,0,0|") == 0, "dots: none armed, outlines");
	d.dots = 0;
	n = run("circle 1 2 1\npie 3 4 1\ntime 1 1\n", &d);
	CHECK(n == 1, "Lock dots off: no circles or pies");
	n = run("bogus 1 2\ntime x\nbox 1 2\ntext\ntext 3\n", &d);
	CHECK(n == 0 && log_[0] == 0, "bad lines are skipped");
	n = run("time 1 2 \r\ntime 3 4\r\n", &d);
	CHECK(n == 2, "CRLF");
	memset(big, 'x', 2000);
	big[2000] = 0;
	strcat(big, "\ntime 1 1\n");
	n = run(big, &d);
	CHECK(n == 0, "a very long line is skipped without harm");
	{
		char b[3000] = "";
		int i;

		for (i = 0; i < 200; i++) strcat(b, "time 1 1\n");
		n = run(b, &d);
		CHECK(n > 0 && n <= SKIN_MAX / 9 + 1, "a file is cut at SKIN_MAX");
	}
	remove("/tmp/skin-test");
	if (fails == 0) puts("skin: all ok");
	return fails != 0;
}
