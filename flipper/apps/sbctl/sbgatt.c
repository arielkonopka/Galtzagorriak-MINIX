/* sbgatt.c - the BLE central and GATT client for sbctl (spec 16.4,
 * R16.4.1).  See sbgatt.h.
 *
 * ST's ACI opcodes (STM32WB, ble_gap_aci.h and ble_gatt_aci.h): 0xFC97 GAP
 * start observation, 0xFC9C create connection, 0xFC9D terminate GAP
 * procedure, 0xFC93 terminate link, 0xFD16 discover characteristics by UUID,
 * 0xFD18 read value, 0xFD1C write with response, 0xFD21 write descriptor,
 * 0xFD23 write without response.  Events are vendor events (0xFF) whose
 * code is 0x0C07 read response, 0x0C0F notification, 0x0C10 procedure
 * complete, 0x0C11 error, 0x0C12 characteristic found, and 0x0407 the end
 * of a GAP procedure; the HCI ones are 0x05 disconnection and 0x3E LE meta.
 */
#include <sys/types.h>
#include <sys/times.h>
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>
#include "sbproto.h"
#include "sbgatt.h"

#ifndef CLK_TCK			/* the host's tests; MINIX has it */
#define CLK_TCK	sysconf(_SC_CLK_TCK)
#endif

#define EV_COMPLETE	0x0C10
#define EV_ERROR	0x0C11
#define EV_FOUND	0x0C12
#define EV_READ		0x0C07
#define EV_NOTIFY	0x0C0F
#define EV_GAPEND	0x0407

void sbg_init(struct sbg *g, int fd, int cancelfd)
{
	memset(g, 0, sizeof *g);
	bleio_direct(&g->io, fd);
	g->cancelfd = cancelfd;
	g->conn = SBG_NOCONN;
}

int sbg_open(struct sbg *g, int role, int cancelfd)
{
	struct bleio io;

	if (bleio_open(&io, role) < 0) return SBG_FAIL;
	sbg_init(g, -1, cancelfd);
	g->io = io;
	return 0;
}

int sbg_isopen(const struct sbg *g)
{
	return g->io.rfd >= 0;
}

void sbg_close(struct sbg *g)
{
	bleio_close(&g->io);
	g->conn = SBG_NOCONN;
}

static long now_ms(void)
{
	struct tms t;
	long k = (long) times(&t);

	return k / CLK_TCK * 1000 + k % CLK_TCK * 1000 / CLK_TCK;
}

/* The next event within ms (0: none waits).  It is in g->pk; its length, 0,
 * SBG_CANCEL or SBG_FAIL.  The radio is looked at every 20 ms. */
static int event(struct sbg *g, int ms)
{
	struct pollfd p;
	int r;

	for (;;) {
		r = bleio_read(&g->io, g->pk, (int) sizeof g->pk);
		if (r >= 3) {
			g->evn = (short) r;
			return r;
		}
		if (r < 0 && errno != EAGAIN && errno != EINTR) return SBG_FAIL;
		if (g->cancelfd >= 0) {
			p.fd = g->cancelfd;
			p.events = POLLIN;
			p.revents = 0;
			if (ms <= 0) {	/* only look */
				if (poll(&p, 1, 0) > 0
				    && (p.revents & (POLLIN | POLLHUP)))
					return SBG_CANCEL;
				return 0;
			}
			if (poll(&p, 1, 20) > 0 && (p.revents & (POLLIN | POLLHUP)))
				return SBG_CANCEL;
		} else {
			if (ms <= 0) return 0;
			(void) poll((struct pollfd *) 0, 0, 20);
		}
		ms -= 20;
	}
}

static unsigned ecode(const struct sbg *g)
{
	return g->pk[1] == 0xFF && g->evn >= 5 ? (unsigned) (g->pk[3] | g->pk[4] << 8)
		: 0;
}

/* What is not an answer to us: the link ending, a notification. */
static void generic(struct sbg *g)
{
	unsigned e = ecode(g), h, n;

	if (g->pk[1] == 0x05 && g->evn >= 7) {
		h = g->pk[4] | g->pk[5] << 8;
		if (h == g->conn) g->conn = SBG_NOCONN;
	} else if (e == EV_NOTIFY && g->evn >= 10) {
		/* AN5270 3.4.14: connection (2), attribute handle (2), value
		 * length (1), value */
		n = g->pk[9];
		if (10 + n <= (unsigned) g->evn && g->notify != 0)
			g->notify(g->ctx, g->pk[7] | g->pk[8] << 8, g->pk + 10,
								(int) n);
	}
}

