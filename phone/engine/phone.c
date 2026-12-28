/* SPDX-License-Identifier: GPL-3.0-or-later
 * phone - see phone.h.  The environment names the folders: LOTI_DATA holds the
 * game's data files and the colour pictures, LOTI_HOME the saved game.
 */
#define PHONE_ITSELF
#include <errno.h>
#include <signal.h>
#include "phone.h"
#include "loti.h"
#include "piece.h"

#define SCENES	10
int main_title(void), main_walk(void), main_fight(void), main_talk(void),
	main_bag(void), main_tale(void), main_bar(void), main_room(void),
	main_janusz(void), main_map(void), main_pin(void);
static const struct {
	const char *name;
	int (*run)(void);
} scene[SCENES + 1] = {
	{ "loti", main_title }, { "lotiwalk", main_walk },
	{ "lotifight", main_fight }, { "lotitalk", main_talk },
	{ "lotibag", main_bag }, { "lotitale", main_tale },
	{ "lotibar", main_bar }, { "lotiroom", main_room },
	{ "lotijanusz", main_janusz }, { "lotimap", main_map },
	{ "lotipin", main_pin },
};

/* The pieces are compiled in: the phone cannot run the card's Thumb code. */
extern int (*const native[])(PieceEnv *);
int piece_run(const Piece *g, PieceEnv *e) { return native[g->n](e); }

static int title;			/* the title screen is running */
static int lcd = -1, keys = -1, keys_nb = -1;
static unsigned char colour[GUI_H][GUI_W], coloured[GUI_H][GUI_W];

/*---- colours ---------------------------------------------------------------*/
void ph_pixel(int x, int y)
{
	if ((unsigned) x < GUI_W && (unsigned) y < GUI_H) coloured[y][x] = 0;
}

void ph_clear(void)
{
	memset(coloured, 0, sizeof coloured);
}

static const char *folder(const char *var)
{
	const char *d = getenv(var);

	return d ? d : ".";
}

/* One record of a file of colour pictures (tools/mkcolour.py). */
static int picture(const char *file, int n, unsigned char *to, int size)
{
	char p[512];
	int fd, ok;

	snprintf(p, sizeof p, "%s/%s", folder("LOTI_DATA"), file);
	if ((fd = open(p, O_RDONLY)) < 0) return 0;
	ok = lseek(fd, (off_t) n * size, SEEK_SET) >= 0 && read(fd, to, (size_t) size) == size;
	close(fd);
	return ok;
}

static void paint(int x, int y, int c)
{
	if ((unsigned) x >= GUI_W || (unsigned) y >= GUI_H) return;
	colour[y][x] = (unsigned char) c;
	coloured[y][x] = 1;
}

void ph_tile(int n, int x, int y)
{
	unsigned char b[256];
	int i;

	if (!picture("ctiles", n, b, sizeof b)) return;
	for (i = 0; i < 256; i++) paint(x + i % 16, y + i / 16, b[i]);
}

/* A sprite record: 256 colours, 0xFF where the ground shows through. */
void ph_sprite(int n, int x, int y, int k, int flip)
{
	unsigned char b[256];
	int i, j, c;

	if (!picture("csprites", n, b, sizeof b)) return;
	for (j = 0; j < 16 * k; j++)
		for (i = 0; i < 16 * k; i++) {
			c = b[j / k * 16 + (flip ? 15 - i / k : i / k)];
			if (c != 0xFF) paint(x + i, y + j, c);
		}
}

/*---- the screen ------------------------------------------------------------*/
static void send(const unsigned char *fb)
{
	static unsigned char out[6 + GUI_W * GUI_H];
	int x, y, n, done;

	out[0] = 'L'; out[1] = 'F';
	out[2] = (unsigned char) L.s.hp; out[3] = (unsigned char) L.s.hpmax;
	out[4] = (unsigned char) L.s.mp; out[5] = (unsigned char) L.s.mpmax;
	for (y = 0; y < GUI_H; y++)
		for (x = 0; x < GUI_W; x++)
			out[6 + y * GUI_W + x] = coloured[y][x] ? colour[y][x] :
				(fb[(y >> 3) * GUI_W + x] >> (y & 7) & 1) ? 0x00 : 0x0F;
	for (done = 0; done < (int) sizeof out; done += n)
		if ((n = (int) write(1, out + done, sizeof out - (size_t) done)) <= 0) {
			if (n < 0 && errno == EINTR) { n = 0; continue; }
			return;
		}
}

