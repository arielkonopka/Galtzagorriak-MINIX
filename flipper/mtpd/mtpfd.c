/* mtpfd.c - mtpd's stream transport (spec R10.4, T29a): MTP over a byte
 * stream on file descriptors, for tests (a pipe on the PC, the second
 * serial line on QEMU).  USB (T29b) brings its own transport.
 *
 * A byte stream has no packets, no interrupt endpoint and no class
 * requests, so it carries USB's three paths in frames, each a 2-byte
 * little-endian header and its bytes:
 *
 *   host -> mtpd	1..1024		that many bytes of bulk OUT
 *			0xFFFF		cancel (USB: the Cancel class request)
 *			0		hang up (USB: the cable pulled); a
 *					serial line has no end of file
 *   mtpd -> host	1..1024		that many bytes of bulk IN
 *			0x4000 | n	the same, the last of a container: the
 *					USB side ends the bulk transfer after it
 *					(short packet, or a zero length packet
 *					when the container fills its last
 *					packet); a pipe ignores the flag
 *			0x8000 | n	an event container of n bytes (interrupt IN)
 *
 * Anything else from the host is a broken stream: mtpd ends, like an
 * unplugged cable.  The containers inside are exactly USB's.
 */
#include <sys/types.h>
#include <errno.h>
#include <unistd.h>
#include "mtp.h"

#define FRAME		1024
#define F_CANCEL	0xFFFF
#define F_HANGUP	0
#define F_EVENT		0x8000
#define F_END		0x4000

static int in_fd, out_fd = 1;
static unsigned left;		/* bytes of the current OUT frame */
/* The container being written: bytes still to go; its length is the first
 * word of its header (the core always writes a container's 12 byte header
 * first, in one call), and the frame that completes it carries F_END. */
static unsigned long cont_left;
/* A write failed because the host has gone (the kernel's EIO, #593): the
 * hangup frame has been read here, and tr_read() says so from now on. */
static int gone;

void tr_fd(int in, int out)
{
	in_fd = in;
	out_fd = out;
	left = 0;
	cont_left = 0;
	gone = 0;
}

static int rd_all(void *buf, unsigned n)
{
	char *p = buf;
	int r;

	while (n > 0) {
		r = read(in_fd, p, n);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) return r == 0 ? TR_EOF : TR_ERR;
		p += r;
		n -= r;
	}
	return 1;
}

/* Read up to the hangup, so that the next mtpd does not find it. */
static void to_hangup(void)
{
	char junk[32];

	while (tr_read(junk, sizeof(junk)) > 0) ;
	gone = 1;
}

static int wr_all(const void *buf, unsigned n)
{
	const char *p = buf;
	int r;

	while (n > 0) {
		r = write(out_fd, p, n);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) {
			if (r < 0 && errno == EIO && !gone) to_hangup();
			return TR_ERR;
		}
		p += r;
		n -= r;
	}
	return 0;
}

int tr_read(void *buf, unsigned n)
{
	unsigned char h[2];
	unsigned f;
	int r;

	if (n == 0) return TR_ERR;
	if (gone) return TR_EOF;
	if (left == 0) {
		if ((r = rd_all(h, 2)) != 1) return r;
		f = h[0] | h[1] << 8;
		if (f == F_CANCEL) return TR_CANCEL;
		if (f == F_HANGUP) return TR_EOF;
		if (f > FRAME) return TR_ERR;
		left = f;
	}
	if (n > left) n = left;
	for (;;) {
		r = read(in_fd, buf, n);
		if (r < 0 && errno == EINTR) continue;
		break;
	}
	if (r <= 0) return r == 0 ? TR_EOF : TR_ERR;
	left -= r;
	return r;
}

static int frame(const void *buf, unsigned n, unsigned flag)
{
	unsigned char h[2];

	h[0] = n;
	h[1] = (n | flag) >> 8;
	if (wr_all(h, 2) < 0) return TR_ERR;
	return wr_all(buf, n);
}

int tr_write(const void *buf, unsigned n)
{
	const unsigned char *p = buf;
	unsigned k, flag;

	while (n > 0) {
		k = n < FRAME ? n : FRAME;
		if (cont_left == 0 && n >= 4)
			cont_left = p[0] | p[1] << 8 | (unsigned long) p[2] << 16
				  | (unsigned long) p[3] << 24;
		flag = 0;
		if (cont_left == 0xFFFFFFFFUL) {	/* length unknown (> 4 GiB) */
		} else if (k >= cont_left) {
			k = cont_left > 0 ? (unsigned) cont_left : k;
			cont_left = 0;
			flag = F_END;
		} else {
			cont_left -= k;
		}
		if (frame(p, k, flag) < 0) return TR_ERR;
		p += k;
		n -= k;
	}
	return 0;
}

int tr_event(const void *buf, unsigned n)
{
	if (n == 0 || n > FRAME) return TR_ERR;
	return frame(buf, n, F_EVENT);
}
