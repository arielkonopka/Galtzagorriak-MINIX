/* SPDX-License-Identifier: GPL-3.0-or-later
 * passport - the Passport of Galtzagorriak MINIX: a small galtzagorri that
 * is born the first time you open it and has to be kept (issue #420, then
 * docs/spec/galtzagorri-pet.md).  A window app (spec K.8) that runs as
 * nobody in group gui:
 *
 *	Tools/Passport:nobody:@info:=/usr/bin/passport	(/etc/apps)
 *
 * The pet lives by arithmetic (src/lib/galtz): the state is timestamps in
 * /home/flipper/.pet (two 96-byte slots, the newer valid one wins), compared
 * with the RTC when the app opens.  Nothing runs while it is closed, nothing
 * is written but on your actions, never to the internal flash.  It needs
 * water (10 days), food (20) and work (2, up to 7 when old); using the
 * Flipper itself counts as work (the "awake" seconds of /dev/power, when the
 * kernel has them; else each opening counts as 5 awake minutes).  The work
 * comes from /usr/share/pet/tasks, one line per task, read line by line.
 *
 * RAM: no stdio, no malloc, no signal handler: no MM gap (K.8).
 */
#include <sys/types.h>
#include <sys/times.h>
#include <sys/utsname.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>		/* rename() only: no stdio */
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include "gm.h"
#include "galtzcore.h"
#include "desgame.h"

#define STATE	"/home/flipper/.pet"
#define TASKS	"/usr/share/pet/tasks"

static GzPet pet;
static int saved = 1;		/* the card took the last save */
static int save_err;		/* errno of the save that failed */
static uint32_t now;		/* minutes since GZ_EPOCH; 0: the clock is not set */

static char *num(char *t, long v)		/* t[12] */
{
	char *p = t + 11;

	*p = 0;
	do *--p = (char) ('0' + v % 10); while ((v /= 10) > 0);
	return p;
}

/* "soc=NN ..." of /dev/power: the charge in %, or -1; *awake = the value of
 * "awake=N" (seconds with the screen on) or -1. */
static int power(long *awake)
{
	char l[96], *q;
	int fd, n, v = 0;

	*awake = -1;
	if ((fd = open("/dev/power", O_RDONLY)) < 0) return -1;
	n = (int) read(fd, l, sizeof l - 1);
	close(fd);
	if (n < 5) return -1;
	l[n] = 0;
	for (q = l; *q; q++)
		if (memcmp(q, "awake=", 6) == 0 && (q == l || q[-1] == ' ')) {
			long a = 0;

			for (q += 6; *q >= '0' && *q <= '9'; q++) a = a * 10 + (*q - '0');
			*awake = a;
			break;
		}
	if (memcmp(l, "soc=", 4) != 0) return -1;
	for (n = 4; l[n] >= '0' && l[n] <= '9' && n < 8; n++)
		v = v * 10 + (l[n] - '0');
	return n > 4 ? v : -1;
}

/* ---- the state file ---- */

static int load(void)
{
	uint8_t b[2 * GZ_SLOT];
	int fd, n;

	if ((fd = open(STATE, O_RDONLY)) < 0) return -1;
	memset(b, 0, sizeof b);
	n = (int) read(fd, b, sizeof b);
	close(fd);
	if (gz_load(b, n, &pet) == 0) return 0;
	/* no slot any known version can read (not just an old one: see
	 * gz_load): keep the bytes once, so a later fix or a hand repair
	 * can still recover them, rather than let the next save erase
	 * them under a freshly born pet. Never overwrites an earlier one. */
	if (n > 0 && access(STATE ".old", F_OK) < 0)
		(void) rename(STATE, STATE ".old");
	return -1;
}

static void save(void)
{
	uint8_t b[GZ_SLOT];
	int fd;

	pet.counter++;
	gz_pack(&pet, b);
	saved = 0;
	save_err = 0;
	if ((fd = open(STATE, O_WRONLY | O_CREAT, 0660)) < 0) {
		save_err = errno;
		return;
	}
	if (lseek(fd, (off_t) (pet.counter & 1) * GZ_SLOT, SEEK_SET) >= 0 &&
	    write(fd, b, GZ_SLOT) == GZ_SLOT) saved = 1;
	else save_err = errno;
	close(fd);
}

