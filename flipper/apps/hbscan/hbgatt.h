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

/* A characteristic that notifies or indicates. */
struct hb_not {
	unsigned short vh;
	unsigned char ul, ind;		/* ind: it indicates (needs a confirm) */
	unsigned char uuid[16];
};

struct hb {
	struct hb_svc svc[HB_MAXSVC];
	struct hb_chr chr[HB_MAXCHR];
	struct hb_not nots[HB_MAXNOT];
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

/* Text for a value of a known sensor characteristic: temperature, humidity,
 * pressure, battery (standard 0x2A6E 0x2A6F 0x2A6D 0x2A19), the health
 * thermometer's 0x2A1C / 0x2A1E, and Xiaomi's LYWSD03MMC.  The length of the
 * text in out (at most max-1, NUL ended), 0 for an unknown one. */
int hb_decode(const unsigned char *uuid, int ul, const unsigned char *v, int n,
							char *out, int max);

/* Switch on the notifications / indications found by hb_explore (a write of
 * each descriptor).  The number switched on, or SBG_FAIL. */
int hb_subscribe(struct hb *h, struct sbg *g);

/* Wait up to ms for notifications and indications (confirmed here); each goes
 * to cb.  1 when the link is up, 0 when it has ended, SBG_CANCEL when a key
 * came. */
int hb_pump(struct hb *h, struct sbg *g, int ms,
	    void (*cb)(void *ctx, const struct hb_not *nt,
		       const unsigned char *d, int n), void *ctx);

#endif
