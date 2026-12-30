/* msc - see msc.h.  USB Mass Storage Class Bulk-Only Transport 1.0, and of
 * SCSI (SPC, SBC, MMC) what Linux, Windows and a PC's BIOS ask of a disk
 * and a CD-ROM drive.
 *
 * Every byte here comes from the computer at the other end: lengths and
 * block numbers are checked against the image before they are used.
 *
 * No halted endpoints: when the host expects more data than a command has,
 * the data ends with a short packet, or, with nothing at all to say, is
 * filled with zeros (BOT 6.7.2 allows the fill); data the host insists on
 * sending is read and dropped.  The residue says how much counted.
 */
#include <string.h>
#include "msc.h"

/* sense keys and additional codes */
#define SK_NOT_READY	0x02
#define SK_MEDIUM	0x03
#define SK_ILLEGAL	0x05
#define SK_PROTECTED	0x07
#define ASC_WRITE	0x0C
#define ASC_READ	0x11
#define ASC_OPCODE	0x20
#define ASC_LBA		0x21
#define ASC_FIELD	0x24
#define ASC_WP		0x27
#define ASC_NO_MEDIUM	0x3A

#define ST_GOOD		0
#define ST_FAILED	1
#define ST_PHASE	2

struct xfer {
	uint32_t want;			/* what the host will transfer */
	uint32_t done;			/* of it, sent or received */
	uint32_t valid;			/* of that, meant (not fill) */
	uint8_t in;			/* device to host */
	uint8_t status;
	uint8_t ended;			/* a short packet has ended the data */
};

static uint32_t be32(const uint8_t *p)
{
	return (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16
		| (uint32_t) p[2] << 8 | p[3];
}

static uint32_t be16(const uint8_t *p)
{
	return (uint32_t) p[0] << 8 | p[1];
}

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t) (v >> 24);
	p[1] = (uint8_t) (v >> 16);
	p[2] = (uint8_t) (v >> 8);
	p[3] = (uint8_t) v;
}

static uint32_t le32(const uint8_t *p)
{
	return p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16
		| (uint32_t) p[3] << 24;
}

static void fail(struct msc *m, struct xfer *x, int key, int asc)
{
	m->key = (uint8_t) key;
	m->asc = (uint8_t) asc;
	x->status = ST_FAILED;
}

/* A short answer of n bytes in m->buf, cut to the command's allocation
 * length and to what the host takes. */
static int answer(struct msc *m, struct xfer *x, uint32_t n, uint32_t alloc)
{
	if (n > alloc) n = alloc;
	if (n == 0) return 0;
	if (!x->in || x->want == 0) { x->status = ST_PHASE; return 0; }
	if (n > x->want) n = x->want;
	x->ended = n < x->want || n % 64 != 0;
	if (m->io->send(m->ctx, m->buf, n, x->ended) < 0) return -1;
	x->done = x->valid = n;
	return 0;
}

/* The rest of a data phase the command did not use. */
static int drain(struct msc *m, struct xfer *x)
{
	uint32_t n;

	if (x->in) {
		if (x->ended) return 0;
		memset(m->buf, 0, sizeof m->buf);
	}
	while (x->done < x->want) {
		n = x->want - x->done;
		if (n > MSC_BUF) n = MSC_BUF;
		if (x->in) {
			if (m->io->send(m->ctx, m->buf, n,
					x->done + n == x->want && n % 64) < 0)
				return -1;
		} else if (m->io->recv(m->ctx, m->buf, n) < 0)
			return -1;
		x->done += n;
	}
	return 0;
}

