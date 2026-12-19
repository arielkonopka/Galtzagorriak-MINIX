/* bleown: see bleown.h. */
#include <string.h>
#include "bleown.h"

#define OP_RESET	0x0C03
#define OP_SCAN_ENABLE	0x200C
#define OP_LE_CREATE	0x200D
#define OP_ACI_OBSERVE	0xFC97	/* GAP start observation procedure */
#define OP_ACI_CREATE	0xFC9C	/* GAP create connection */
#define OP_ACI_TERM_PROC 0xFC9D	/* terminate GAP procedure */
#define OP_ACI_DISCOVER	0xFC83	/* GAP set discoverable */

void bo_init(struct bo *b)
{
	memset(b, 0, sizeof *b);
	b->connector = BO_NONE;
}

int bo_add(struct bo *b, int role)
{
	int i;

	for (i = 0; i < BO_CLIENTS; i++)
		if (b->role[i] == 0) {
			b->role[i] = (unsigned char) role;
			return i;
		}
	return -1;
}

static int owner(const struct bo *b, unsigned h)
{
	int i;

	for (i = 0; i < b->nconn; i++)
		if (b->conn[i].h == h) return b->conn[i].cl;
	return -1;
}

static void conn_free(struct bo *b, unsigned h)
{
	int i;

	for (i = 0; i < b->nconn; i++)
		if (b->conn[i].h == h) {
			b->conn[i] = b->conn[--b->nconn];
			return;
		}
}

static void conn_add(struct bo *b, unsigned h, int cl)
{
	conn_free(b, h);
	if (b->nconn < BO_CONNS) {
		b->conn[b->nconn].h = (unsigned short) h;
		b->conn[b->nconn].cl = (unsigned char) cl;
		b->nconn++;
	}
}

static void pend_take_cl(struct bo *b, int cl)
{
	int i, j;

	for (i = j = 0; i < b->npend; i++)
		if (b->pend[i].cl != cl) b->pend[j++] = b->pend[i];
	b->npend = (unsigned char) j;
}

int bo_drop(struct bo *b, int cl, unsigned short *h, int max)
{
	int i, n = 0;

	for (i = 0; i < b->nconn; i++)
		if (b->conn[i].cl == cl && n < max) h[n++] = b->conn[i].h;
	for (i = 0; i < b->nconn; ) {
		if (b->conn[i].cl == cl) b->conn[i] = b->conn[--b->nconn];
		else i++;
	}
	pend_take_cl(b, cl);
	b->role[cl] = 0;
	b->scanmask &= (unsigned char) ~(1u << cl);
	if (b->connector == cl) b->connector = BO_NONE;
	return n;
}

int bo_links(const struct bo *b, int cl)
{
	int i;

	for (i = 0; i < b->nconn; i++)
		if (b->conn[i].cl == cl) return 1;
	return 0;
}

int bo_cmd(struct bo *b, int cl, const unsigned char *pk, int n)
{
	unsigned op;
	int i;

	if (n < 4 || pk[0] != 0x01) return 0;	/* not an HCI command */
	op = pk[1] | pk[2] << 8;
	if (op == OP_RESET) {	/* it would end the others' links */
		for (i = 0; i < BO_CLIENTS; i++)
			if (i != cl && bo_links(b, i)) return 1;
	}
	if (b->npend == BO_PEND) {		/* the oldest is given up */
		memmove(b->pend, b->pend + 1, (BO_PEND - 1) * sizeof b->pend[0]);
		b->npend--;
	}
	b->pend[b->npend].op = (unsigned short) op;
	b->pend[b->npend].cl = (unsigned char) cl;
	b->npend++;
	if (op == OP_LE_CREATE || op == OP_ACI_CREATE || op == OP_ACI_OBSERVE
	    || op == OP_ACI_DISCOVER)
		b->connector = (unsigned char) cl;
	if (op == OP_ACI_OBSERVE || (op == OP_SCAN_ENABLE && n > 4 && pk[4]))
		b->scanmask |= (unsigned char) (1u << cl);
	if (op == OP_ACI_TERM_PROC || (op == OP_SCAN_ENABLE && n > 4 && !pk[4]))
		b->scanmask &= (unsigned char) ~(1u << cl);
	return 0;
}

void bo_refusal(const unsigned char *pk, unsigned char *ev)
{
	ev[0] = 0x04; ev[1] = 0x0F; ev[2] = 4;
	ev[3] = 0x0C;				/* command disallowed */
	ev[4] = 1;
	ev[5] = pk[1]; ev[6] = pk[2];
}

static unsigned bit(int cl)
{
	return cl < 0 ? 0 : 1u << cl;
}

static unsigned pend_take(struct bo *b, unsigned op)
{
	int i, cl;

	for (i = 0; i < b->npend; i++)
		if (b->pend[i].op == op) {
			cl = b->pend[i].cl;
			memmove(b->pend + i, b->pend + i + 1,
				(b->npend - i - 1) * sizeof b->pend[0]);
			b->npend--;
			return bit(cl);
		}
	return 0;
}

static int periph(const struct bo *b)
{
	int i;

	for (i = 0; i < BO_CLIENTS; i++)
		if (b->role[i] == BO_PERIPH) return i;
	return -1;
}

/* the client for a link that is new: ours (central) or a host's (we were
 * advertising) */
static int newlink(const struct bo *b, int role)
{
	int p;

	if (role != 0 && (p = periph(b)) >= 0) return p;
	return b->connector == BO_NONE ? -1 : b->connector;
}

unsigned bo_route(struct bo *b, const unsigned char *ev, int n)
{
	unsigned code, h, e;
	int cl, p;

	if (n < 3 || ev[0] != 0x04) return 0;
	code = ev[1];
	switch (code) {
	case 0x0E:
		return n >= 7 ? pend_take(b, ev[4] | ev[5] << 8) : 0;
	case 0x0F:
		return n >= 7 ? pend_take(b, ev[5] | ev[6] << 8) : 0;
	case 0x05:				/* disconnection complete */
		if (n < 7) return 0;
		h = ev[4] | ev[5] << 8;
		cl = owner(b, h);
		conn_free(b, h);
		return bit(cl);
	case 0x08: case 0x0B: case 0x0C: case 0x30:	/* status, handle */
		return n >= 6 ? bit(owner(b, ev[4] | ev[5] << 8)) : 0;
	case 0x3E:
		if (n < 4) return 0;
		switch (ev[3]) {
		case 0x01: case 0x0A:	/* status, handle, role */
			if (n < 8) return 0;
			h = ev[5] | ev[6] << 8;
			cl = newlink(b, ev[4] != 0 ? 0 : ev[7]);
			if (ev[4] == 0 && cl >= 0) conn_add(b, h, cl);
			return bit(cl);
		case 0x02: case 0x0D: case 0x11:	/* reports, timeout */
			return b->scanmask;
		default:
			return n >= 6 ? bit(owner(b, ev[4] | ev[5] << 8)) : 0;
		}
	case 0xFF:
		if (n < 5) return 0;
		e = ev[3] | ev[4] << 8;
		if (e == 0x0407) {			/* procedure complete */
			p = b->scanmask;
			b->scanmask = 0;
			return (unsigned) p | bit(b->connector);
		}
		if (e == 0x0400 || e == 0x0405) {	/* no handle */
			p = periph(b);
			return bit(p >= 0 ? p : b->connector);
		}
		return n >= 7 ? bit(owner(b, ev[5] | ev[6] << 8)) : 0;
	default:
		return 0;
	}
}
