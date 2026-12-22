/* bleown - who gets which event of the Bluetooth stack (one owner of
 * /dev/ble for several programs).
 *
 * CPU2's event queue is one for the whole stack and the kernel keeps no
 * BLE state, so two programs reading /dev/ble steal each other's events
 * (#642: blekbd refuses to run while blehid does).  `bleown` is the one
 * reader; this is its routing, pure and host-tested (flipper/tests/bleown):
 *  - the answer to a command (command complete 0x0E, command status 0x0F,
 *    matched by the opcode) goes to the client that sent it;
 *  - what belongs to a link (disconnection, GATT and pairing events, LE
 *    meta events) goes to the owner of the connection handle: the client
 *    that started the connection (central), or all the peripheral
 *    clients for a host that connected to us: they share that link (the
 *    keyboard and Zarata's service on one phone), each takes the GATT
 *    events of its own handles, a peripheral that joins later shares the
 *    links already there, and the link ends when the last one leaves;
 *  - advertising reports go to the clients that scan;
 *  - events with no handle (a GAP procedure's end, the discoverable
 *    timeout) go to the one that started the procedure.
 * No malloc; the whole state is about 70 bytes.
 */
#ifndef BLEOWN_H
#define BLEOWN_H

#define BO_CLIENTS	4
#define BO_PEND		8
#define BO_CONNS	4
#define BO_NONE		0xFF

#define BO_CENTRAL	1	/* scans and connects out (blekbd, BLE Devices) */
#define BO_PERIPH	2	/* advertises and takes a host (blehid) */

struct bo {
	unsigned char role[BO_CLIENTS];		/* 0 free */
	struct { unsigned short op; unsigned char cl; } pend[BO_PEND];
	unsigned char npend;
	struct { unsigned short h; unsigned char mask, in; } conn[BO_CONNS];
					/* mask: its clients; in: a host's */
	unsigned char nconn;
	unsigned char connector;	/* started the last connection or GAP
					 * procedure, or BO_NONE */
	unsigned char scanmask;		/* clients whose scan runs */
};

void bo_init(struct bo *b);
/* A client joins: its index, or -1 when all are taken. */
int bo_add(struct bo *b, int role);
/* A client leaves (or died): the links that were its alone are given in
 * h (up to max) to be terminated; the number. */
int bo_drop(struct bo *b, int cl, unsigned short *h, int max);
/* A command packet (0x01, opcode, length, parameters) from client cl.
 * 0: send it; 1: refuse it (answer with bo_refusal): a reset of the stack
 * while another client has a link. */
int bo_cmd(struct bo *b, int cl, const unsigned char *pk, int n);
/* The command status event that refuses the packet, 7 bytes. */
void bo_refusal(const unsigned char *pk, unsigned char *ev);
/* The clients (bit cl) that get this event (0x04, code, length,
 * parameters), n bytes. */
unsigned bo_route(struct bo *b, const unsigned char *ev, int n);
/* Does client cl own any link? */
int bo_links(const struct bo *b, int cl);

#endif