static uint32_t seed(void)
{
	uint32_t s = 0;
	int fd = open("/dev/random", O_RDONLY);

	if (fd >= 0) {
		if (read(fd, &s, sizeof s) != (ssize_t) sizeof s) s = 0;
		close(fd);
	}
	return s ? s : (uint32_t) time((time_t *) 0) | 1;
}

/* ---- the catalogue: lines, read one at a time ---- */

static int runnable(const GzTask *t)
{
	return t->kind == GZ_K_FICTION || t->kind == GZ_K_GAME
		|| t->kind == GZ_K_BERTSO;
}

/* The wierszi's shared dictionary (gz_bertso_pair, src/lib/galtz): the
 * pet tries pairs of these 16 words against /usr/share/pet/bertso.hashes,
 * a little made-up rhyme (4 lines of 2 words) hashed with the classic,
 * retired crypt(3) DES (desgame.h): nothing to do with the real root
 * account or pwdauth's R3.3, and no privilege is needed to try a guess. */
static const char *const bword[GZ_NLOCK] = {
	"txori", "hegan", "itsaso", "ilargi", "harri", "hosto", "izar", "gau",
	"mendi", "eguzki", "egun", "sugar", "elur", "haize", "lurrin", "ur"
};
#define BERTSO_HASHES	"/usr/share/pet/bertso.hashes"

/* Line n's stored hash (13 bytes + NUL) into h; 0 ok, -1 can't read it. */
static int bertso_hash(int line, char *h)
{
	char buf[16 * GZ_BERTSO_LINES];
	int fd, n, i = 0, ln = 0;

	if ((fd = open(BERTSO_HASHES, O_RDONLY)) < 0) return -1;
	n = (int) read(fd, buf, sizeof buf - 1);
	close(fd);
	if (n < 0) return -1;
	buf[n] = 0;
	while (buf[i] && ln <= line) {
		int j = 0;

		if (ln == line) {
			while (buf[i] && buf[i] != '\n' && j < 13) h[j++] = buf[i++];
			h[j] = 0;
			return j == 13 ? 0 : -1;
		}
		while (buf[i] && buf[i] != '\n') i++;
		if (buf[i] == '\n') i++;
		ln++;
	}
	return -1;
}

/* Try n more candidate pairs of an unfinished line; 1 if it (or the whole
 * rhyme) is newly found this call. */
static int bertso_work(int n)
{
	char hash[16];
	int line, a, b, found_any = 0;

	for (line = 0; line < GZ_BERTSO_LINES; line++) {
		int i, k = n;

		if (pet.bertso_found >> line & 1) continue;
		if (bertso_hash(line, hash) != 0) continue;
		for (i = 0; i < k && gz_bertso_next(&pet, line, &a, &b); i++) {
			char key[40], *c;

			strcpy(key, bword[a]);
			strcat(key, " ");
			strcat(key, bword[b]);
			c = gz_descrypt(key, hash);
			if (strcmp(c, hash) == 0) {
				gz_bertso_mark(&pet, line);
				found_any = 1;
				break;
			}
		}
	}
	return found_any;
}

/* The found lines, one per row, "..." for one still hidden. */
static void bertso_show(void)
{
	char hash[16], l[48];
	int line, a, b, i;

	for (line = 0; line < GZ_BERTSO_LINES; line++) {
		if (!(pet.bertso_found >> line & 1)) {
			gm_line("...");
			continue;
		}
		/* which pair solved it: replay its own tried order up to
		 * where it stopped (bertso_tries holds that count). */
		l[0] = 0;
		if (bertso_hash(line, hash) == 0)
			for (i = 0; i < pet.bertso_tries[line]; i++) {
				char key[40], *c;

				gz_bertso_pair(line, i, &a, &b);
				strcpy(key, bword[a]);
				strcat(key, " ");
				strcat(key, bword[b]);
				c = gz_descrypt(key, hash);
				if (strcmp(c, hash) == 0) {
					strcpy(l, bword[a]);
					strcat(l, " ");
					strcat(l, bword[b]);
					break;
				}
			}
		gm_line(l[0] ? l : "?");
	}
}

