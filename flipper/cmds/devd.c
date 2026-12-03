/* devd - starts mtpd when the PC at the other end of the USB cable speaks
 * MTP (spec R10.4, T29b).
 *
 * Usage:	devd &		(from /etc/rc)
 *
 * It sleeps in poll() on /dev/mtpline, which becomes readable when the
 * host's first bytes have arrived (the kernel keeps them): then it runs
 * mtpd on the line and waits for it.  mtpd (8 KB while it runs, spec
 * R10.4) ends when the host goes: unplugged, bus reset, suspended or the
 * configuration dropped (the hangup frame, mtpd/mtpfd.c).  devd then goes
 * back to sleep; it costs nothing while no host speaks, and there is no
 * timer in it, so it never wakes the CPU.  A host that never uses MTP
 * (a charger, a terminal) never starts mtpd.
 *
 * A mtpd that fails at once (no storage root, no /bin/mtpd) is tried again
 * after 2 s, so the loop cannot run hot.  Nothing here needs rights: devd
 * runs as root only to open the line (mode 0600); mtpd drops to the owner
 * of /home/flipper by itself.
 *
 * A small C program like jiggle: no stdio, no malloc, no signal handler,
 * no MM gap (CHMEM_devd in minix.mk).  Exit status: 1 (it only ends when
 * it cannot open the line).
 */
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#define LINE	"/dev/mtpline"
#define MTPD	"/bin/mtpd"

/* execv, not execl: our libc's execl keeps argv[MAX_LARGS + 1] (1 KB) on
 * the stack, more than CHMEM_devd; the child overflowed it at once
 * (SIGSEGV, the parent SIGILL) on the device. */
static char *const mtpd_argv[] = { "mtpd", "-l", LINE, (char *) 0 };

int main(void)
{
	struct pollfd p;
	int status;

	for (;;) {
		if ((p.fd = open(LINE, O_RDWR)) < 0) return 1;
		p.events = POLLIN;
		(void) poll(&p, 1, -1);		/* until the host speaks */
		close(p.fd);
		switch (fork()) {
		case -1:
			break;
		case 0:
			execv(MTPD, mtpd_argv);
			_exit(1);
		default:
			(void) wait(&status);
		}
		sleep(2);
	}
}
