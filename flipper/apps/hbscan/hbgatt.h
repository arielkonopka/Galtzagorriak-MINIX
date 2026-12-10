/* hbgatt.h - a read-only BLE explorer over /dev/ble: scan every device,
 * list a device's GATT services and characteristics, read what may be read,
 * listen to notifications.  Built on sbctl's sbgatt.c (connect, read,
 * subscribe, pump); only the discovery is here.  It never writes a value
 * (the one write it makes is the notification switch, a descriptor, on the
 * person's request).  No malloc, no stdio.
 *
 * ST's ACI (STM32WB): 0xFD12 discover all primary services, 0xFD15 all
 * characteristics of a service; events 0x0C0A read by group type response,
 * 0x0C06 read by type response, 0x0C10 procedure complete, 0x0C11 error.
 */
#ifndef HBGATT_H
#define HBGATT_H

#include "sbgatt.h"

#define HB_MAXDEV	8
#define HB_MAXSVC	8
#define HB_MAXCHR	10
#define HB_MAXNOT	8
#define HB_VAL		20	/* bytes of a value that are kept */

struct hb_dev {
	unsigned char addr[7];		/* type, then the address on air */
	signed char rssi;
	char name[15];			/* the advertised name, cut */
	char likely;			/* the name looks like a Haier */
};

struct hb_svc {
	unsigned short start, end;
	unsigned char ul;		/* 2 or 16 */
	unsigned char uuid[16];		/* as on air (little endian) */
};

struct hb_chr {
	unsigned short h, vh;
	unsigned char props, ul;
	unsigned char uuid[16];
};

/* What the explorer reports: one service or one characteristic. */
struct hb_item {
	char chr;			/* 0 a service, 1 a characteristic */
	unsigned char ul;
	unsigned char uuid[16];
	unsigned char props;
	unsigned short handle;
	short vn;			/* length of val, -1: not read */
	unsigned char val[HB_VAL];
};

struct hb {
	struct hb_svc svc[HB_MAXSVC];
	struct hb_chr chr[HB_MAXCHR];
	unsigned short nots[HB_MAXNOT];	/* value handles that notify */
	unsigned char nnot;
	unsigned char nsvc;
	unsigned char truncated;	/* more than we keep */
};

/* An advertising report with a name or not: fills d (name "" if none).
 * 1 for a report, 0 for anything else. */
int hb_adv(const unsigned char *pk, int len, struct hb_dev *d);
/* Does a name look like a Haier / hOn appliance (or a Candy/Hoover)? */
int hb_likely(const char *name);

/* The pure parsers of one event: how many entries were added. */
int hb_parse_groups(const unsigned char *pk, int len, struct hb_svc *s,
								int have, int max);
int hb_parse_chars(const unsigned char *pk, int len, struct hb_chr *c,
								int have, int max);

/* Listen ms ms for every device with a report; at most max, the strongest
 * kept.  The number found or SBG_FAIL / SBG_CANCEL. */
int hb_scan(struct sbg *g, int ms, struct hb_dev *d, int max);

/* On a connection: list services, characteristics and what can be read; each
 * goes to emit.  0, or SBG_FAIL / SBG_CANCEL. */
int hb_explore(struct hb *h, struct sbg *g,
	       void (*emit)(void *ctx, const struct hb_item *it), void *ctx);

/* Switch on the notifications found by hb_explore and give them to
 * g->notify for ms ms.  The number switched on, or SBG_FAIL. */
int hb_listen(struct hb *h, struct sbg *g, int ms);

#endif