/* The n-th runnable task (n < 0: how many there are); the count or 1/0. */
static int task_nth(int n, GzTask *out)
{
	char c, l[128];
	int fd, k = 0, i = 0, skip = 0;
	GzTask t;

	if ((fd = open(TASKS, O_RDONLY)) < 0) return n < 0 ? 0 : -1;
	for (;;) {
		int r = (int) read(fd, &c, 1);

		if (r == 1 && c != '\n') {
			if (i < (int) sizeof l - 1) l[i++] = c;
			else skip = 1;
			continue;
		}
		l[i] = 0;
		if (!skip && gz_task_parse(l, &t) == 0 && runnable(&t)) {
			if (k == n) {
				*out = t;
				close(fd);
				return 1;
			}
			k++;
		}
		i = skip = 0;
		if (r != 1) break;
	}
	close(fd);
	return n < 0 ? k : 0;
}

/* ---- screens ---- */

static const char *const fname[] = { "Beans", "Lentils", "Chickpeas", "Peas",
	"Carrots", "Mushrooms", "Apples", "Hazelnuts" };
static const int fage[] = { 0, 5, 10, 20, 30, 45, 60, 90 };	/* days old */
static const char *const iname[] = { "hat", "scarf", "boots", "cloak", "belt",
	"glasses", "crown", "medal" };

static GzTask job;		/* the task being done */
static uint32_t job_start;	/* seconds, from time() */
static int in_job;
static char said[48];		/* a line to show on the next main screen */

static void days(char *l, const char *name, uint32_t min)
{
	char t[12];

	strcpy(l, name);
	if (min >= GZ_DAY) {
		strcat(l, num(t, (long) ((min + GZ_DAY - 1) / GZ_DAY)));
		strcat(l, " d");
	} else {
		strcat(l, num(t, (long) (min + 59) / 60));
		strcat(l, " h");
	}
}

/* "(not saved: error N)": the pet is born again at every opening until the
 * card takes its file, so say so (the cause is errno: 13 no permission,
 * 2 no folder, 30 read-only card, 28 full). */
static char *not_saved(char *l, char *t)
{
	strcpy(l, "(not saved: error ");
	strcat(l, num(t, save_err));
	strcat(l, ")");
	return l;
}

static void w_main(void)
{
	char l[48], t[12];
	uint32_t left[3], age;
	int i, m = 0, first;

	gm_win("pass", "text", "Passport", 0, 0);
	if (now == 0) {
		gm_line("Set the clock first.");
		gm_action("info", "Info");
		gm_show();
		return;
	}
	gz_check(&pet, now);
	age = now - pet.born;
	if (pet.died) {
		gm_line("   (x x)");
		gm_line("   _/_\\_");
		strcpy(l, "Died: ");
		strcat(l, pet.cause == GZ_D_WATER ? "no water" :
			pet.cause == GZ_D_FOOD ? "no food" : "no work");
		gm_line(l);
		strcpy(l, "after ");
		strcat(l, num(t, (long) ((pet.died - pet.born) / GZ_DAY)));
		strcat(l, " days");
		gm_line(l);
		gm_line("Only a hard reset");
		gm_line("brings it back.");
		gm_action("info", "Info");
		gm_show();
		return;
	}
	if (age < 5) {			/* the first screen: almost empty */
		gm_line("      .");
		strcpy(l, "It wakes in ");
		strcat(l, num(t, (long) (5 - age)));
		strcat(l, " min");
		gm_line(l);
		gm_line("Food and work come then.");
		if (said[0]) {
			gm_line(said);
			said[0] = 0;
		}
		if (!saved) gm_line(not_saved(l, t));
		gm_action("water", "Water");
		gm_action("info", "Info");
		gm_show();
		return;
	}
	gz_left(&pet, now, left);
	for (i = 0; i < 3; i++) {
		uint32_t lim = i == 0 ? GZ_WATER_MAX : i == 1 ? GZ_FOOD_MAX :
			gz_work_limit(pet.work - pet.born);

		if (left[i] * 4 < lim) m++;
		if (left[i] * 10 < lim) m++;
	}
	gm_line(m == 0 ? "   (^ ^)" : m < 3 ? "   (o o)" : "   (; ;)");
	gm_line("   /|_|\\");
	first = 1;
	strcpy(l, "wears");
	for (i = 0; i < 8; i++)
		if (pet.worn >> i & 1) {
			strcat(l, first ? " " : ", ");
			strcat(l, iname[i]);
			first = 0;
		}
	gm_line(first ? "" : l);
	days(l, "Water ", left[0]);
	gm_line(l);
	days(l, "Food  ", left[1]);
	gm_line(l);
	days(l, "Work  ", left[2]);
	gm_line(l);
	if (said[0]) {
		gm_line(said);
		said[0] = 0;
	}
	if (!saved) gm_line(not_saved(l, t));
	gm_action("water", "Give water");
	gm_action("food", "Give food");
	gm_action("work", "Work");
	gm_action("dress", "Dress");
	gm_action("info", "Info");
	gm_show();
}

