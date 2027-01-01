/* alert.c as it is, on the PC: the time, the screen and the speaker are
 * simulated, so an alarm of ten minutes runs in no time.  The screen can be
 * held by another program (updask, a reminder) for some seconds, and the
 * speaker can be busy with somebody else's sound.
 *
 *	make test
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define START	(1000LL * 1798783200LL)
static long long now_ms = START;
static long held, busy;			/* ms: the screen, the speaker */
static int busy_err;			/* what the busy speaker answers */
static long sound, first;		/* ms of sound, when it began */
static int loud;			/* every piece had its volume */

static long since(void) { return (long) (now_ms - START); }
static time_t f_time(time_t *t) { (void) t; return (time_t) (now_ms / 1000); }
static unsigned f_sleep(unsigned s) { now_ms += 1000L * s; return 0; }
static clock_t f_times(struct tms *t) { (void) t; return since() * 60 / 1000; }
static int f_poll(struct pollfd *p, int n, int ms)
{
	(void) p; (void) n;
	now_ms += ms > 0 ? ms : 17;
	return 0;
}
enum { LCD = 100, SPK, BTN };
static int f_open(const char *p, int fl, ...)
{
	(void) fl;
	if (strcmp(p, "/dev/lcd") == 0) return LCD;
	if (strcmp(p, "/dev/speaker") == 0) return SPK;
	if (strcmp(p, "/dev/buttons") == 0) return BTN;
	errno = ENOENT;
	return -1;
}
static ssize_t f_write(int fd, const void *b, size_t n)
{
	const unsigned char *c = b;
	size_t i;
	long ms = 0;

	if (fd != SPK) return (ssize_t) n;
	if (since() < busy) { errno = busy_err; return -1; }
	if ((c[0] | c[1] << 8) != 0xFFFF) loud = 0;
	for (i = 0; i < n; i += 4)
		if ((c[i] | c[i + 1] << 8) != 0xFFFF)
			ms += c[i + 2] | c[i + 3] << 8;
	if (first < 0) first = since();
	now_ms += ms;
	sound += ms;
	return (ssize_t) n;
}
static ssize_t f_read(int fd, void *b, size_t n)
{
	if (fd == LCD) { memset(b, 0, n); return (ssize_t) n; }
	errno = EAGAIN;
	return -1;
}
static int f_close(int fd) { (void) fd; return 0; }
static int f_ioctl(int fd, unsigned long op, void *a);
static off_t f_lseek(int fd, off_t o, int w) { (void) fd; (void) w; return o; }

#undef CLK_TCK
#define CLK_TCK	60
#define time	f_time
#define sleep	f_sleep
#define times	f_times
#define poll(a, b, c)	f_poll(a, b, c)
#define open	f_open
#define write	f_write
#define read	f_read
#define close	f_close
#define ioctl	f_ioctl
#define lseek	f_lseek
#define main	alert_main
#include "../../apps/timed/alert.c"
#undef main
#undef time
#undef write
#undef read
#undef close
#undef open

static int f_ioctl(int fd, unsigned long op, void *a)
{
	(void) fd; (void) a;
	if (op == (unsigned long) FGIOCPREEMPT && since() < held) {
		errno = EBUSY;
		return -1;
	}
	return 0;
}

int gui_open(void) { return 0; }
void gui_close(void) { }
void gui_clear(void) { }
void gui_flush(void) { }
void gui_title(const char *s) { (void) s; }
int gui_text(int x, int y, const char *s, int i)
{ (void) x; (void) y; (void) s; (void) i; return 0; }
int gui_text_seg(int x, int y, const char *s)
{ (void) x; (void) y; (void) s; return 0; }
void gui_center(int y, const char *s, int i) { (void) y; (void) s; (void) i; }
void gui_backlight(int l) { (void) l; }

/* One alert in a process of its own (alert.c keeps its state). */
static int fails;
static void one(const char *what, const char *cat, const char *min, long hold,
		long spk, int err, long from, long to, long least, long most)
{
	char *a[] = { "alert", "-c", (char *) cat, "-f", "17", "-r",
		      (char *) min, "Title", "Text", NULL };
	long r[3] = { 0, 0, 0 };
	int p[2], ok;

	fflush(stdout);
	if (pipe(p) < 0) exit(2);
	if (fork() == 0) {
		held = hold * 1000;
		busy = spk * 1000;
		busy_err = err;
		first = -1;
		loud = 1;
		(void) alert_main(9, a);
		r[0] = first; r[1] = sound; r[2] = loud;
		_exit(write(p[1], r, sizeof r) == (ssize_t) sizeof r ? 0 : 1);
	}
	close(p[1]);
	ok = read(p[0], r, sizeof r) == (ssize_t) sizeof r && r[2]
		&& r[0] >= from * 1000 && r[0] <= to * 1000
		&& r[1] >= least * 1000 && r[1] <= most * 1000;
	close(p[0]);
	printf("%s %s: first sound after %ld ms, %ld ms of it\n",
	       ok ? "ok  " : "FAIL", what, r[0], r[1]);
	if (!ok) fails++;
}

int main(void)
{
	/*   what, category, minutes, screen held s, speaker busy s, errno,
	 *   the first sound from..to s, its length least..most s */
	one("an alarm alone", "alarm", "10", 0, 0, 0, 0, 1, 120, 600);
	one("behind a question of 120 s", "alarm", "10", 120, 0, 0, 119, 123, 120, 600);
	one("one minute, behind a reminder of a minute", "alarm", "1", 60, 0, 0, 59, 63, 10, 61);
	one("one minute, behind a question of 120 s", "alarm", "1", 120, 0, 0, 119, 123, 10, 61);
	one("the screen never comes", "alarm", "10", 86400, 0, 0, 740, 760, 10, 61);
	one("a reminder stays in its time", "reminder", "1", 30, 0, 0, 29, 32, 1, 31);
	one("somebody plays for 5 s", "alarm", "1", 0, 5, EIO, 5, 7, 10, 60);
	one("an infrared frame", "alarm", "1", 0, 1, EBUSY, 1, 3, 10, 60);
	one("no speaker any more", "alarm", "1", 0, 1, ENXIO, -1, 0, 0, 0);
	return fails != 0;
}
