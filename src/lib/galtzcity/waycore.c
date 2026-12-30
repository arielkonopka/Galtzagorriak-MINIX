/* SPDX-License-Identifier: GPL-3.0-or-later
 * waycore - the way to a place (waycore.h).
 */
#include <sys/types.h>
#include <string.h>
#include <unistd.h>
#include "waycore.h"

#define FAR	255

static void put(uint8_t *next, unsigned n, int way)
{
	next[n / 2] = (uint8_t) (n & 1 ? (next[n / 2] & 0x0F) | way << 4 : (next[n / 2] & 0xF0) | way);
}

/* The world is read again and again, forth and back, until nothing gets nearer: there is
 * no room for all of it.  It takes 14 times or so. */
int way_find(int world, const CcWorld *w, unsigned goal, int papers, uint8_t *dist, uint8_t *next)
{
	static const uint8_t cost[CC_KINDS] = { 1, 1, 1, 2, 4, 4, 2 };	/* a street, a park, a station, a tunnel, a sewer, a roof */
	CcPlace p[WAY_BLOCK];
	int blocks = (w->places + WAY_BLOCK - 1) / WAY_BLOCK, b, i, k, d, n, far, turn, more = 1;

	if (goal >= w->places) return 0;
	memset(dist, FAR, w->places);
	memset(next, WAY_NONE | WAY_NONE << 4, w->places / 2 + 1);
	dist[goal] = 0;
	put(next, goal, WAY_HERE);
	for (turn = 0; more; turn++) for (more = b = 0; b < blocks; b++) {
		i = WAY_BLOCK * (turn & 1 ? blocks - 1 - b : b);
		n = w->places - i < WAY_BLOCK ? w->places - i : WAY_BLOCK;
		if (lseek(world, (off_t) (sizeof *w + (long) i * (long) sizeof p[0]), SEEK_SET) < 0 ||
		    read(world, (char *) p, (size_t) n * sizeof p[0]) != (int) (n * (int) sizeof p[0])) return 0;
		for (k = 0; k < n; k++) {
			const CcPlace *q = &p[turn & 1 ? n - 1 - k : k];
			unsigned at = (unsigned) (i + (turn & 1 ? n - 1 - k : k));

			for (d = CC_N; d <= CC_V; d++) {
				if (q->out[d] >= w->places || q->kind >= CC_KINDS || dist[q->out[d]] == FAR) continue;
				if (d == CC_E && q->look == CC_BORDER && !papers) continue;
				far = dist[q->out[d]] + cost[q->kind];
				if (far >= dist[at] || far >= FAR) continue;
				dist[at] = (uint8_t) far;
				put(next, at, d);
				more = 1;
			}
		}
	}
	return 1;
}

int way_write(int fd, const WayHead *head, const uint8_t *next)
{
	WayHead h = *head;
	int n = h.places / 2 + 1;

	memcpy(h.magic, "GZR0", 4);	/* half written it is no way at all */
	if (next && (lseek(fd, (off_t) 0, SEEK_SET) < 0 || write(fd, (const char *) &h, sizeof h) != (int) sizeof h ||
		     write(fd, (const char *) next, (size_t) n) != n)) return 0;
	h.magic[3] = '2';
	return lseek(fd, (off_t) 0, SEEK_SET) >= 0 && write(fd, (const char *) &h, sizeof h) == (int) sizeof h;
}

int way_head(int fd, const CcWorld *w, WayHead *h)
{
	return lseek(fd, (off_t) 0, SEEK_SET) >= 0 && read(fd, (char *) h, sizeof *h) == (int) sizeof *h &&
	       memcmp(h->magic, "GZR2", 4) == 0 && h->places == w->places &&
	       (h->goal == CC_NONE || lseek(fd, (off_t) 0, SEEK_END) >= (off_t) (sizeof *h + w->places / 2 + 1));
}

int way_read(int fd, unsigned n)
{
	uint8_t b;

	if (lseek(fd, (off_t) (sizeof(WayHead) + n / 2), SEEK_SET) < 0 || read(fd, (char *) &b, 1) != 1) return WAY_NONE;
	b = n & 1 ? b >> 4 : b & 15;
	return b <= WAY_HERE ? b : WAY_NONE;
}