static void w_info(void)
{
	struct utsname u;
	struct tms tm;
	char l[48], t[12];
	long up = (long) times(&tm) / CLK_TCK, aw;
	int b = power(&aw);

	gm_win("info", "text", "Info", 0, 0);
	if (uname(&u) == 0) {
		strcpy(l, "Name ");
		strncat(l, u.nodename, 30);
		gm_line(l);
		strncpy(l, u.sysname, 20);
		l[20] = 0;
		strcat(l, " ");
		strncat(l, u.release, 20);
		gm_line(l);
	}
	strcpy(l, "Up ");
	if (up >= 86400L) {
		strcat(l, num(t, up / 86400L));
		strcat(l, " d ");
	}
	strcat(l, num(t, up / 3600 % 24));
	strcat(l, " h ");
	strcat(l, num(t, up / 60 % 60));
	strcat(l, " min");
	gm_line(l);
	if (b >= 0) {
		strcpy(l, "Battery ");
		strcat(l, num(t, b));
		strcat(l, " %");
		gm_line(l);
	}
	if (pet.born) {
		strcpy(l, "Galtzagorri ");
		strcat(l, num(t, (long) ((now - pet.born) / GZ_DAY)));
		strcat(l, " d, work ");
		strcat(l, num(t, pet.done));
		gm_line(l);
	}
	if (pet.bertso_found) {
		gm_line("Wierszi:");
		bertso_show();
	}
	gm_show();
}

static void w_food(void)
{
	int i, age = (int) ((now - pet.born) / GZ_DAY);

	gm_win("food", "list", "Food", 0, 0);
	for (i = 0; i < 8; i++)
		if (age >= fage[i])
			gm_item(fname[i] + 0, fname[i], i == (pet.trait[GZ_T_APPETITE] & 7) ? "fav" : "");
	gm_show();
}

static void w_work(void)
{
	uint16_t o[3];
	GzTask t;
	char key[3] = { 't', '0', 0 };
	char r[16], t2[12];
	int n = task_nth(-1, &t), k, i;

	gm_win("work", "list", "Work", 0, 0);
	if (n <= 0) {
		gm_line(access(TASKS, R_OK) < 0 ? "No task list: install utils." : "No work today.");
		gm_show();
		return;
	}
	k = gz_offer((uint32_t) n, pet.seed ^ (now / GZ_DAY) ^ ((uint32_t) pet.done << 12), 0, 0, o);
	for (i = 0; i < k; i++) {
		if (task_nth(o[i], &t) != 1) continue;
		key[1] = (char) ('0' + i);
		strcpy(r, num(t2, t.minutes));
		strcat(r, "m");
		gm_item(key, t.title, r);
	}
	gm_show();
}

static void w_dress(void)
{
	uint32_t un = gz_unlocked(&pet, now);
	char key[3] = { 'i', '0', 0 };
	int i, any = 0;

	gm_win("dress", "list", "Dress", 0, 0);
	for (i = 0; i < 8; i++)
		if (un >> i & 1) {
			key[1] = (char) ('0' + i);
			gm_bool(key, iname[i], pet.worn >> i & 1);
			any = 1;
		}
	if (!any) gm_line("Nothing to wear yet.");
	gm_show();
}

static void w_job(uint32_t secs)
{
	char l[48], t[12];
	uint32_t total = (uint32_t) job.minutes * 60, left = secs < total ? total - secs : 0;

	gm_win("job", "text", "Work", 0, 0);
	gm_line(job.title);
	strcpy(l, "Left ");
	strcat(l, num(t, (long) (left + 59) / 60));
	strcat(l, " min");
	gm_line(l);
	gm_line("Back stops it.");
	gm_show();
}