/* READ and WRITE: count blocks from lba. */
static int blocks(struct msc *m, struct xfer *x, uint32_t lba, uint32_t count,
	int wr)
{
	uint32_t off, len, n;

	if (m->ejected) { fail(m, x, SK_NOT_READY, ASC_NO_MEDIUM); return 0; }
	if (wr && m->ro) { fail(m, x, SK_PROTECTED, ASC_WP); return 0; }
	if (lba > m->blocks || count > m->blocks - lba) {
		fail(m, x, SK_ILLEGAL, ASC_LBA);
		return 0;
	}
	if (count == 0) return 0;
	if (x->want == 0 || x->in == wr) { x->status = ST_PHASE; return 0; }
	off = lba * MSC_BSIZE(m);	/* in the image: fits */
	len = count * MSC_BSIZE(m);
	if (len > x->want) { len = x->want; x->status = ST_PHASE; }
	while (x->done < len) {
		n = len - x->done;
		if (n > MSC_BUF) n = MSC_BUF;
		if (wr) {
			if (m->io->recv(m->ctx, m->buf, n) < 0) return -1;
			x->done += n;
			if (m->io->write(m->ctx, off + x->valid, m->buf, n) < 0) {
				fail(m, x, SK_MEDIUM, ASC_WRITE);
				return 0;
			}
		} else {
			if (m->io->read(m->ctx, off + x->done, m->buf, n) < 0) {
				fail(m, x, SK_MEDIUM, ASC_READ);
				return 0;
			}
			x->ended = x->done + n == len
				&& (len < x->want || n % 64 != 0);
			if (m->io->send(m->ctx, m->buf, n, x->ended) < 0)
				return -1;
			x->done += n;
		}
		x->valid += n;
	}
	return 0;
}

/* A track address: a block number, or minutes, seconds and frames. */
static void toc_addr(uint8_t *p, uint32_t lba, int msf)
{
	if (!msf) { put32(p, lba); return; }
	lba += 150;
	p[0] = 0;
	p[1] = (uint8_t) (lba / (60 * 75) > 255 ? 255 : lba / (60 * 75));
	p[2] = (uint8_t) (lba / 75 % 60);
	p[3] = (uint8_t) (lba % 75);
}

/* READ TOC: one session, one data track, the lead-out. */
static int read_toc(struct msc *m, struct xfer *x, const uint8_t *c)
{
	int msf = c[1] & 2, format = c[2] & 0x0F, track = c[6];
	uint8_t *b = m->buf;
	unsigned n = 4;

	if (format == 0) format = c[9] >> 6;	/* the old place */
	if (format > 1 || (format == 0 && track > 1 && track != 0xAA)) {
		fail(m, x, SK_ILLEGAL, ASC_FIELD);
		return 0;
	}
	memset(b, 0, 20);
	b[2] = b[3] = 1;		/* first and last track or session */
	if (format == 1 || track <= 1) {
		b[n + 1] = 0x14;	/* a data track */
		b[n + 2] = 1;
		toc_addr(b + n + 4, 0, msf);
		n += 8;
	}
	if (format == 0) {
		b[n + 1] = 0x14;
		b[n + 2] = 0xAA;	/* the lead-out */
		toc_addr(b + n + 4, m->blocks, msf);
		n += 8;
	}
	b[1] = (uint8_t) (n - 2);
	return answer(m, x, n, be16(c + 7));
}