int sbg_cmd(struct sbg *g, unsigned op, const unsigned char *par, int n,
					unsigned char *rsp, int rmax)
{
	unsigned char pk[84];
	int r, i, t;

	if (n > 80) return SBG_FAIL;
	pk[0] = 0x01;
	pk[1] = (unsigned char) op;
	pk[2] = (unsigned char) (op >> 8);
	pk[3] = (unsigned char) n;
	if (n > 0) memcpy(pk + 4, par, n);
	if (bleio_write(&g->io, pk, 4 + n) != 4 + n) return SBG_FAIL;
	for (t = 0; t < 40; t++) {
		if ((r = event(g, 500)) <= 0) return r == 0 ? SBG_FAIL : r;
		if (g->pk[1] == 0x0E && r >= 7
		    && (unsigned) (g->pk[4] | g->pk[5] << 8) == op) {
			for (i = 0; i < rmax && 7 + i < r; i++)
				rsp[i] = g->pk[7 + i];
			return g->pk[6];
		}
		if (g->pk[1] == 0x0F && r >= 7
		    && (unsigned) (g->pk[5] | g->pk[6] << 8) == op)
			return g->pk[3];
		generic(g);
	}
	return SBG_FAIL;
}

/* An LE advertising report that names an S&B device. */
int sbg_adv(const unsigned char *pk, int len, struct sbg_dev *d)
{
	int n, i, l, m;
	char name[24];

	if (len < 15 || pk[1] != 0x3E || pk[3] != 0x02) return 0;
	n = pk[13];
	if (14 + n + 1 > len) return 0;
	for (i = 14; i + 1 < 14 + n && pk[i] != 0; i += pk[i] + 1) {
		if (pk[i + 1] != 0x09 && pk[i + 1] != 0x08) continue;
		l = pk[i] - 1;
		if (l < 1 || i + 2 + l > 14 + n) continue;
		if (l > (int) sizeof name - 1) l = (int) sizeof name - 1;
		memcpy(name, pk + i + 2, l);
		name[l] = 0;
		if ((m = sb_detect(name)) == SB_UNKNOWN) continue;
		memcpy(d->addr, pk + 6, 7);
		d->rssi = (signed char) pk[14 + n];
		d->model = (unsigned char) m;
		return 1;
	}
	return 0;
}

int sbg_scan(struct sbg *g, int ms, struct sbg_dev *d, int max)
{
	static const unsigned char go[6] = { 0x10, 0, 0x10, 0, 0, 0 };
	static const unsigned char two = 2;
	struct sbg_dev x;
	long end = now_ms() + ms;
	int n = 0, r, i, st, cfd;

	if ((st = sbg_cmd(g, 0xFC97, go, 6, (unsigned char *) 0, 0)) != 0)
		return st < 0 ? st : SBG_FAIL;
	while (now_ms() < end) {
		if ((r = event(g, 100)) == SBG_CANCEL || r == SBG_FAIL) {
			n = r;
			break;
		}
		if (r <= 0) continue;
		if (sbg_adv(g->pk, r, &x)) {
			for (i = 0; i < n && memcmp(d[i].addr, x.addr, 7) != 0; i++)
				;
			if (i < n) d[i] = x;		/* again: the newer reading */
			else if (n < max) d[n++] = x;
			else {				/* full: the weakest goes */
				int w = 0;

				for (i = 1; i < n; i++)
					if (d[i].rssi < d[w].rssi) w = i;
				if (x.rssi > d[w].rssi) d[w] = x;
			}
		} else if (ecode(g) == EV_GAPEND)
			(void) sbg_cmd(g, 0xFC97, go, 6, (unsigned char *) 0, 0);
		else generic(g);	/* the procedure ended: again */
	}
	cfd = g->cancelfd;		/* the clean-up is not to be cut short */
	g->cancelfd = -1;
	(void) sbg_cmd(g, 0xFC9D, &two, 1, (unsigned char *) 0, 0);
	for (i = 0; i < 10; i++)		/* until the procedure has ended */
		if ((r = event(g, 100)) > 0 && ecode(g) == EV_GAPEND) break;
	g->cancelfd = cfd;
	return n;
}

