/* SPDX-License-Identifier: GPL-3.0-or-later
 * The game's own programs on the PC (test_keys.c): gui.c, loti.c and the scenes
 * are compiled with this in front, so the card, the buttons and the clock are
 * the test's.
 */
#ifndef FAKEDEV_H
#define FAKEDEV_H
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern int fake_quests;		/* does the walk ask for new quests? */
#define LOTI_QUESTS	fake_quests

int fake_open(const char *name, int flags, int mode);
int fake_close(int fd);
int fake_read(int fd, void *to, unsigned n);
int fake_write(int fd, const void *from, unsigned n);
int fake_poll(struct pollfd *p, int n, int ms);
long fake_times(struct tms *t);
time_t fake_time(time_t *t);
int fake_unlink(const char *name);
int fake_exec(const char *name);
void fake_exit(int code);

#ifndef FAKEDEV_ITSELF
#undef CLK_TCK
#define CLK_TCK		60		/* as on the Flipper */
#define FAKE_OPEN(name, flags, mode, ...)	fake_open(name, flags, mode)
#define open(...)	FAKE_OPEN(__VA_ARGS__, 0, 0)
#define close		fake_close
#define read		fake_read
#define write		fake_write
#define unlink		fake_unlink
#define poll(p, n, ms)	fake_poll(p, n, ms)
#define times		fake_times
#define time(t)		fake_time(t)
#define mkdir(name, mode)	((void) 0)
#define sleep(s)	((void) fake_poll((struct pollfd *) 0, 0, 1000 * (s)))
#define execl(name, ...)	fake_exec(name)
#define exit		fake_exit
#endif
#endif