static int scsi(struct msc *m, struct xfer *x, const uint8_t *c)
{
	uint8_t *b = m->buf;
	uint8_t key = m->key, asc = m->asc;

	m->key = m->asc = 0;		/* the sense is of the last command */
	switch (c[0]) {
	case 0x00:			/* TEST UNIT READY */
		if (m->ejected) fail(m, x, SK_NOT_READY, ASC_NO_MEDIUM);
		return 0;
	case 0x03:			/* REQUEST SENSE */
		memset(b, 0, 18);
		b[0] = 0x70;
		b[2] = key;
		b[7] = 10;
		b[12] = asc;
		return answer(m, x, 18, c[4]);
	case 0x12:			/* INQUIRY */
		if ((c[1] & 1) || c[2] != 0) break;	/* no vital pages */
		memset(b, 0, 36);
		b[0] = m->cdrom ? 0x05 : 0x00;
		b[1] = 0x80;		/* removable */
		b[3] = 0x02;
		b[4] = 31;
		memcpy(b + 8, "Flipper ", 8);
		memcpy(b + 16, m->cdrom ? "USB CD-ROM      "
					: "USB drive       ", 16);
		memcpy(b + 32, "1.0 ", 4);
		return answer(m, x, 36, be16(c + 3));
	case 0x1A:			/* MODE SENSE(6): no pages */
		memset(b, 0, 4);
		b[0] = 3;
		b[2] = m->ro ? 0x80 : 0;
		return answer(m, x, 4, c[4]);
	case 0x5A:			/* MODE SENSE(10) */
		memset(b, 0, 8);
		b[1] = 6;
		b[3] = m->ro ? 0x80 : 0;
		return answer(m, x, 8, be16(c + 7));
	case 0x1B:			/* START STOP UNIT */
		if ((c[4] & 3) == 2) m->ejected = 1;	/* eject */
		if ((c[4] & 3) == 3) m->ejected = 0;	/* load */
		return 0;
	case 0x1E:			/* PREVENT ALLOW MEDIUM REMOVAL */
		return 0;
	case 0x23:			/* READ FORMAT CAPACITIES */
		memset(b, 0, 12);
		b[3] = 8;
		put32(b + 4, m->blocks);
		put32(b + 8, MSC_BSIZE(m));
		b[8] = 0x02;		/* formatted medium */
		return answer(m, x, 12, be16(c + 7));
	case 0x25:			/* READ CAPACITY(10) */
		if (m->ejected) { fail(m, x, SK_NOT_READY, ASC_NO_MEDIUM); return 0; }
		put32(b, m->blocks - 1);
		put32(b + 4, MSC_BSIZE(m));
		return answer(m, x, 8, 8);
	case 0x28:			/* READ(10) */
		return blocks(m, x, be32(c + 2), be16(c + 7), 0);
	case 0xA8:			/* READ(12) */
		return blocks(m, x, be32(c + 2), be32(c + 6), 0);
	case 0x2A:			/* WRITE(10) */
		return blocks(m, x, be32(c + 2), be16(c + 7), 1);
	case 0xAA:			/* WRITE(12) */
		return blocks(m, x, be32(c + 2), be32(c + 6), 1);
	case 0x2F:			/* VERIFY(10), without data */
		if (c[1] & 2) break;
		return 0;
	case 0x35:			/* SYNCHRONIZE CACHE: none here */
		return 0;
	case 0x43:			/* READ TOC */
		if (!m->cdrom) goto opcode;
		if (m->ejected) { fail(m, x, SK_NOT_READY, ASC_NO_MEDIUM); return 0; }
		return read_toc(m, x, c);
	case 0x46:			/* GET CONFIGURATION: a CD-ROM */
		if (!m->cdrom) goto opcode;
		memset(b, 0, 16);
		b[3] = 12;
		b[7] = 0x08;		/* current profile: CD-ROM */
		b[10] = 0x03;		/* the profile list, current */
		b[11] = 4;
		b[13] = 0x08;
		b[14] = 1;
		return answer(m, x, 16, be16(c + 7));
	case 0x4A:			/* GET EVENT STATUS NOTIFICATION */
		if (!m->cdrom) goto opcode;
		if (!(c[1] & 1)) break;	/* polled only */
		memset(b, 0, 8);
		b[1] = 6;
		b[2] = 0x04;		/* media class */
		b[3] = 0x10;
		b[5] = m->ejected ? 0 : 0x02;	/* medium present */
		return answer(m, x, 8, be16(c + 7));
	default:
		goto opcode;
	}
	fail(m, x, SK_ILLEGAL, ASC_FIELD);
	return 0;
opcode:
	fail(m, x, SK_ILLEGAL, ASC_OPCODE);
	return 0;
}

int msc_command(struct msc *m, const uint8_t *cbw, unsigned len)
{
	uint8_t c[16], tag[4], csw[MSC_CSW];
	struct xfer x;
	uint32_t res;

	if (len != MSC_CBW || memcmp(cbw, "USBC", 4) != 0 || cbw[13] != 0
	    || cbw[14] < 1 || cbw[14] > 16)
		return 0;
	memcpy(tag, cbw + 4, 4);
	memset(c, 0, sizeof c);
	memcpy(c, cbw + 15, cbw[14]);
	memset(&x, 0, sizeof x);
	x.want = le32(cbw + 8);
	x.in = (cbw[12] & 0x80) != 0;
	if (scsi(m, &x, c) < 0 || drain(m, &x) < 0) return -1;
	res = x.want - x.valid;
	memcpy(csw, "USBS", 4);
	memcpy(csw + 4, tag, 4);
	csw[8] = (uint8_t) res;
	csw[9] = (uint8_t) (res >> 8);
	csw[10] = (uint8_t) (res >> 16);
	csw[11] = (uint8_t) (res >> 24);
	csw[12] = x.status;
	return m->io->send(m->ctx, csw, sizeof csw, 1);
}
