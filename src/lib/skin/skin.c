#include <stdio.h>
#include <string.h>
#include "skin.h"

static const char wdn[] = "SUNMONTUEWEDTHUFRISAT";
static const char mnn[] = "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";

static int num(const char **p, int *v)
{
	int n = 0, any = 0;

	while (**p == ' ' || **p == '\t') (*p)++;
	while (**p >= '0' && **p <= '9') {
		if (n < 1000) n = n * 10 + (**p - '0');
		(*p)++;
		any = 1;
	}
	/* The screen is 128 x 64: a larger number is off it anyway, and a
	 * "fill 0 0 9999 9999" kept the window server drawing for many
	 * seconds at every redraw (security review 2026-12-28). */
	*v = n > 255 ? 255 : n;
	return any;
}

static void two(char *b, int v)
{
	b[0] = (char) ('0' + v / 10 % 10);
	b[1] = (char) ('0' + v % 10);
}

/* STR with its % codes expanded into out[max]. */
static void expand(const char *s, const struct skin_data *d, char *out, int max)
{
	int n = 0, i;
	char t[8];
	const char *a;

	for (; *s != 0 && *s != '\n' && *s != '\r' && n < max - 1; s++) {
		if (*s != '%' || s[1] == 0) { out[n++] = *s; continue; }
		a = NULL;
		switch (*++s) {
		case 'H': two(t, d->hour); t[2] = 0; a = t; break;
		case 'M': two(t, d->min); t[2] = 0; a = t; break;
		case 'd': two(t, d->mday); t[2] = 0; a = t; break;
		case 'm': two(t, d->mon + 1); t[2] = 0; a = t; break;
		case 'y':
			two(t, d->year / 100); two(t + 2, d->year); t[4] = 0;
			a = t;
			break;
		case 'a':
			memcpy(t, wdn + 3 * (d->wday % 7), 3); t[3] = 0; a = t;
			break;
		case 'b':
			memcpy(t, mnn + 3 * (d->mon % 12), 3); t[3] = 0; a = t;
			break;
		case '1': a = d->l1; break;
		case '2': a = d->l2; break;
		case 'h': a = d->hol; break;
		default: out[n++] = *s; break;
		}
		for (i = 0; a != NULL && a[i] != 0 && n < max - 1; i++)
			out[n++] = a[i];
	}
	out[n] = 0;
}

static void draw_days(int x, int y, const struct skin_data *d,
		      const struct skin_ops *o)
{
	char c[3];
	int i;

	for (i = 0; i < 7; i++) {
		c[0] = wdn[3 * i];
		c[1] = wdn[3 * i + 1];
		c[2] = 0;
		if (i == d->wday % 7) {
			o->fill(x + 10 * i - 1, y - 1, x + 10 * i + 8, y + 6, 1);
			o->text(x + 10 * i, y, c, 1);
		} else
			o->text(x + 10 * i, y, c, 0);
	}
}

int skin_draw(const char *path, const struct skin_data *d,
	      const struct skin_ops *o)
{
	char line[96], buf[40], *e;
	const char *p;
	FILE *f;
	int n = 0, total = 0, a, b, c, e1, x, inv;

	if ((f = fopen(path, "r")) == NULL) return -1;
	while (total < SKIN_MAX && fgets(line, sizeof line, f) != NULL) {
		total += (int) strlen(line);
		if ((e = strchr(line, '\n')) == NULL && !feof(f)) {
			while ((a = getc(f)) != EOF && a != '\n') total++;
			continue;	/* too long a line: skipped */
		}
		p = line;
		while (*p == ' ' || *p == '\t') p++;
		if (*p == 0 || *p == '#' || *p == '\n' || *p == '\r') continue;
		if (strncmp(p, "time ", 5) == 0) {
			p += 5;
			if (!num(&p, &a) || !num(&p, &b)) continue;
			two(buf, d->hour);
			buf[2] = ':';
			two(buf + 3, d->min);
			buf[5] = 0;
			o->seg(a, b, buf);
		} else if (strncmp(p, "text ", 5) == 0
			   || strncmp(p, "itext ", 6) == 0) {
			inv = p[0] == 'i';
			p += inv ? 6 : 5;
			while (*p == ' ') p++;
			if (*p == 'c') { x = -1; p++; }
			else if (num(&p, &a)) x = a;
			else continue;
			if (!num(&p, &b)) continue;
			if (*p == ' ') p++;
			expand(p, d, buf, sizeof buf);
			if (x < 0) x = (128 - 4 * (int) strlen(buf)) / 2;
			o->text(x, b, buf, inv);
		} else if (strncmp(p, "days ", 5) == 0) {
			p += 5;
			if (!num(&p, &a) || !num(&p, &b)) continue;
			draw_days(a, b, d, o);
		} else if (strncmp(p, "hline ", 6) == 0) {
			p += 6;
			if (!num(&p, &a) || !num(&p, &b) || !num(&p, &c)) continue;
			o->hline(a, b, c, 1);
		} else if (strncmp(p, "vline ", 6) == 0) {
			p += 6;
			if (!num(&p, &a) || !num(&p, &b) || !num(&p, &c)) continue;
			o->vline(a, b, c, 1);
		} else if (strncmp(p, "box ", 4) == 0
			   || strncmp(p, "fill ", 5) == 0) {
			inv = p[0] == 'f';
			p += inv ? 5 : 4;
			if (!num(&p, &a) || !num(&p, &b) || !num(&p, &c)
			    || !num(&p, &e1)) continue;
			if (inv) o->fill(a, b, c, e1, 1);
			else o->frame(a, b, c, e1);
		} else if (strncmp(p, "circle ", 7) == 0
			   || strncmp(p, "pie ", 4) == 0) {
			inv = p[0] == 'p';
			p += inv ? 4 : 7;
			if (!num(&p, &a) || !num(&p, &b) || !num(&p, &c)) continue;
			if (d->dots == 0 || c < 1 || c > 2) continue;
			if (inv) o->pie(a, b, d->pie[c - 1]);
			else o->circle(a, b, (d->dots - 1) >> (c - 1) & 1);
		} else
			continue;
		n++;
	}
	fclose(f);
	return n;
}
