/* SPDX-License-Identifier: GPL-3.0-or-later
 * tagwatch.c - see tagwatch.h (spec M.2, issue #507). */
#include <string.h>
#include "tagwatch.h"

static const struct flw_rule rule = FLW_DEFAULT;

void tw_init(struct tw *w)
{
	memset(w, 0, sizeof *w);
	flw_init(&w->f);
}

const char *tw_kind_name(int kind)
{
	return kind == TK_FINDER ? "Finder" : bs_kind_name(kind);
}

int tw_rotates(int kind)
{
	return kind == BS_K_FINDMY || kind == BS_K_FMDN;
}

int tw_beeps(int kind)
{
	return kind == TK_FINDER;
}

static int itag(const char *n)
{
	static const char want[] = "itag";
	int i;

	for (i = 0; i < 4; i++)
		if ((n[i] | 0x20) != want[i]) return 0;
	return n[4] == 0 || n[4] == ' ' || n[4] == '-' || n[4] == '_';
}

int tw_kind(const struct bs_dev *d)
{
	switch (d->kind) {
	case BS_K_FINDMY: case BS_K_TILE: case BS_K_SMARTTAG: case BS_K_FMDN:
		return d->kind;
	case BS_K_NONE:
		return itag(d->name) ? TK_FINDER : 0;
	}
	return 0;
}

static uint32_t fnv(const uint8_t *p, int n, uint32_t h)
{
	while (n-- > 0) h = (h ^ *p++) * 16777619UL;
	return h;
}

static struct tw_tag *find(struct tw *w, uint32_t id)
{
	int i;

	for (i = 0; i < w->n; i++)
		if (w->t[i].id == id) return &w->t[i];
	return 0;
}

/* A slot for a new tag: a free one, else the one heard longest ago that
 * is not flagged; 0 when all are flagged. */
static struct tw_tag *slot(struct tw *w)
{
	struct tw_tag *old = 0;
	int i;

	if (w->n < TW_N) return &w->t[w->n++];
	for (i = 0; i < w->n; i++)
		if (!tw_flagged(w, &w->t[i])
		    && (!old || w->t[i].last < old->last)) old = &w->t[i];
	return old;
}

int tw_fold(struct tw *w, const struct bs *s, unsigned long now)
{
	int i, kind, newly = 0;
	uint8_t b[8];
	uint32_t id;
	struct tw_tag *t;
	const struct bs_dev *d;

	for (i = 0; i < s->n; i++) {
		d = &s->d[i];
		if ((kind = tw_kind(d)) == 0) continue;
		if (tw_rotates(kind)) {
			if (d->rssi < TW_NEAR) continue;
			b[0] = (uint8_t) kind;
			b[1] = 0xA5;
			id = fnv(b, 2, 2166136261UL);
		} else {
			memcpy(b, d->addr, 6);
			b[6] = d->atype;
			id = fnv(b, 7, 2166136261UL);
		}
		if ((t = find(w, id)) == 0) {
			if ((t = slot(w)) == 0) continue;
			memset(t, 0, sizeof *t);
			t->id = id;
			t->first = now;
			t->rssi = d->rssi;
		} else if (t->last != now || d->rssi > t->rssi)
			t->rssi = d->rssi;	/* this burst's strongest */
		memcpy(t->addr, d->addr, 6);	/* the last address it used */
		t->atype = d->atype;
		t->kind = (uint8_t) kind;
		t->last = now;
		if (d->name[0] != 0) memcpy(t->name, d->name, BS_NAME);
		newly += flw_seen(&rule, &w->f, id, now);
	}
	return newly;
}

void tw_expire(struct tw *w, unsigned long now)
{
	int i = 0;

	flw_expire(&rule, &w->f, now);
	while (i < w->n) {
		if (now - w->t[i].last > 2 * rule.span) {
			w->t[i] = w->t[--w->n];
		} else i++;
	}
}

int tw_flagged(const struct tw *w, const struct tw_tag *t)
{
	return flw_is_flagged(&w->f, t->id);
}

int tw_order(const struct tw *w, uint8_t idx[TW_N])
{
	int i, j;
	uint8_t x;

	for (i = 0; i < w->n; i++) idx[i] = (uint8_t) i;
	for (i = 1; i < w->n; i++)
		for (j = i; j > 0; j--) {
			const struct tw_tag *a = &w->t[idx[j - 1]], *b = &w->t[idx[j]];
			int fa = tw_flagged(w, a), fb = tw_flagged(w, b);

			if (fa != fb ? fa : a->rssi >= b->rssi) break;
			x = idx[j]; idx[j] = idx[j - 1]; idx[j - 1] = x;
		}
	return w->n;
}
