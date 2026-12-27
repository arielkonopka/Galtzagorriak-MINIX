/* SPDX-License-Identifier: GPL-3.0-or-later
 * The bundle from the phone (src/lib/galtzcity/sync.c), on the host.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "citycore.h"
#include "sync.h"

#define PLACES	100
static char dir[] = "/tmp/synctestXXXXXX", p[128];

static const char *in(const char *name)
{
	sprintf(p, "%s/%s", dir, name);
	return p;
}

/* A save at this place; its sum. */
static uint32_t save(unsigned place, uint32_t seed)
{
	CcState s;
	int fd = open(in("state"), O_RDWR | O_CREAT | O_TRUNC, 0644);

	memset(&s, 0, sizeof s);
	s.magic = CC_MAGIC;
	s.seed = seed;
	s.place = (uint16_t) place;
	assert(fd >= 0 && cc_save(fd, &s));
	close(fd);
	return s.sum;
}

static unsigned place_here(void)
{
	CcState s;
	int fd = open(in("state"), O_RDONLY);

	assert(fd >= 0 && cc_load(fd, &s));
	close(fd);
	return s.place;
}

static void text(const char *name, const char *t)
{
	int fd = open(in(name), O_WRONLY | O_CREAT | O_TRUNC, 0644);

	assert(fd >= 0 && write(fd, t, strlen(t)) == (int) strlen(t));
	close(fd);
}

static int holds(const char *name, const char *t)
{
	char b[64];
	int fd = open(in(name), O_RDONLY), n;

	if (fd < 0) return 0;
	n = (int) read(fd, b, sizeof b - 1);
	close(fd);
	return n == (int) strlen(t) && memcmp(b, t, (size_t) n) == 0;
}

static void flip(long at)
{
	int fd = open(in("inbox"), O_RDWR);
	unsigned char c;

	assert(fd >= 0 && lseek(fd, (off_t) at, SEEK_SET) == at && read(fd, &c, 1) == 1);
	c ^= 1;
	assert(lseek(fd, (off_t) at, SEEK_SET) == at && write(fd, &c, 1) == 1);
	close(fd);
}

/* The phone's game: at place 7, made from a save with sum base. */
static void phone(uint32_t base, unsigned place, unsigned game)
{
	text("graph", "phone graph");
	text("rats", "phone rats");
	unlink(in("pins"));
	(void) save(place, 5);
	assert(cs_pack(dir, base, game));
}

static uint32_t flipper(void)
{
	text("graph", "flipper graph");
	text("pins", "flipper pins");
	unlink(in("rats"));
	return save(3, 9);
}

int main(void)
{
	uint32_t here;

	assert(mkdtemp(dir));
	assert(cs_check(dir, 0, PLACES) == CS_NONE);

	here = flipper();
	phone(here, 7, CS_GAME);
	assert(flipper() == here);

	assert(cs_check(dir, here, PLACES) == CS_READY);
	assert(cs_apply(dir));
	assert(place_here() == 7);
	assert(holds("graph", "phone graph") && holds("rats", "phone rats"));
	assert(holds("graph.old", "flipper graph") && holds("pins.old", "flipper pins"));
	assert(access(in("pins"), F_OK) < 0);	/* none came: none left */
	assert(cs_check(dir, here, PLACES) == CS_NONE);

	/* played here since: ask */
	phone(1234, 7, CS_GAME);
	here = flipper();
	assert(cs_check(dir, here, PLACES) == CS_CONFLICT);
	cs_drop(dir);
	assert(place_here() == 3 && access(in("state.new"), F_OK) < 0);
	assert(cs_check(dir, here, PLACES) == CS_NONE);

	/* a power cut after the state was renamed: the bundle is still there */
	phone(1234, 7, CS_GAME);		/* leaves its own state in place */
	{
		CcState s;
		int fd = open(in("state"), O_RDONLY);

		assert(fd >= 0 && cc_load(fd, &s));
		close(fd);
		assert(cs_check(dir, s.sum, PLACES) == CS_DONE);
	}

	phone(0, 7, CS_GAME + 1);
	assert(cs_check(dir, 0, PLACES) == CS_NEWER);
	assert(access(in("inbox"), F_OK) == 0);

	phone(0, 7, CS_GAME);
	flip(20);				/* a byte of the graph */
	assert(cs_check(dir, 0, PLACES) == CS_BAD);
	assert(access(in("graph.new"), F_OK) < 0 && !cs_apply(dir));

	phone(0, 7, CS_GAME);
	flip(12 + 2);				/* a length of 64 KB and more */
	assert(cs_check(dir, 0, PLACES) == CS_BAD);

	phone(0, 7, CS_GAME);
	assert(truncate(in("inbox"), 30) == 0);
	assert(cs_check(dir, 0, PLACES) == CS_BAD);

	phone(0, PLACES, CS_GAME);		/* a place the world has not */
	assert(cs_check(dir, 0, PLACES) == CS_BAD);

	printf("test_sync: all passed\n");
	sprintf(p, "rm -rf %s", dir);
	return system(p) != 0;
}