int sbg_connect(struct sbg *g, const unsigned char *addr, int ms)
{
	static const unsigned char stop = 0x40;
	unsigned char p[24];
	long end = now_ms() + ms;
	int r, res = SBG_FAIL;

	/* scan 10 ms of 10, the device's address, our public one, interval
	 * 50-75 ms, no latency, supervision timeout 4 s */
	memset(p, 0, sizeof p);
	p[0] = 0x10; p[2] = 0x10;
	memcpy(p + 4, addr, 7);
	p[11] = 0;
	p[12] = 0x28; p[14] = 0x3C; p[18] = 0x90; p[19] = 0x01;
	if (sbg_cmd(g, 0xFC9C, p, 24, (unsigned char *) 0, 0) != 0)
		return SBG_FAIL;
	while (now_ms() < end) {
		if ((r = event(g, 100)) < 0) {
			res = r;
			break;
		}
		if (r < 7) continue;
		if (g->pk[1] == 0x3E && (g->pk[3] == 0x01 || g->pk[3] == 0x0A)) {
			if (g->pk[4] != 0) break;		/* refused */
			g->conn = (unsigned short) (g->pk[5] | g->pk[6] << 8);
			return 0;
		}
		generic(g);
	}
	r = g->cancelfd;
	g->cancelfd = -1;
	(void) sbg_cmd(g, 0xFC9D, &stop, 1, (unsigned char *) 0, 0);
	g->cancelfd = r;
	return res;
}

void sbg_disconnect(struct sbg *g)
{
	unsigned char p[3];
	int i;

	if (g->conn == SBG_NOCONN) return;
	p[0] = (unsigned char) g->conn;
	p[1] = (unsigned char) (g->conn >> 8);
	p[2] = 0x13;				/* the user ended it */
	g->cancelfd = -1;			/* it is on its way out anyway */
	(void) sbg_cmd(g, 0xFC93, p, 3, (unsigned char *) 0, 0);
	for (i = 0; i < 5 && g->conn != SBG_NOCONN; i++)
		if (event(g, 100) > 0) generic(g);
	g->conn = SBG_NOCONN;
}

/* After a command that starts a procedure: collect until it completes.
 * 0 when it did, SBG_FAIL on an error response or silence. */
static int proc(struct sbg *g, int ms)
{
	long end = now_ms() + ms;
	int r;
	unsigned e;

	while (now_ms() < end) {
		if ((r = event(g, 100)) < 0) return r;
		if (r == 0) continue;
		e = ecode(g);
		if (e == EV_COMPLETE) return 0;
		/* an ATT error response: Attribute Not Found (0x0A) only ends a
		 * discovery (the end of the handle range), its procedure still
		 * completes; any other error fails it */
		if (e == EV_ERROR) {
			if (g->evn >= 11 && g->pk[10] == 0x0A) continue;
			return SBG_FAIL;
		}
		/* AN5270 3.4.17: connection (2), attribute handle (2), value
		 * length (1), value: properties (1), value handle (2), UUID */
		if (e == EV_FOUND && g->pk[9] >= 3 && g->evn >= 13)
			g->vh = (unsigned short) (g->pk[11] | g->pk[12] << 8);
		else if (e == EV_READ && g->rd != 0 && g->pk[7] <= g->evn - 8) {
			int n = g->pk[7];

			if (n > g->rdmax) n = g->rdmax;
			memcpy(g->rd, g->pk + 8, n);
			g->rdn = (short) n;
		} else generic(g);
		if (g->conn == SBG_NOCONN) return SBG_FAIL;
	}
	return SBG_FAIL;
}

static void hdr(const struct sbg *g, unsigned char *p)
{
	p[0] = (unsigned char) g->conn;
	p[1] = (unsigned char) (g->conn >> 8);
}

