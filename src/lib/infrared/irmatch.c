/* SPDX-License-Identifier: GPL-3.0-or-later
 * irmatch - see irmatch.h (issue #484). */
#include <stdlib.h>
#include <string.h>
#include "irmatch.h"

int irm_idx_parse(char *line, struct irm_idx *x)
{
	char *e, *tab;

	if ((e = strchr(line, '\n')) != NULL) *e = 0;
	x->n = strtoul(line, &e, 10);
	if (e == line || *e != ' ') return -1;
	x->path = e + 1;
	if ((tab = strchr(x->path, '\t')) == NULL || tab == x->path) return -1;
	*tab = 0;
	x->groups = tab + 1;
	return 0;
}

int irm_idx_has(const char *g, const InfraredMessage *m)
{
	const char *pn = infrared_get_protocol_name(m->protocol), *p;
	size_t pl = strlen(pn);
	char *e;

	while (g && *g) {
		if (!strncmp(g, pn, pl) && g[pl] == ':'
		    && strtoul(g + pl + 1, &e, 16) == m->address && *e == '=') {
			for (p = e + 1;; p = e + 1) {
				unsigned long c = strtoul(p, &e, 16);

				if (e == p) break;
				if (c == m->command) return 1;
				if (*e != ',') break;
			}
		}
		g = strchr(g, ';');
		if (g) g++;
	}
	return 0;
}

int irm_idx_all(const char *groups, const InfraredMessage *lm, int nl)
{
	int i;

	for (i = 0; i < nl; i++)
		if (!irm_idx_has(groups, &lm[i])) return 0;
	return nl > 0;
}

static uint32_t hash(const char *s)
{
	uint32_t h = 5381;

	while (*s) h = h * 33 + (unsigned char) *s++;
	return h;
}

int irm_best_run(FILE *fp, const InfraredMessage *lm, int nl, uint32_t *buf,
	size_t cap, uint32_t *hs, struct irm_run *best)
{
	struct irf f;
	struct irf_sig s;
	unsigned long ord = 0, first = 0;
	unsigned got = 0, nh = 0, k;
	int r, i, have = 0, proto = 0;
	uint32_t addr = 0, h;

	best->first = best->last = 0;
	best->score = 0;
	if (irf_open(&f, fp) < 0) return -1;
	s.data = buf;
	s.cap = cap;
	for (;; ord++) {
		if ((r = irf_next(&f, &s)) == 0) break;
		h = hash(s.name);
		for (k = 0; k < nh && hs[k] != h; k++) ;
		if (have && (k < nh || nh == IRM_RUNMAX
		    || (r > 0 && s.type == IRF_PARSED && proto != -1
		    && ((int) s.msg.protocol != proto || s.msg.address != addr)))) {
			/* this entry starts a new run: close the old one */
			for (i = k = 0; i < nl; i++) k += got >> i & 1;
			if ((int) k > best->score) {
				best->score = (int) k;
				best->first = first;
				best->last = ord - 1;
			}
			have = 0;
		}
		if (!have) { have = 1; first = ord; nh = 0; got = 0; proto = -1; }
		hs[nh++] = h;
		if (r > 0 && s.type == IRF_PARSED) {
			if (proto == -1) { proto = s.msg.protocol; addr = s.msg.address; }
			for (i = 0; i < nl; i++)
				if (s.msg.protocol == lm[i].protocol
				    && s.msg.address == lm[i].address
				    && s.msg.command == lm[i].command)
					got |= 1u << i;
		}
	}
	if (have) {
		for (i = k = 0; i < nl; i++) k += got >> i & 1;
		if ((int) k > best->score) {
			best->score = (int) k;
			best->first = first;
			best->last = ord - 1;
		}
	}
	return 0;
}

int irm_copy(FILE *src, FILE *dst, unsigned long first, unsigned long last,
	uint32_t *buf, size_t cap)
{
	struct irf f;
	struct irf_sig s;
	unsigned long ord = 0;
	int r, n = 0;

	if (irf_open(&f, src) < 0) return 0;
	s.data = buf;
	s.cap = cap;
	for (; (r = irf_next(&f, &s)) != 0; ord++) {
		if (ord < first) continue;
		if (ord > last) break;
		if (r > 0 && irf_write(dst, &s) == 0) n++;
	}
	return n;
}
