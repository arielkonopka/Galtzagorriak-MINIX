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
 * no MM gap (CHMEM_devd in minix.mk).  Exit status: none (it never ends:
 * a line that cannot be opened is tried again after 2 s).
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <minix/usbfiles.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>

#define LINE	"/dev/mtpline"
#define MTPD	"/bin/mtpd"
#define UPDASK	"/bin/updask"

/* execv, not execl: our libc's execl keeps argv[MAX_LARGS + 1] (1 KB) on
 * the stack, more than CHMEM_devd; the child overflowed it at once
 * (SIGSEGV, the parent SIGILL) on the device. */
static char *const mtpd_argv[] = { "mtpd", "-l", LINE, (char *) 0 };
static char *const ask_argv[] = { "updask", (char *) 0 };
static char *const fix_argv[] = { "rescuearea", (char *) 0 };

/* A pause without sleep(): sleep() catches SIGALRM, and a program this
 * small has no room for a signal frame (no MM gap), so MM killed devd
 * with "Alarm clock" 5 s after every start and MTP never answered (#630,
 * found on the device).  poll() with no descriptors only waits. */
static void nap(int ms)
{
	(void) poll((struct pollfd *) 0, 0, ms);
}

/* Start a program in the background (#627): 
 * at start and every time the PC lets go of MTP. */
static void run_prog(const char *path, char *const argv[])
{
	int status;

	/* Not waited for: a question nobody answers (the Flipper in a
	 * pocket, the screen locked) must not keep MTP from the PC.  A
	 * grandchild, so INIT reaps it; a second updask while one shows gets
	 * EBUSY for the screen and ends. */
	switch (fork()) {
	case -1:
		break;
	case 0:
		if (fork() != 0) _exit(0);
		signal(SIGINT, SIG_DFL);
		signal(SIGQUIT, SIG_DFL);
		execv(path, argv);
		_exit(1);
	default:
		(void) wait(&status);	/* the child, at once */
	}
}

static void run_ask(void)
{
	run_prog(UPDASK, ask_argv);
}

int main(void)
{
	struct pollfd p;
	int status, drive;

	/* A ^C on the console reaches the rc shell's background jobs: devd
	 * must outlive it (#620).  Ignoring is not a handler. */
	signal(SIGINT, SIG_IGN);
	signal(SIGQUIT, SIG_IGN);
	nap(5000);			/* the boot screen goes first */
	/* a card made before the rollback area gets one (#627): does nothing
	 * on a card that has it */
	run_prog("/bin/rescuearea", fix_argv);
	run_ask();
	for (;;) {
		if ((p.fd = open(LINE, O_RDWR)) < 0) {
			nap(2000);		/* the line may come back */
			continue;
		}
		p.events = POLLIN;
		(void) poll(&p, 1, -1);		/* until the host speaks */
		drive = 0;			/* usbdrive's packets? */
		(void) ioctl(p.fd, USBIOCGDRIVE, &drive);
		close(p.fd);
		if (drive) {
			nap(2000);
			continue;
		}
		switch (fork()) {
		case -1:
			break;
		case 0:
			signal(SIGINT, SIG_DFL);
			signal(SIGQUIT, SIG_DFL);
			execv(MTPD, mtpd_argv);
			_exit(1);
		default:
			(void) wait(&status);
		}
		run_ask();
		nap(2000);
	}
}