int sbg_find(struct sbg *g, const unsigned char *uuid, unsigned *vh)
{
	unsigned char p[23];
	int i;

	if (g->conn == SBG_NOCONN) return SBG_FAIL;
	hdr(g, p);
	p[2] = 1; p[3] = 0; p[4] = 0xFF; p[5] = 0xFF;
	p[6] = 2;				/* a 128-bit UUID, little endian */
	for (i = 0; i < 16; i++) p[7 + i] = uuid[15 - i];
	g->vh = 0;
	if ((i = sbg_cmd(g, 0xFD16, p, 23, (unsigned char *) 0, 0)) != 0)
		return i < 0 ? i : SBG_FAIL;
	if ((i = proc(g, 3000)) < 0) return i;
	if (g->vh == 0) return SBG_FAIL;
	*vh = g->vh;
	return 0;
}

int sbg_write(struct sbg *g, unsigned vh, const unsigned char *d, int len,
								int response)
{
	unsigned char p[40];
	int st, t;

	if (g->conn == SBG_NOCONN || len < 1 || len > 20) return SBG_FAIL;
	hdr(g, p);
	p[2] = (unsigned char) vh;
	p[3] = (unsigned char) (vh >> 8);
	p[4] = (unsigned char) len;
	memcpy(p + 5, d, len);
	for (t = 0; t < 8; t++) {
		st = sbg_cmd(g, response ? 0xFD1C : 0xFD23, p, 5 + len,
			     (unsigned char *) 0, 0);
		if (st != 0x64) break;	/* 0x64: no buffer yet, try again */
		(void) poll((struct pollfd *) 0, 0, 20);
	}
	if (st != 0) return st < 0 ? st : SBG_FAIL;
	return response ? proc(g, 3000) : 0;
}

int sbg_read(struct sbg *g, unsigned vh, unsigned char *out, int max)
{
	unsigned char p[4];
	int r;

	if (g->conn == SBG_NOCONN) return SBG_FAIL;
	hdr(g, p);
	p[2] = (unsigned char) vh;
	p[3] = (unsigned char) (vh >> 8);
	g->rd = out;
	g->rdmax = (short) max;
	g->rdn = -1;
	if ((r = sbg_cmd(g, 0xFD18, p, 4, (unsigned char *) 0, 0)) != 0)
		r = r < 0 ? r : SBG_FAIL;
	else r = proc(g, 3000);
	g->rd = 0;
	return r < 0 ? r : g->rdn < 0 ? SBG_FAIL : g->rdn;
}

int sbg_subscribe(struct sbg *g, unsigned vh)
{
	unsigned char p[7];
	int r;

	if (g->conn == SBG_NOCONN) return SBG_FAIL;
	hdr(g, p);
	vh++;					/* the descriptor 0x2902 */
	p[2] = (unsigned char) vh;
	p[3] = (unsigned char) (vh >> 8);
	p[4] = 2; p[5] = 1; p[6] = 0;		/* notifications */
	if ((r = sbg_cmd(g, 0xFD21, p, 7, (unsigned char *) 0, 0)) != 0)
		return r < 0 ? r : SBG_FAIL;
	return proc(g, 3000);
}

int sbg_pump(struct sbg *g, int ms)
{
	int r;

	while ((r = event(g, ms)) > 0) {
		generic(g);
		ms = 0;
	}
	return g->conn != SBG_NOCONN;
}

/* ---- for other centrals (blekbd, #642) ---- */

int sbg_event(struct sbg *g, int ms)
{
	return event(g, ms);
}

unsigned sbg_ecode(const struct sbg *g)
{
	return ecode(g);
}

void sbg_generic(struct sbg *g)
{
	generic(g);
}

int sbg_find16(struct sbg *g, unsigned uuid, unsigned *vh)
{
	unsigned char p[9];
	int i;

	if (g->conn == SBG_NOCONN) return SBG_FAIL;
	hdr(g, p);
	p[2] = 1; p[3] = 0; p[4] = 0xFF; p[5] = 0xFF;
	p[6] = 1;				/* a 16-bit UUID */
	p[7] = (unsigned char) uuid;
	p[8] = (unsigned char) (uuid >> 8);
	g->vh = 0;
	if ((i = sbg_cmd(g, 0xFD16, p, 9, (unsigned char *) 0, 0)) != 0)
		return i < 0 ? i : SBG_FAIL;
	if ((i = proc(g, 3000)) < 0) return i;
	if (g->vh == 0) return SBG_FAIL;
	*vh = g->vh;
	return 0;
}
