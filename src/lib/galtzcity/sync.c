/* SPDX-License-Identifier: GPL-3.0-or-later
 * sync - see sync.h.  The bundle comes from outside: every length is bounded,
 * nothing of it is used before the CRC and the state have been checked.
 */
#include <sys/types.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "citycore.h"
#include "sync.h"

#define CS_PATH		96
#define CS_BUF		256

static const char *const cs_name[CS_FILES] = { "graph", "pins", "rats", "state" };
/* A graph has two bytes a place, the pins sixteen; the rest is small. */
static const uint32_t cs_most[CS_FILES] = { 0x20000UL, 0x100000UL, 4096, 8192 };

static const char *path(char *to, const char *dir, const char *name, const char *ext)
{
	sprintf(to, "%.60s/%s%s", dir, name, ext);
	return to;
}

static uint32_t crc(uint32_t c, const unsigned char *b, int n)
{
	int k;

	c = ~c;
	while (n-- > 0) {
		c ^= *b++;
		for (k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320UL & (0 - (c & 1)));
	}
	return ~c;
}

static uint32_t get32(const unsigned char *b)
{
	return (uint32_t) b[0] | (uint32_t) b[1] << 8 | (uint32_t) b[2] << 16 |
	       (uint32_t) b[3] << 24;
}

static void put32(unsigned char *b, uint32_t v)
{
	b[0] = (unsigned char) v; b[1] = (unsigned char) (v >> 8);
	b[2] = (unsigned char) (v >> 16); b[3] = (unsigned char) (v >> 24);
}

static int take(int fd, unsigned char *b, int n, uint32_t *sum)
{
	int got, all = 0;

	while (all < n) {
		if ((got = (int) read(fd, b + all, (size_t) (n - all))) <= 0) return 0;
		all += got;
	}
	if (sum != 0) *sum = crc(*sum, b, n);
	return 1;
}

static int give(int fd, const unsigned char *b, int n, uint32_t *sum)
{
	if (sum != 0) *sum = crc(*sum, b, n);
	return write(fd, b, (size_t) n) == n;
}

/* Copy n bytes from in to out (-1: nowhere). */
static int pass(int in, int out, uint32_t n, uint32_t *sum)
{
	unsigned char b[CS_BUF];
	int k;

	while (n > 0) {
		k = n > CS_BUF ? CS_BUF : (int) n;
		if (!take(in, b, k, sum)) return 0;
		if (out >= 0 && !give(out, b, k, 0)) return 0;
		n -= (uint32_t) k;
	}
	return 1;
}

static void forget(const char *dir)
{
	char p[CS_PATH];
	int i;

	for (i = 0; i < CS_FILES; i++) (void) unlink(path(p, dir, cs_name[i], ".new"));
}

static int unpack(int fd, const char *dir, uint16_t *game, uint32_t *base)
{
	unsigned char h[12];
	char p[CS_PATH];
	uint32_t sum = 0, n;
	int i, out, ok;

	if (!take(fd, h, 12, &sum) || memcmp(h, "GZX1", 4) != 0) return CS_BAD;
	*game = (uint16_t) (h[4] | h[5] << 8);
	*base = get32(h + 8);
	if (*game > CS_GAME) return CS_NEWER;
	if ((h[6] | h[7] << 8) != CS_FILES) return CS_BAD;
	for (i = 0; i < CS_FILES; i++) {
		if (!take(fd, h, 4, &sum) || (n = get32(h)) > cs_most[i]) return CS_BAD;
		if (n == 0) continue;
		out = open(path(p, dir, cs_name[i], ".new"), O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (out < 0) return CS_BAD;
		ok = pass(fd, out, n, &sum);
		if (close(out) < 0 || !ok) return CS_BAD;
	}
	if (!take(fd, h, 4, 0) || get32(h) != sum || read(fd, h, 1) != 0) return CS_BAD;
	return CS_READY;
}

int cs_check(const char *dir, uint32_t here, unsigned places)
{
	char p[CS_PATH];
	CcState s;
	uint16_t game;
	uint32_t base;
	int fd, r, ok;

	forget(dir);			/* what an earlier try may have left */
	if ((fd = open(path(p, dir, "inbox", ""), O_RDONLY)) < 0) return CS_NONE;
	r = unpack(fd, dir, &game, &base);
	close(fd);
	if (r == CS_READY) {
		/* a state the game would not load is no game */
		ok = (fd = open(path(p, dir, "state", ".new"), O_RDONLY)) >= 0 &&
		     cc_load(fd, &s) && s.place < places;
		if (fd >= 0) close(fd);
		if (!ok) r = CS_BAD;
		else if (s.sum == here) r = CS_DONE;
		else if (base != here) r = CS_CONFLICT;
	}
	if (r != CS_READY && r != CS_CONFLICT) forget(dir);
	return r;
}

int cs_apply(const char *dir)
{
	char from[CS_PATH], to[CS_PATH];
	int i, fd;

	if ((fd = open(path(from, dir, "state", ".new"), O_RDONLY)) < 0) return 0;
	close(fd);
	for (i = 0; i < CS_FILES; i++) {
		path(from, dir, cs_name[i], "");
		path(to, dir, cs_name[i], ".old");
		if (rename(from, to) < 0) (void) unlink(from);	/* none here */
		path(to, dir, cs_name[i], "");
		path(from, dir, cs_name[i], ".new");
		if ((fd = open(from, O_RDONLY)) < 0) continue;	/* none came */
		close(fd);
		if (rename(from, to) < 0) return 0;
	}
	(void) unlink(path(from, dir, "inbox", ""));
	(void) unlink(path(from, dir, "way", ""));	/* of the other game: it is worked out again */
	return 1;
}

void cs_drop(const char *dir)
{
	char from[CS_PATH], to[CS_PATH];

	forget(dir);
	if (rename(path(from, dir, "inbox", ""), path(to, dir, "inbox", ".old")) < 0)
		(void) unlink(from);
}

int cs_pack(const char *dir, uint32_t base, unsigned game)
{
	unsigned char h[12];
	char p[CS_PATH], to[CS_PATH];
	uint32_t sum = 0;
	off_t n;
	int out, in, i, ok;

	if ((out = open(path(p, dir, "inbox", ".part"), O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
		return 0;
	memcpy(h, "GZX1", 4);
	h[4] = (unsigned char) game; h[5] = (unsigned char) (game >> 8);
	h[6] = CS_FILES; h[7] = 0;
	put32(h + 8, base);
	ok = give(out, h, 12, &sum);
	for (i = 0; i < CS_FILES && ok; i++) {
		in = open(path(to, dir, cs_name[i], ""), O_RDONLY);
		n = in < 0 ? 0 : lseek(in, (off_t) 0, SEEK_END);
		ok = n >= 0 && (uint32_t) n <= cs_most[i];
		put32(h, (uint32_t) n);
		ok = ok && give(out, h, 4, &sum);
		if (ok && n > 0) {
			unsigned char b[CS_BUF];
			int k;

			ok = lseek(in, (off_t) 0, SEEK_SET) == 0;
			while (ok && n > 0) {
				k = n > CS_BUF ? CS_BUF : (int) n;
				ok = take(in, b, k, 0) && give(out, b, k, &sum);
				n -= k;
			}
		}
		if (in >= 0) close(in);
	}
	put32(h, sum);
	ok = ok && give(out, h, 4, 0);
	if (close(out) < 0) ok = 0;
	if (ok) ok = rename(p, path(to, dir, "inbox", "")) == 0;
	if (!ok) (void) unlink(p);
	return ok;
}
