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

int main_title(void), main_walk(void), main_fight(void), main_talk(void),
	main_bag(void), main_tale(void), main_bar(void), main_room(void),
	main_janusz(void), main_map(void), main_pin(void),
	main_valutor(void), main_hall(void), main_local(void), main_gong(void),
	main_cab(void), main_lab(void), main_parl(void), main_sphinx(void), main_people(void), main_plan(void), main_haunt(void), main_booth(void), main_milk(void), main_mall(void), main_pub(void), main_quests(void), main_sign(void), main_arcade(void), main_snail(void);
static const struct {
	const char *name;
	int (*run)(void);
} scene[] = {
	{ "loti", main_title }, { "lotiwalk", main_walk },
	{ "lotifight", main_fight }, { "lotitalk", main_talk },
	{ "lotibag", main_bag }, { "lotitale", main_tale },
	{ "lotibar", main_bar }, { "lotiroom", main_room },
	{ "lotijanusz", main_janusz }, { "lotimap", main_map },
	{ "lotipin", main_pin }, { "lotivalutor", main_valutor },
	{ "lotihall", main_hall }, { "lotilocal", main_local },
	{ "lotigong", main_gong }, { "loticab", main_cab }, { "lotilab", main_lab },
	{ "lotiparl", main_parl }, { "lotisphinx", main_sphinx },
	{ "lotipeople", main_people }, { "lotiplan", main_plan }, { "lotihaunt", main_haunt }, { "lotibooth", main_booth }, { "lotimilk", main_milk }, { "lotimall", main_mall }, { "lotipub", main_pub }, { "lotiquests", main_quests }, { "lotisign", main_sign }, { "lotiarcade", main_arcade }, { "lotisnail", main_snail },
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
#define HEAD	7
static unsigned char frame[HEAD + GUI_W * GUI_H];

static void send_again(void)
{
	int n, done;

	frame[6] = (unsigned char) touch_both();
	for (done = 0; done < (int) sizeof frame; done += n)
		if ((n = (int) write(1, frame + done, sizeof frame - (size_t) done)) <= 0) {
			if (n < 0 && errno == EINTR) { n = 0; continue; }
			return;
		}
}

static void send(const unsigned char *fb)
{
	int x, y;

	frame[0] = 'L'; frame[1] = 'F';
	frame[2] = (unsigned char) L.s.hp; frame[3] = (unsigned char) L.s.hpmax;
	frame[4] = (unsigned char) L.s.mp; frame[5] = (unsigned char) L.s.mpmax;
	for (y = 0; y < GUI_H; y++)
		for (x = 0; x < GUI_W; x++)
			frame[HEAD + y * GUI_W + x] = coloured[y][x] ? colour[y][x] :
				(fb[(y >> 3) * GUI_W + x] >> (y & 7) & 1) ? 0x00 : 0x0F;
	send_again();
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

int ph_alone(void) { return keys < 0; }

/* The app is gone: keep the game, as Back does. */
static void gone(void)
{
	char p[512];

	keys = keys_nb = -1;
	if (!title) loti_quit();
	(void) unlink(here(loti_home("lock"), p, sizeof p));
	exit(0);
}

/* What the game gets next, for a finger: buttons down and up again. */
static unsigned char out[20][2];
static int outs;
static int down, taken;			/* real buttons: down, and let go for a finger */
static int stuck;			/* the arrow that is down for the stick */

static long clock_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long) t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void give(int k, int is_down)
{
	out[outs][0] = (unsigned char) k; out[outs++][1] = (unsigned char) is_down;
}

/* A finger presses k.  A click counts only when no other button is down (gui.c),
 * so a real one that is held comes up first: together with another one, which
 * makes both of them no clicks. */
static void press(int k)
{
	int i, other = down & KEY_OK ? KEY_BACK : KEY_OK;

	if (stuck) give(stuck, 0);		/* or it is no click */
	stuck = 0;
	if (down && !(down & other)) { give(other, 1); give(other, 0); }
	for (i = 0; i < 6; i++) if (down >> i & 1) give(1 << i, 0);
	taken |= down;
	down = 0;
	give(k, 1); give(k, 0);
}

static unsigned char event[2];		/* the next one of a button */
static int have;

/* Wait ms, -1 for ever, until a button's event is there: a real button, or one
 * for the finger (touch.h).  What the finger does is taken in on the way, so the
 * game never wakes up for it. */
static int button(int fd, int ms)
{
	struct pollfd p;
	long end = clock_ms() + ms;
	int due, left, got, k;

	if (frame[0] && frame[6] != touch_both()) send_again();	/* the meaning came after the picture */
	while (!have) {
		if (!outs && stuck != (k = touch_hold())) {
			if (stuck) give(stuck, 0);
			if (k) give(k, 1);
			stuck = k;
		}
		if (outs) {
			memcpy(event, out[0], 2);
			memmove(out, out + 1, (size_t) --outs * sizeof out[0]);
			have = 1;
			break;
		}
		left = ms < 0 ? -1 : (int) (end - clock_ms());
		if (ms >= 0 && left < 0) left = 0;
		due = touch_due(clock_ms());
		p.fd = fd; p.events = POLLIN; p.revents = 0;
		if (poll(&p, 1, due >= 0 && (left < 0 || due < left) ? due : left) > 0) {
			if ((got = (int) read(fd, event, 2)) == 0) gone();
			if (got != 2) continue;
			if (event[0] & 0x80) {
				touch_at(event[1] & 0xC0, event[0] & 0x7F, event[1] & 0x3F, clock_ms());
				continue;
			}
			if (event[0] & 0x40) {
				touch_stick((event[0] & 0x3F) - 32, (event[1] & 0x3F) - 32, event[1] >> 7, clock_ms());
				/* at once: what comes after it is for what this key has done */
				if ((k = touch_pushed()) != 0) press(k);
				continue;
			}
			k = event[0];
			if (event[1]) {
				touch_drop(); down |= k; taken &= ~k;
				if (stuck) { give(stuck, 0); stuck = 0; }	/* or it is no click */
			} else if (taken & k) { taken &= ~k; touch_real(down); continue; }	/* it is up */
			else down &= ~k;
			touch_real(down);
			give(k, event[1]);
		} else if (due >= 0 && touch_due(clock_ms()) == 0) {
			if ((k = touch_key(clock_ms())) != 0) press(k);
		} else if (left == 0)
			return 0;
	}
	return 1;
}

int ph_read(int fd, void *to, unsigned n)
{
	if (fd < 0 || (fd != keys && fd != keys_nb) || n < 2) return (int) read(fd, to, n);
	if (!button(fd, fd == keys_nb ? 0 : -1)) return -1;
	have = 0;
	memcpy(to, event, 2);
	return 2;
}

int ph_poll(struct pollfd *p, int n, int ms)
{
	if (n != 1 || keys < 0 || p[0].fd != keys) return poll(p, (nfds_t) n, ms);
	p[0].revents = 0;
	if (!button(keys, ms)) return 0;
	p[0].revents = POLLIN;
	return 1;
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

	(void) setenv("LOTI_LEANS", touch_leans() ? "1" : "0", 1);
	return execl("/proc/self/exe", base ? base + 1 : name, (char *) 0);
}

int main(int argc, char **argv)
{
	const char *name = argc > 0 ? strrchr(argv[0], '/') : 0;
	int i;

	signal(SIGPIPE, SIG_IGN);	/* the app gone: the save still happens */
	if (getenv("LOTI_LEANS") && !strcmp(getenv("LOTI_LEANS"), "1")) touch_wait();
	name = name ? name + 1 : argc > 0 ? argv[0] : "";
	for (i = 1; i < (int) (sizeof scene / sizeof scene[0]); i++)
		if (!strcmp(name, scene[i].name)) return scene[i].run();
	title = 1;
	return scene[0].run();
}
