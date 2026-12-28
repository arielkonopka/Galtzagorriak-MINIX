/* bleio: see bleio.h.  Protocol to bleown: a request is a record on the
 * FIFO BLEIO_REQ, [n][pid lo][pid hi][body], n counting the pid and the
 * body (at most 90, so a write is atomic): the body is a packet for
 * /dev/ble (0x01 command, 0xF0 the HID tell), 0xE0 role (join) or 0xE1
 * (leave).  Events come back on /tmp/bleown.PID as written by /dev/ble
 * (0x04, code, length, parameters, one write each); a join is answered
 * by the event 0xFE with a status (0 fine, 1 no room). */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include "bleio.h"

static void fifoname(char *s, int pid)
{
	char d[8];
	int n = 0;

	memcpy(s, "/tmp/bleown.", 12);
	do d[n++] = (char) ('0' + pid % 10); while ((pid /= 10) > 0);
	for (s += 12; n > 0; ) *s++ = d[--n];
	*s = 0;
}

void bleio_direct(struct bleio *b, int fd)
{
	b->rfd = b->wfd = fd;
	b->keep = -1;
	b->via = 0;
}

static int frame(const struct bleio *b, const unsigned char *body, int n)
{
	unsigned char f[96];
	int pid = (int) getpid();

	if (n > 90) return -1;
	f[0] = (unsigned char) (n + 2);
	f[1] = (unsigned char) pid; f[2] = (unsigned char) (pid >> 8);
	memcpy(f + 3, body, (size_t) n);
	return write(b->wfd, f, (size_t) (n + 3)) == n + 3 ? 0 : -1;
}

/* bleown starts itself in the background and returns when it is ready */
static int start_owner(void)
{
	int pid, st;

	if ((pid = fork()) < 0) return -1;
	if (pid == 0) {
		execl("/bin/bleown", "bleown", (char *) 0);
		execl("/usr/bin/bleown", "bleown", (char *) 0);
		_exit(127);
	}
	if (waitpid(pid, &st, 0) < 0) return -1;
	return WIFEXITED(st) && WEXITSTATUS(st) == 0 ? 0 : -1;
}

static int direct_open(struct bleio *b)
{
	int t, fd;

	for (t = 0; (fd = open("/dev/ble", O_RDWR | O_NONBLOCK)) < 0; t++) {
		if (errno != EAGAIN || t == 60) return -1;
		(void) poll((struct pollfd *) 0, 0, 50);
	}
	bleio_direct(b, fd);
	return 0;
}

/* bleown's FIFO, or -1.  Only a FIFO that is root's: /tmp is everyone's,
 * and requests written to something another user left there under this
 * name would go nowhere, or to that user (security review 2026-12-28). */
static int owner_fd(void)
{
	struct stat sb;
	int fd;

	if ((fd = open(BLEIO_REQ, O_WRONLY | O_NONBLOCK)) < 0) return -1;
	if (fstat(fd, &sb) == 0 && S_ISFIFO(sb.st_mode) && sb.st_uid == 0)
		return fd;
	close(fd);
	return -1;
}

int bleio_open(struct bleio *b, int role)
{
	char name[24];
	unsigned char hi[2], ev[8];
	int t, r;

	b->rfd = b->wfd = b->keep = -1;
	b->via = 0;
	(void) signal(SIGPIPE, SIG_IGN);	/* bleown gone: EPIPE */
	if ((b->wfd = owner_fd()) < 0) {	/* bleown removes a false one */
		if (start_owner() < 0 || (b->wfd = owner_fd()) < 0)
			return direct_open(b);	/* no owner: as before */
	}
	fifoname(name, (int) getpid());
	(void) unlink(name);
	if (mkfifo(name, 0600) < 0
	    || (b->rfd = open(name, O_RDONLY | O_NONBLOCK)) < 0
	    || (b->keep = open(name, O_WRONLY | O_NONBLOCK)) < 0)
		goto fail;
	b->via = 1;
	hi[0] = 0xE0; hi[1] = (unsigned char) role;
	if (frame(b, hi, 2) < 0) goto fail;
	for (t = 0; t < 150; t++) {		/* 3 s for the answer */
		r = bleio_read(b, ev, sizeof ev);
		if (r >= 4 && ev[1] == 0xFE) {
			if (ev[3] == 0) return 0;
			errno = EBUSY;
			goto fail;
		}
		(void) poll((struct pollfd *) 0, 0, 20);
	}
	errno = ENXIO;
fail:
	r = errno;
	bleio_close(b);
	(void) unlink(name);
	errno = r;
	return -1;
}

void bleio_close(struct bleio *b)
{
	char name[24];
	unsigned char bye = 0xE1;

	if (b->via) {
		(void) frame(b, &bye, 1);
		fifoname(name, (int) getpid());
		(void) unlink(name);
	}
	if (b->keep >= 0) close(b->keep);
	if (b->rfd >= 0) close(b->rfd);
	if (b->wfd >= 0 && b->wfd != b->rfd) close(b->wfd);
	b->rfd = b->wfd = b->keep = -1;
	b->via = 0;
}

int bleio_read(const struct bleio *b, void *p, int max)
{
	unsigned char *q = p, drop[16];
	int r, need, got, k;

	if (!b->via) return (int) read(b->rfd, p, (size_t) max);
	if (max < 3) { errno = EINVAL; return -1; }
	if ((r = (int) read(b->rfd, q, 3)) < 3) {
		if (r >= 0) errno = EAGAIN;	/* none (never end of file) */
		return -1;
	}
	need = q[2];			/* the rest was written with it */
	for (got = 3; got < 3 + need; ) {
		k = 3 + need - got;
		if (got >= max) {	/* too long for the caller: cut */
			if (k > (int) sizeof drop) k = (int) sizeof drop;
			r = (int) read(b->rfd, drop, (size_t) k);
		} else {
			if (k > max - got) k = max - got;
			r = (int) read(b->rfd, q + got, (size_t) k);
		}
		if (r <= 0) break;
		got += r;
	}
	return got > max ? max : got;
}

int bleio_write(const struct bleio *b, const void *p, int n)
{
	if (!b->via) return (int) write(b->wfd, p, (size_t) n);
	return frame(b, p, n) == 0 ? n : -1;
}
