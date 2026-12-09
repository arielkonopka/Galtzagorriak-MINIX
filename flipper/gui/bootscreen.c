/* bootscreen - a picture and the last line of its input on the LCD (#399).
 *
 * Usage: fsck ... 2>&1 | bootscreen [-T] [-t TITLE]
 *
 * For the start, before the launcher runs: draws art/galtzagorri-fix.png
 * (bootart.h, made by tools/mkbootart.py) with a framed banner along the
 * bottom edge: TITLE until the first line of input comes, then the last line
 * (a carriage return or a newline ends one: fsck -v redraws its phase line
 * in place).  The input is copied to the output, so the console keeps it.
 * At the end of the input it leaves the last picture on the LCD and exits.
 * -T (the first start, #378): a second banner line counts the time since
 * the start (m:ss, redrawn every second by an alarm) and says not to switch
 * off, so a long mkfs or conversion cannot look like a hang.
 * It opens /dev/lcd only, never /dev/buttons: fsck -k reads Back there. */
#include <sys/types.h>
#include <sys/times.h>
#include <string.h>
#include <time.h>
#include <signal.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include "gui.h"
#include "bootart.h"

#define LINE_MAX	24		/* columns of the banner (4x6 font) */

static void tick(int sig)
{
	(void) sig;		/* only ends the read: the loop redraws */
}

static void draw(const char *s, long secs)
{
	char t[40];

	gui_image(bootart_fb);
	if (secs < 0) {
		gui_fill(2, 50, 125, 62, 0);	/* the banner: white, framed */
		gui_frame(2, 50, 125, 62);
		gui_center(54, s, 1);
	} else {
		gui_fill(2, 43, 125, 62, 0);
		gui_frame(2, 43, 125, 62);
		gui_center(47, s, 1);
		sprintf(t, "%ld:%02ld  do not switch off", secs / 60, secs % 60);
		gui_center(55, t, 1);
	}
	gui_flush();
}

int main(int argc, char **argv)
{
	char buf[64], line[LINE_MAX + 1], shown[LINE_MAX + 1];
	const char *title = "Checking the card";
	struct tms t;
	struct sigaction sa;
	long last = 0, now, start, secs = -1;
	int n, i, len = 0, timer = 0;

	if (argc > 1 && strcmp(argv[1], "-T") == 0) {
		timer = 1;
		argc--;
		argv++;
		title = "Please wait";
	}
	if (argc == 3 && strcmp(argv[1], "-t") == 0) title = argv[2];
	if (gui_open_lcd() < 0) {	/* no LCD (QEMU): the script must not lose its pipe */
		while ((n = read(0, buf, sizeof buf)) > 0) write(1, buf, n);
		return 0;
	}
	strncpy(shown, title, LINE_MAX);
	shown[LINE_MAX] = 0;
	start = times(&t);
	if (timer) {
		secs = 0;
		sa.sa_handler = tick;
		sigemptyset(&sa.sa_mask);
		sa.sa_flags = 0;
		sigaction(SIGALRM, &sa, NULL);
		alarm(1);
	}
	draw(shown, secs);
	for (;;) {
		n = read(0, buf, sizeof buf);
		if (n < 0 && errno == EINTR && timer) {
			alarm(1);
			draw(shown, secs = (times(&t) - start) / CLK_TCK);
			continue;
		}
		if (n <= 0) break;
		write(1, buf, n);
		for (i = 0; i < n; i++) {
			if (buf[i] == '\n' || buf[i] == '\r') {
				if (len > 0) {
					line[len] = 0;
					strcpy(shown, line);
					len = 0;
				}
			} else if (len < LINE_MAX && buf[i] >= 32 && buf[i] < 127)
				line[len++] = buf[i];
		}
		now = times(&t);		/* at most 6 redraws a second */
		if (now - last >= CLK_TCK / 6) {
			if (timer) secs = (now - start) / CLK_TCK;
			draw(shown, secs);
			last = now;
		}
	}
	if (timer) alarm(0);
	draw(shown, timer ? secs : -1);
	gui_close();
	return 0;
}
