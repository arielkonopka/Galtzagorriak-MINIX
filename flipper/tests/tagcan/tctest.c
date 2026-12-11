/* Host test of the Tag canary app (#676): the real tagcan main loop on the
 * PC, its desktop pipes (fd 3 events in, fd 4 records out) driven from
 * here, `ble` replaced by fakeble.sh.  With Watch off: Scan now, the tag's
 * page, Beep; the beep beeps, fails with ble's reason, or hangs and is
 * ended in time; Beep after Find and Back.  "Beeping..." must never stay. */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>

static int fails, evw, recr;
static char seen[8192];
static int seen_n;

#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); \
	fails++; } else printf("  ok   %s\n", what); } while (0)

static long ms_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

/* The records since the last expect() contain want, within ms? */
static int expect(const char *want, int ms)
{
	long end = ms_now() + ms;
	struct pollfd p;
	char *hit;
	int r;

	for (;;) {
		seen[seen_n] = 0;
		if ((hit = strstr(seen, want)) != NULL) {	/* keep the rest */
			hit += strlen(want);
			seen_n = (int) strlen(hit);
			memmove(seen, hit, (size_t) seen_n + 1);
			return 1;
		}
		if (ms_now() >= end) {
			printf("       (wanted \"%s\"; got: %.300s)\n", want, seen);
			seen_n = 0;
			return 0;
		}
		p.fd = recr;
		p.events = POLLIN;
		if (poll(&p, 1, 100) <= 0) continue;
		if (seen_n > (int) sizeof seen - 600) {	/* keep the tail */
			memmove(seen, seen + seen_n - 300, 300);
			seen_n = 300;
		}
		r = (int) read(recr, seen + seen_n, sizeof seen - 1 - seen_n);
		if (r <= 0) { seen[seen_n] = 0; return strstr(seen, want) != NULL; }
		seen_n += r;
	}
}

static void send_ev(const char *e)
{
	if (write(evw, e, strlen(e)) < 0) perror("event");
}

static pid_t start(const char *app, const char *mode)
{
	int ev[2], rec[2];
	pid_t pid;

	if (pipe(ev) < 0 || pipe(rec) < 0) exit(2);
	if ((pid = fork()) == 0) {
		setenv("TCMODE", mode, 1);
		dup2(ev[0], 20);	/* the pipes may be on 3 and 4 */
		dup2(rec[1], 21);
		close(ev[0]); close(ev[1]); close(rec[0]); close(rec[1]);
		dup2(20, 3);
		dup2(21, 4);
		close(20); close(21);
		execl(app, "tagcan", (char *) 0);
		_exit(127);
	}
	close(ev[0]);
	close(rec[1]);
	evw = ev[1];
	recr = rec[0];
	seen_n = 0;
	return pid;
}

static void stop(pid_t pid)
{
	int st, i;

	send_ev("close\n");
	for (i = 0; i < 30 && waitpid(pid, &st, WNOHANG) == 0; i++) usleep(100000);
	if (i == 30) { kill(pid, SIGKILL); waitpid(pid, &st, 0); }
	close(evw);
	close(recr);
}

/* Scan now, open the tag: the tag's page with Beep. */
static void to_tag(const char *mode)
{
	char m[64];

	snprintf(m, sizeof m, "%s: the main window, Not watching", mode);
	CHECK(expect("Not watching", 3000), m);
	send_ev("ok\tmain\tscan\n");
	snprintf(m, sizeof m, "%s: Scan now hears the iTAG (Finder)", mode);
	CHECK(expect("Finder", 5000), m);
	send_ev("ok\tmain\tta\n");
	snprintf(m, sizeof m, "%s: its page offers Beep 3 s", mode);
	CHECK(expect("Beep 3 s", 3000), m);
}

int main(int argc, char **argv)
{
	pid_t pid;
	long t0;

	if (argc != 2) return 2;
	signal(SIGPIPE, SIG_IGN);

	pid = start(argv[1], "ok");
	to_tag("ok");
	send_ev("ok\ttag\tbeep\n");
	CHECK(expect("Beeping...", 3000), "ok: Beep says Beeping...");
	CHECK(expect("Beeped", 5000), "ok: with Watch off the beep ends as Beeped");
	send_ev("ok\ttag\tfind\n");
	CHECK(expect("Walk: more bars", 3000), "ok: Find opens");
	CHECK(expect("-50 dBm", 5000), "ok: Find hears the tag");
	send_ev("back\tfind\n");
	CHECK(expect("Beep 3 s", 3000), "ok: Back to the tag's page");
	send_ev("ok\ttag\tbeep\n");
	CHECK(expect("Beeped", 8000), "ok: Beep after Find and Back beeps");
	stop(pid);

	pid = start(argv[1], "fail");
	to_tag("fail");
	send_ev("ok\ttag\tbeep\n");
	CHECK(expect("No beep:", 5000), "fail: No beep");
	CHECK(expect("it did not answer the connection", 1000),
	      "fail: with ble's reason");
	stop(pid);

	pid = start(argv[1], "hang");
	to_tag("hang");
	t0 = ms_now();
	send_ev("ok\ttag\tbeep\n");
	CHECK(expect("no answer in time", 6000), "hang: the beep is ended in time");
	CHECK(ms_now() - t0 >= 2000, "hang: not before its time");
	send_ev("ok\ttag\tbeep\n");
	CHECK(expect("Beeping...", 3000), "hang: a second Beep starts again");
	stop(pid);

	printf(fails ? "tagcan: %d FAILED\n" : "tagcan: all ok\n", fails);
	return fails != 0;
}
