/* SPDX-License-Identifier: GPL-3.0-or-later
 * phone - Galtzagorriak on the phone.  The game's own sources are compiled with
 * this in front: the screen and the buttons become the app's pipes, the
 * Flipper's paths become the app's folders, and a scene becomes the next one by
 * running this same program again (phone.c).
 *
 * To the app, on stdout, a frame: 'L' 'F', life, its most, magic, its most, 1 when
 * it should show the arrows (TOUCH_BOTH), then 128 x 64 colour codes (hue << 4 | light).
 * From the app, on stdin, the events of /dev/buttons: (key, down) pairs, (0x80 | x,
 * what | y) for a finger on the picture, and (0x40 | dx + 32, here << 7 | dy + 32) for
 * the stick (touch.h).
 */
#ifndef PHONE_H
#define PHONE_H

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
#include "touch.h"

/* The colour layer over the 1-bit screen. */
void ph_pixel(int x, int y);		/* drawn without a colour */
void ph_clear(void);
void ph_tile(int n, int x, int y);
void ph_sprite(int n, int x, int y, int k, int flip);

int ph_open(const char *name, int flags, int mode);
int ph_read(int fd, void *to, unsigned n);
int ph_write(int fd, const void *from, unsigned n);
int ph_rename(const char *from, const char *to);
int ph_unlink(const char *name);
int ph_mkdir(const char *name, int mode);
long ph_times(struct tms *t);
int ph_poll(struct pollfd *p, int n, int ms);
int ph_exec(const char *name);
int ph_alone(void);		/* the app is gone: nobody can read a message */

#ifndef PHONE_ITSELF
#undef CLK_TCK
#define CLK_TCK		60		/* as on the Flipper */
#define PH_OPEN(name, flags, mode, ...)	ph_open(name, flags, mode)
#define open(...)	PH_OPEN(__VA_ARGS__, 0, 0)
#define read		ph_read
#define write		ph_write
#define rename		ph_rename
#define unlink		ph_unlink
#define mkdir		ph_mkdir
#define times		ph_times
#define poll		ph_poll
#define execl(name, ...)	ph_exec(name)
#define GUI_PIXEL_HOOK(x, y)	ph_pixel(x, y)
#define GUI_CLEAR_HOOK()	ph_clear()
#define LOTI_ALONE		ph_alone()
#define LOTI_TOUCH(how)		ph_touch(how)
#define LOTI_TOUCH_FRESH()	ph_touch_fresh()
#define LOTI_TOUCH_WALKS()	ph_touch_walks()
#define LOTI_TOUCH_QUICK(on)	ph_touch_quick(on)
#define LOTI_TOUCH_ANSWER(text)	ph_touch_answer(text)
#define LOTI_TOUCH_ANSWERED(k)	do if (k) ph_touch(TOUCH_BEFORE); while (0)
#define LOTI_TOUCH_LIST(...)	do { \
		struct touch_list list_now = { __VA_ARGS__ }; \
		ph_touch_list(&list_now); \
	} while (0)
#define LOTI_TOUCH_HEADS(row)	ph_touch_heads(row)
#define LOTI_TOUCH_CARDS(sel)	ph_touch_cards(sel)
#define LOTI_TOUCH_STREET(...)	do { \
		struct touch_street at = { __VA_ARGS__ }; \
		ph_touch_street(&at); \
	} while (0)
#define LOTI_TILE_HOOK(n, x, y)	ph_tile(n, x, y)
#define LOTI_SPRITE_HOOK(n, x, y, k, flip)	ph_sprite(n, x, y, k, flip)
#endif
#endif
