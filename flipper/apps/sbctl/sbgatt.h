/* sbgatt.h - the BLE central and GATT client for sbctl, over /dev/ble
 * (spec 16.4, R16.4.1).
 *
 * The full stack runs the host on CPU2, so ST's GAP and GATT commands (ACI,
 * the same ones `ble beep` uses) do all the work: this file only builds
 * them, waits for the events and keeps the one connection.  /dev/ble takes
 * one HCI command a write and gives one event a read (H4 packets).  No
 * malloc, no stdio; the caller's `struct sbg` is the whole state (about
 * 130 B).  Nothing is paired and nothing is kept: the devices use an open
 * GATT.
 *
 * Every wait is a poll() on the radio and, when the caller gives one, on
 * `cancelfd` (the window app's event pipe), so a key press never waits for
 * the radio: the call returns SBG_CANCEL at once.
 */
#ifndef SBGATT_H
#define SBGATT_H

#include "bleio.h"

#define SBG_NOCONN	0xFFFFu
#define SBG_CANCEL	(-2)		/* cancelfd has something to read */
#define SBG_FAIL	(-1)

#define SBG_MAXDEV	6

/* One device heard while scanning. */
struct sbg_dev {
	unsigned char addr[7];		/* type (0 public, 1 random), then the
					 * address in on-air order */
	signed char rssi;
	unsigned char model;		/* enum sb_model */
};

struct sbg {
	struct bleio io;		/* /dev/ble, or bleown (bleio.h) */
	int cancelfd;			/* or -1 */
	unsigned short conn;		/* connection handle, SBG_NOCONN */
	/* what a procedure collects */
	unsigned short vh;		/* a characteristic's value handle */
	unsigned char *rd;		/* a read's buffer */
	short rdmax, rdn;
	/* a notification */
	void (*notify)(void *ctx, unsigned handle, const unsigned char *d,
								int n);
	void *ctx;
	short evn;			/* its length */
	unsigned char pk[100];		/* the last event */
};

void sbg_init(struct sbg *g, int fd, int cancelfd);	/* a /dev/ble opened */
/* Join bleown (several programs can use Bluetooth at once; bleio.h) or,
 * without it, open /dev/ble.  role: BLEIO_CENTRAL or BLEIO_PERIPH.  0, or
 * SBG_FAIL (no stack).  Waits for a stack that is starting. */
int sbg_open(struct sbg *g, int role, int cancelfd);
int sbg_isopen(const struct sbg *g);
void sbg_close(struct sbg *g);

/* One HCI/ACI command; its status (0 fine), or SBG_FAIL, SBG_CANCEL.  The
 * parameters after the status of a command complete go to rsp. */
int sbg_cmd(struct sbg *g, unsigned op, const unsigned char *par, int n,
					unsigned char *rsp, int rmax);

/* Listen ms milliseconds for devices that advertise a name S&B uses
 * (sb_detect); at most max in d, the strongest reports kept.  The number
 * found, or SBG_FAIL / SBG_CANCEL. */
int sbg_scan(struct sbg *g, int ms, struct sbg_dev *d, int max);

/* Connect to addr (type and address as in sbg_dev) within ms.  0, or
 * SBG_FAIL / SBG_CANCEL (the attempt is stopped). */
int sbg_connect(struct sbg *g, const unsigned char *addr, int ms);
void sbg_disconnect(struct sbg *g);

/* The characteristic with this 128-bit UUID (as written in text, big
 * endian): its value handle in *vh.  0, or SBG_FAIL when it has none. */
int sbg_find(struct sbg *g, const unsigned char *uuid, unsigned *vh);
/* Write: with response waits for the device's answer.  0 or SBG_FAIL. */
int sbg_write(struct sbg *g, unsigned vh, const unsigned char *d, int len,
								int response);
/* Read: the length (at most max), or SBG_FAIL. */
int sbg_read(struct sbg *g, unsigned vh, unsigned char *out, int max);
/* Turn notifications on for the characteristic with this value handle (its
 * descriptor 0x2902 is the next handle).  0 or SBG_FAIL. */
int sbg_subscribe(struct sbg *g, unsigned vh);
/* Take the events that wait, for at most ms: notifications go to
 * g->notify.  1 when the link is still up, 0 when it has ended. */
int sbg_pump(struct sbg *g, int ms);

/* For other centrals (blekbd, #642): one event into g->pk (its length, 0
 * when none came within ms, or SBG_FAIL / SBG_CANCEL); the stack's own
 * code of a vendor event (0 for another); the common handling of an event
 * nobody else wanted (a disconnection, a notification). */
int sbg_event(struct sbg *g, int ms);
unsigned sbg_ecode(const struct sbg *g);
void sbg_generic(struct sbg *g);
/* The characteristic with this 16-bit UUID: its value handle in *vh. */
int sbg_find16(struct sbg *g, unsigned uuid, unsigned *vh);

/* Parsing, pure (tests): an LE advertising report event into d; 1 when it
 * names an S&B device, else 0. */
int sbg_adv(const unsigned char *pk, int len, struct sbg_dev *d);

#endif