/*---- files and buttons -----------------------------------------------------*/
/* The Flipper's paths, in the phone's folders. */
static const char *here(const char *name, char *to, size_t size)
{
	if (!strncmp(name, "/home/flipper/.loti", 19))
		snprintf(to, size, "%s%s", folder("LOTI_HOME"), name + 19);
	else if (!strncmp(name, "/usr/share/loti", 15))
		snprintf(to, size, "%s%s", folder("LOTI_DATA"), name + 15);
	else
		return name;
	return to;
}

int ph_open(const char *name, int flags, int mode)
{
	char p[512];

	if (!strcmp(name, "/dev/lcd")) return lcd = open("/dev/null", O_WRONLY);
	if (!strcmp(name, "/dev/buttons")) {
		if (flags & O_NONBLOCK) return keys_nb = dup(0);
		return keys = dup(0);
	}
	if (!strncmp(name, "/dev/", 5)) return -1;
	return open(here(name, p, sizeof p), flags, mode);
}

/* The app is gone: keep the game, as Back does. */
static void gone(void)
{
	char p[512];

	keys = keys_nb = -1;
	if (!title) loti_quit();
	(void) unlink(here(loti_home("lock"), p, sizeof p));
	exit(0);
}

static unsigned char up;		/* a finger's button that has to come up again */

static long clock_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long) t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* A button for the finger is due in so many ms: -1 there is none. */
static int finger(void)
{
	return up ? 0 : touch_due(clock_ms());
}

static int waiting(int fd, int ms)
{
	struct pollfd p;

	p.fd = fd; p.events = POLLIN; p.revents = 0;
	return poll(&p, 1, ms) > 0;
}

/* An event: of a button, or one that stands for the finger, or an empty one
 * (0, 0), after which the game looks again. */
int ph_read(int fd, void *to, unsigned n)
{
	unsigned char *ev = to;
	int got, ms;

	if (fd < 0 || (fd != keys && fd != keys_nb) || n < 2) return (int) read(fd, to, n);
	for (;;) {
		if (up) {
			ev[0] = up; ev[1] = up = 0;
			return 2;
		}
		ms = finger();
		if (fd == keys_nb && ms != 0 && !waiting(fd, 0)) return -1;
		if (ms >= 0 && !waiting(fd, ms)) {
			ev[0] = up = (unsigned char) touch_key(clock_ms());
			ev[1] = up != 0;
			return 2;
		}
		if ((got = (int) read(fd, ev, 2)) == 0) gone();
		if (got != 2) return got;
		if (!(ev[0] & 0x80)) {
			if (ev[1]) touch_drop();
			return 2;
		}
		touch_at(ev[0] & 0x7F, ev[1], clock_ms());
		if (finger() < 0 && waiting(fd, 0)) continue;	/* it meant nothing */
		ev[0] = ev[1] = 0;
		return 2;
	}
}

/* A pipe whose writer is gone says only POLLHUP: the game must read it too,
 * to see the end.  The buttons are ready too when one for the finger is due. */
int ph_poll(struct pollfd *p, int n, int ms)
{
	int i, r, due = n > 0 && p[0].fd == keys ? finger() : -1;

	if (due >= 0 && ms >= 0 && due > ms) due = -1;
	r = poll(p, (nfds_t) n, due >= 0 ? due : ms);
	if (r == 0 && due >= 0) {
		p[0].revents = POLLIN;
		return 1;
	}
	for (i = 0; i < n; i++)
		if (p[i].revents & POLLHUP) p[i].revents |= POLLIN;
	return r;
}

int ph_write(int fd, const void *from, unsigned n)
{
	if (fd < 0 || fd != lcd) return (int) write(fd, from, n);
	send(from);
	return (int) n;
}

int ph_rename(const char *from, const char *to)
{
	char a[512], b[512];

	return rename(here(from, a, sizeof a), here(to, b, sizeof b));
}

int ph_unlink(const char *name)
{
	char p[512];

	return unlink(here(name, p, sizeof p));
}

int ph_mkdir(const char *name, int mode)
{
	char p[512];

	return mkdir(here(name, p, sizeof p), (mode_t) mode);
}

long ph_times(struct tms *t)
{
	struct timespec now;

	(void) t;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long) now.tv_sec * 60 + now.tv_nsec / (1000000000L / 60);
}

int ph_exec(const char *name)
{
	const char *base = strrchr(name, '/');

	return execl("/proc/self/exe", base ? base + 1 : name, (char *) 0);
}

int main(int argc, char **argv)
{
	const char *name = argc > 0 ? strrchr(argv[0], '/') : 0;
	int i;

	signal(SIGPIPE, SIG_IGN);	/* the app gone: the save still happens */
	name = name ? name + 1 : argc > 0 ? argv[0] : "";
	for (i = 1; i <= SCENES; i++)
		if (!strcmp(name, scene[i].name)) return scene[i].run();
	title = 1;
	return scene[0].run();
}