static void job_end(int full)
{
	int found = 0;

	if (job.kind == GZ_K_BERTSO) {
		int before = pet.bertso_found;

		found = bertso_work(full ? job.minutes : job.minutes / 2);
		(void) before;
	}
	gz_work_done(&pet, now, full);
	save();
	if (found && gz_bertso_done(&pet)) {
		strcpy(said, "The wierszi is whole! See Info.");
	} else if (found) {
		strcpy(said, "A line of the wierszi is found.");
	} else {
		strcpy(said, full ? "It worked hard." : "It stopped early.");
	}
	in_job = 0;
}

static uint32_t clk(void)		/* seconds */
{
	return (uint32_t) time((time_t *) 0);
}

static void tick(void)
{
	long aw;
	time_t t = time((time_t *) 0);

	now = gz_minutes((long) t);
	(void) power(&aw);
	if (now == 0) return;
	if (!pet.born) {
		if (load() < 0) {
			gz_born(&pet, seed(), now);
			save();
		}
	}
	/* the kernel's awake seconds, or 5 minutes for an opening */
	gz_use(&pet, aw >= 0 ? (uint32_t) aw : pet.awake_seen + 300, now);
	gz_check(&pet, now);
}

int main(int argc, char **argv)
{
	char buf[128], ev[128], *f[GM_FIELDS];
	static const char use[] = "passport: start the Passport from the "
		"launcher\n";
	int i;

	(void) argv;
	if (argc != 1 || gm_init(buf, sizeof buf) < 0) {
		(void) write(2, use, sizeof use - 1);
		return 1;
	}
	tick();
	if (now) save();		/* the awake count moved on */
	w_main();
	for (;;) {
		int e;

		if (in_job) {
			uint32_t s = clk() - job_start;

			if (s >= (uint32_t) job.minutes * 60) {
				now = gz_minutes((long) clk());
				job_end(1);
				w_main();
				continue;
			}
			if (!gm_wait(ev, 5000)) {
				w_job(s);
				continue;
			}
		}
		e = gm_event(ev, sizeof ev, f, GM_FIELDS);
		now = gz_minutes((long) clk());
		switch (e) {
		case GM_OK:
			if (!strcmp(f[1], "pass") && now) {
				if (!strcmp(f[2], "water")) {
					if (gz_give_water(&pet, now) == 0) save();
					strcpy(said, "Glug glug.");
					w_main();
				} else if (!strcmp(f[2], "food")) w_food();
				else if (!strcmp(f[2], "work")) w_work();
				else if (!strcmp(f[2], "dress")) w_dress();
				else if (!strcmp(f[2], "info")) w_info();
			} else if (!strcmp(f[1], "pass")) {
				w_info();
			} else if (!strcmp(f[1], "food")) {
				for (i = 0; i < 8; i++)
					if (!strcmp(f[2], fname[i])) {
						if (gz_give_food(&pet, now,
						    i == (pet.trait[GZ_T_APPETITE] & 7)) == 0) save();
						strcpy(said, "Mmm, ");
						strcat(said, fname[i]);
						w_main();
						break;
					}
			} else if (!strcmp(f[1], "work") && f[2][0] == 't') {
				uint16_t o[3];
				int n = task_nth(-1, &job), k = f[2][1] - '0';

				if (n > 0 && k >= 0 && k < 3 &&
				    gz_offer((uint32_t) n, pet.seed ^ (now / GZ_DAY) ^
				    ((uint32_t) pet.done << 12), 0, 0, o) > k &&
				    task_nth(o[k], &job) == 1) {
					job_start = clk();
					in_job = 1;
					w_job(0);
				}
			}
			break;
		case GM_SUBMIT:
			if (!strcmp(f[1], "dress")) {
				for (i = 2; f[i]; i++) {
					char *v, *k = gm_kv(f[i], &v);

					if (k && k[0] == 'i' && k[1] >= '0' && k[1] <= '7') {
						uint32_t bit = 1u << (k[1] - '0');

						if (v && v[0] == '1') pet.worn |= bit;
						else pet.worn &= ~bit;
					}
				}
				pet.worn &= gz_unlocked(&pet, now);
				save();
			}
			break;
		case GM_REDRAW:
			if (in_job) w_job(clk() - job_start);
			else w_main();
			break;
		case GM_BACK:
			if (in_job) {
				uint32_t sec = clk() - job_start;

				if (sec * 2 >= (uint32_t) job.minutes * 60) job_end(0);
				else {
					in_job = 0;
					strcpy(said, "No work done.");
				}
			}
			w_main();
			break;
		case GM_CLOSE:
			return 0;
		}
	}
}
