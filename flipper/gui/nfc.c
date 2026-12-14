/* SPDX-License-Identifier: GPL-3.0-or-later
 * nfc - the stock NFC app on Galtzagorriak MINIX (spec Phase 14; issue
 * #412 item 4), a window app (spec K.8): the launcher draws, the app only
 * describes ("Pine meets modern UX": one list a screen, OK opens, Back
 * goes up, the values on the right).
 *
 *	nfc		from the launcher (NFC:nobody:@nfc:=/bin/nfc)
 *	nfc -L		the same, with the loopback cards (QEMU, no driver)
 *	nfc -t [DICT]	no screen: read both loopback cards (the Classic one
 *			with the keys of DICT), save, reload and compare;
 *			prints "nfc: N ok, M bad", exit 0 when all ok
 *	nfc -c		may this user open /dev/nfc?  0 opened, 1 not in
 *			group nfc, 2 no device (AC7.3's rule for NFC)
 *	nfc scan [-L] [DICT]  the service scanner without a screen: SELECT
 *			every AID of DICT (default: yours, else the example)
 *			and print the ones the card answers to (#451)
 *
 * Screens: Read (poll, identify, MIFARE Classic keys from the streaming
 * dictionary, read, Save), Detect reader (a stub until /dev/nfc can
 * listen, Phase 13), Saved (the .nfc files in /home/flipper/nfc: Info,
 * Delete), Extra actions (MIFARE Classic keys: the dictionaries and how
 * many keys they hold), Add manually (type and UID, saved as a blank
 * card) and Scan services (#451: which applications an ISO 14443-4 card
 * answers SELECT for, from a dictionary file read a line at a time;
 * nothing but SELECT is sent).  Read shows a Type 4 Tag's NDEF record.  The reader side is libnfc (src/lib/libnfc) on one nfc_xfer: the
 * /dev/nfc ioctls (<minix/nfc.h>, driver lane:local) or nfcloop.c.
 *
 * /dev/nfc is group nfc (14); nfc is set-gid nfc and opens it only for a
 * member, then drops the group (as infrared, AC7.3).  No kernel change.
 *
 * RAM (AC14.3, at most 35 KB at the peak): the card (nfc_device_t, 5.3 KB)
 * and the keys found (0.6 KB) are malloc'd for a read or a file and freed
 * after; the loopback cards 1.6 KB only with -L; stdio's buffers while a
 * file or dictionary is read.  The whole image is data + bss + CHMEM_nfc
 * (m2test checks a_total).
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/nfc.h>
#include "gm.h"
#include "nfc_xfer.h"
#include "t2t_listen.h"
#include "nfc_file.h"
#include "nfc_poller.h"
#include "mf_attack.h"
#include "nfcloop.h"
#include "iso_dep.h"
#include "aid_scan.h"
#include "t4t.h"
#include "nfc_write.h"

#define HOME	"/home/flipper"
#define NFCDIR	HOME "/nfc"
#define DEV_NFC	"/dev/nfc"
#define PATHMAX	128
#define NAMEMAX	24
#define AID_EXAMPLE	"/usr/share/nfc/aid_scan.nfc"	/* base package */
#define T4NOTE	48

static int loopback;			/* -L, -t */
static int nfcfd = -1;			/* /dev/nfc */
static int devwhy;			/* 1 not a member, 2 no device */
static struct nfcloop *lb;		/* -L: the cards */
static int lbnext = NFCLOOP_MFC1K;	/* -L: the card the next Read finds */
static nfc_xfer_t xf;
static nfc_device_t *card;		/* the card read or opened */
static int keys_a, keys_b, nblk;	/* what the last read found */
static const char *dictnote;		/* "no dictionary" note, or NULL */
static const char *dict_t;		/* -t DICT */
static char *t4note;			/* a Type 4 Tag's NDEF (malloc'd) */
static aid_scan_t *scan;		/* the last scan (malloc'd) */
static const char *scandict;		/* the dictionary it used */
static char file[PATHMAX];		/* the saved file shown */
static char top;			/* window on top: m r s f c n x k a */
static char wnote;			/* the note on top: 1 a write result, 2 from Write settings */
/* Add manually */
static int add_type;			/* 0 Classic 1K, 1 NTAG215 */
static char add_uid[21] = "04A1B2C3D4E5F6";
static char add_name[NAMEMAX + 1] = "Manual";
/* Edit (#569): the opened file's card stays in `card' while it is edited */
#define EPAGE	12			/* rows of the Edit list a page */
#define ETEXT	48			/* Text / Link: characters at most */
static int ed_first, ed_grp;		/* the list's page, the group open */
static char ed_txt[ETEXT + 1], ed_uri[ETEXT + 1];
static char ed_done;			/* the last Text/Link: 1 put, 2 too long */

/* Writing a card (Write settings, kept in WRCONF): block 0 on magic cards,
 * the sector trailers, and the password a copied NTAG gets (t2t_pwd). */
#define EVSIZE	128			/* main's event buffer */
#define WRCONF	NFCDIR "/write.conf"
static int wr_force;			/* nfc -w FILE -f: see mf_wopts.force */
static int wr_b0 = 1;			/* 0 keep the card's UID, 1 magic cards */
static int wr_trl = 1;			/* 0 keep the card's keys, 1 copy them */
static int wr_pw = T2T_RANDOM;		/* enum t2t_mode */
static char wr_own[9] = "";		/* own password, 8 hex digits */
static unsigned long wr_idx;		/* dictionary line, 1 based on screen */

/* ---- group "nfc" (as infrared's ir_member, AC7.3) ---- */

static int field(const char *line, int f, char *out, int osz)
{
	int n = 0;

	while (f > 0 && *line) if (*line++ == ':') f--;
	if (f > 0) return -1;
	while (*line && *line != ':' && *line != '\n' && n < osz - 1)
		out[n++] = *line++;
	out[n] = 0;
	return 0;
}

static int nfc_member(void)
{
	char line[128], name[16], v[96], sb[128], *p;
	FILE *fp;
	long gid = -1;
	uid_t uid = getuid();
	int in = 0;

	if (uid == 0) return 1;
	name[0] = 0;
	if ((fp = fopen("/etc/passwd", "r")) != NULL) {
		setvbuf(fp, sb, _IOFBF, sizeof sb);
		while (fgets(line, sizeof line, fp))
			if (field(line, 2, v, sizeof v) == 0
				&& atol(v) == (long) uid) {
				field(line, 0, name, sizeof name);
				break;
			}
		fclose(fp);
	}
	if ((fp = fopen("/etc/group", "r")) == NULL) return 0;
	setvbuf(fp, sb, _IOFBF, sizeof sb);
	while (fgets(line, sizeof line, fp)) {
		if (field(line, 0, v, sizeof v) || strcmp(v, "nfc")) continue;
		field(line, 2, v, sizeof v);
		gid = atol(v);
		field(line, 3, v, sizeof v);
		for (p = strtok(v, ", \n"); p && name[0]; p = strtok(NULL, ", \n"))
			if (!strcmp(p, name)) in = 1;
		break;
	}
	fclose(fp);
	return in || (gid >= 0 && (long) getgid() == gid);
}

/* ---- the transceiver: /dev/nfc or the loopback ---- */

static int dev_xfer(void *ctx, const uint8_t *tx, size_t tx_bits,
		    uint8_t *rx, size_t rx_room, size_t *rx_bits,
		    uint32_t fwt, uint32_t flags)
{
	struct nfc_xfer_io io;

	(void) ctx;
	io.tx = (void *) tx;
	io.rx = rx;
	io.tx_bits = (unsigned) tx_bits;
	io.rx_bits = (unsigned) rx_room;
	io.fwt = fwt;
	io.flags = flags;
	if (ioctl(nfcfd, NFCIOCXFER, &io) < 0)
		return errno == EIO ? NFC_ERR_IO : NFC_ERR_TIMEOUT;
	*rx_bits = io.rx_bits;
	return NFC_OK;
}

static int dev_field(void *ctx, int on, uint32_t tech)
{
	int v = on ? (int) tech : 0;

	(void) ctx;
	return ioctl(nfcfd, NFCIOCFIELD, &v) < 0 ? NFC_ERR_IO : NFC_OK;
}

/* The library's guard times (field off before a fresh poll, after the gen1a
 * probe): until #556's bench they were no-ops here, so the field went off and
 * on at once and a CUID tag, never reset, answered every authentication
 * after the probe with a NAK.  In whole milliseconds, rounded up. */
static void dev_delay(void *ctx, uint32_t us)
{
	(void) ctx;
	(void) poll(NULL, 0, (int) ((us + 999) / 1000));
}

/* Open /dev/nfc as the user may, then drop the group "nfc" for good. */
static void nfc_open(void)
{
	if (!loopback) {
		if (!nfc_member()) devwhy = 1;
		else if ((nfcfd = open(DEV_NFC, O_RDWR)) < 0) devwhy = 2;
	}
	if (getegid() != getgid() && setgid(getgid()) < 0) exit(1);
	if (loopback) {
		if ((lb = nfcloop_new()) == NULL) exit(1);
		nfcloop_xfer(lb, &xf);
	} else if (nfcfd >= 0) {
		memset(&xf, 0, sizeof xf);
		xf.transceive = dev_xfer;
		xf.field = dev_field;
		xf.delay_us = dev_delay;
	}
}

static int have_reader(void)
{
	return loopback || nfcfd >= 0;
}

/* ---- small things ---- */

static void hex(char *out, const uint8_t *p, int n)
{
	static const char h[] = "0123456789ABCDEF";
	int i;

	for (i = 0; i < n; i++) {
		out[2 * i] = h[p[i] >> 4];
		out[2 * i + 1] = h[p[i] & 15];
	}
	out[2 * n] = 0;
}

static int unhex(const char *s, uint8_t *out, int max)
{
	int n = 0, v, i;

	while (*s && n < max) {
		for (v = 0, i = 0; i < 2; i++, s++) {
			int c = *s;

			if (c >= '0' && c <= '9') c -= '0';
			else if (c >= 'a' && c <= 'f') c -= 'a' - 10;
			else if (c >= 'A' && c <= 'F') c -= 'A' - 10;
			else return -1;
			v = v << 4 | c;
		}
		out[n++] = (uint8_t) v;
	}
	return *s ? -1 : n;
}

static const char *base(const char *p)
{
	const char *s = strrchr(p, '/');

	return s ? s + 1 : p;
}

static const char *type_name(const nfc_device_t *d)
{
	switch (d->type) {
	case NFC_DEV_MF_CLASSIC:
		return d->mfc.type == MF_TYPE_4K ? "MIFARE Classic 4K"
			: d->mfc.type == MF_TYPE_MINI ? "MIFARE Mini"
			: "MIFARE Classic 1K";
	case NFC_DEV_MF_ULTRALIGHT:
		return d->ul_subtype[0] ? d->ul_subtype : "Ultralight";
	case NFC_DEV_ISO14443_3A:
		return d->sak & 0x20 ? "ISO14443-4A" : "ISO14443-3A";
	default: return "Unknown";
	}
}

static int card_new(void)
{
	if (card == NULL && (card = malloc(sizeof *card)) == NULL) return -1;
	memset(card, 0, sizeof *card);
	return 0;
}

static void card_free(void)
{
	free(card);
	card = NULL;
	free(t4note);
	t4note = NULL;
}

/* An ISO 14443-4 card (SAK bit 0x20): RATS, then its NDEF message if it
 * is a Type 4 Tag, summed up in t4note.  Read only. */
static void read_t4(void)
{
	iso_dep_t *d = malloc(sizeof *d);
	t4t_t *t = malloc(sizeof *t);
	int r;

	t4note = malloc(T4NOTE);
	if (d == NULL || t == NULL || t4note == NULL) goto out;
	strcpy(t4note, "no ATS");
	if (iso_dep_activate(d, &xf) != NFC_OK) goto out;
	r = t4t_read(d, t);
	if (r == NFC_OK) {
		t4t_ndef_summary(t->ndef, t->got, t4note, T4NOTE);
		nblk = t->nlen;
	} else
		strcpy(t4note, r == NFC_ERR_NOTSUP ? "No NDEF application"
		       : "NDEF read failed");
	iso_dep_deselect(d);
out:
	free(d);
	free(t);
}

/* ---- progress while the key dictionaries are tried ----
 * The user (2026-12-01): an old ticket whose keys are in no dictionary kept
 * the screen still for a long time, as if the Flipper hung.  Every 16 keys
 * a window: keys tried, sector keys found; Back stops the search, and what
 * was found so far is read and shown. */
static char *evp;			/* main's event buffer (gm_wait, gm_event) */
static long pg_keys, pg_last;		/* keys of the earlier dictionaries */
static int pg_stop, pg_close;

static int key_progress(void *ctx, long keys, const mf_found_t *f)
{
	char l[32], *fl[GM_FIELDS];
	int s, n = 0;

	(void) ctx;
	if (pg_stop) return 1;
	if (keys < pg_last) pg_keys += pg_last;	/* the next dictionary */
	pg_last = keys;
	for (s = 0; s < f->sectors; s++) n += f->have_a[s] + f->have_b[s];
	gm_win("kprog", "list", "Trying keys", 0, 0);
	sprintf(l, "Keys tried: %ld", pg_keys + keys);
	gm_line(l);
	sprintf(l, "Found: %d/%d", n, 2 * f->sectors);
	gm_line(l);
	gm_line("Back stops");
	gm_show();
	while (!pg_stop && gm_wait(evp, 0))
		switch (gm_event(evp, EVSIZE, fl, GM_FIELDS)) {
		case GM_BACK: pg_stop = 1; break;
		case GM_CLOSE: pg_stop = pg_close = 1; break;
		default: break;		/* redraw: the next one comes anyway */
		}
	return pg_stop;
}

static void progress_on(void)
{
	pg_keys = pg_last = 0;
	pg_stop = pg_close = 0;
	mf_attack_progress = key_progress;
}

static void progress_off(void)
{
	mf_attack_progress = NULL;
	if (pg_close) exit(0);		/* the desktop closed us meanwhile */
}

/* ---- reading a card ---- */

/* Poll, identify and read into card.  0, or -1 (no card). */
static int do_read(const char *dict)
{
	mf_found_t *f;
	long k = -1;
	int s;
	uint32_t uid;

	keys_a = keys_b = nblk = 0;
	dictnote = NULL;
	if (card_new() < 0) return -1;
	if (lb) {
		nfcloop_card(lb, lbnext);
		lbnext = lbnext == NFCLOOP_MFC1K ? NFCLOOP_NTAG215
			: lbnext == NFCLOOP_NTAG215 ? NFCLOOP_T4T : NFCLOOP_MFC1K;
	}
	(void) nfc_field(&xf, 1, NFC_TECH_A);
	if (nfc_poll_identify(&xf, card) != NFC_OK) {
		(void) nfc_field(&xf, 0, 0);
		card_free();
		return -1;
	}
	if (card->type == NFC_DEV_MF_ULTRALIGHT) {
		if (nfc_poll_read_ul(&xf, card) == NFC_OK) nblk = card->ul_pages;
	} else if (card->type == NFC_DEV_ISO14443_3A && (card->sak & 0x20)) {
		read_t4();
	} else if (card->type == NFC_DEV_MF_CLASSIC
		   && (f = malloc(sizeof *f)) != NULL) {
		mf_found_init(f, card->mfc.type);
		uid = (uint32_t) card->uid[0] << 24 | (uint32_t) card->uid[1] << 16
			| (uint32_t) card->uid[2] << 8 | card->uid[3];
		if (card->uid_len == 7)		/* the last 4 bytes, as stock */
			uid = (uint32_t) card->uid[3] << 24
				| (uint32_t) card->uid[4] << 16
				| (uint32_t) card->uid[5] << 8 | card->uid[6];
		if (dict) k = mf_attack_dict(&xf, uid, f, dict);
		else {
			long a = mf_attack_dict(&xf, uid, f, MF_DICT_USER);
			long b = mf_found_complete(f) ? 0
				: mf_attack_dict(&xf, uid, f, MF_DICT_SYS);

			k = a < 0 && b < 0 ? -1 : (a > 0 ? a : 0) + (b > 0 ? b : 0);
		}
		if (k < 0) dictnote = "No key dictionary";
		for (s = 0; s < f->sectors; s++) {
			keys_a += f->have_a[s];
			keys_b += f->have_b[s];
		}
		nblk = nfc_poll_read_mfc(&xf, card, f);
		free(f);
	}
	(void) nfc_field(&xf, 0, 0);
	return 0;
}

/* Save card as NFCDIR/<name>.nfc (name_2, _3 ... if taken). */
static int do_save(const char *name, char *out)
{
	int i;

	mkdir(HOME, 0755);
	mkdir(NFCDIR, 0755);
	for (i = 1; i < 100; i++) {
		if (i == 1) sprintf(out, "%s/%.24s.nfc", NFCDIR, name);
		else sprintf(out, "%s/%.24s_%d.nfc", NFCDIR, name, i);
		if (access(out, F_OK) != 0) break;
	}
	if (i == 100) return -1;
	return nfc_file_save(card, out);
}

/* The default name of a read card: its type and UID, as stock. */
static void card_name(char *out)
{
	char u[21];

	hex(u, card->uid, card->uid_len);
	sprintf(out, "%s_%s",
		card->type == NFC_DEV_MF_CLASSIC ? "MFC"
		: card->type == NFC_DEV_MF_ULTRALIGHT ? "NTAG" : "NFC", u);
}

/* ---- Add manually: a blank card from a type and a UID ---- */

static int make_card(void)
{
	uint8_t u[10];
	int n = unhex(add_uid, u, 10), b;

	if ((n != 4 && n != 7) || card_new() < 0) return -1;
	memcpy(card->uid, u, (size_t) n);
	card->uid_len = (uint8_t) n;
	if (add_type == 0) {			/* MIFARE Classic 1K */
		card->type = NFC_DEV_MF_CLASSIC;
		card->sak = 0x08;
		card->atqa[1] = n == 4 ? 0x04 : 0x44;
		card->mfc.type = MF_TYPE_1K;
		card->mfc.block_count = mf_block_count(MF_TYPE_1K);
		memcpy(card->mfc.uid, u, (size_t) n);
		card->mfc.uid_len = (uint8_t) n;
		card->mfc.sak = card->sak;
		memcpy(card->mfc.atqa, card->atqa, 2);
		memcpy(card->mfc.block[0].data, u, (size_t) n);
		if (n == 4) card->mfc.block[0].data[4] = u[0] ^ u[1] ^ u[2] ^ u[3];
		card->mfc.block[0].data[5] = 0x08;
		card->mfc.block[0].data[6] = card->atqa[1];
		for (b = 3; b < 64; b += 4) {
			uint8_t *t = card->mfc.block[b].data;

			memset(t, 0xFF, 16);
			t[6] = 0xFF; t[7] = 0x07; t[8] = 0x80; t[9] = 0x69;
		}
		card->mfc.block_read = ~(uint64_t) 0;
		return 0;
	}
	if (n != 7) { card_free(); return -1; }	/* NTAG215: 7 bytes */
	card->type = NFC_DEV_MF_ULTRALIGHT;
	card->atqa[1] = 0x44;
	strcpy(card->ul_subtype, "NTAG215");
	card->ul_pages = 135;
	card->ul_page[0][0] = u[0]; card->ul_page[0][1] = u[1];
	card->ul_page[0][2] = u[2];
	card->ul_page[0][3] = 0x88 ^ u[0] ^ u[1] ^ u[2];
	memcpy(card->ul_page[1], u + 3, 4);
	card->ul_page[2][0] = u[3] ^ u[4] ^ u[5] ^ u[6];
	card->ul_page[2][1] = 0x48;
	memcpy(card->ul_page[3], "\xE1\x10\x3E\x00", 4);
	memcpy(card->ul_page[4], "\x03\x00\xFE\x00", 4);
	memcpy(card->ul_page[130], "\x00\x00\x00\xBD", 4);
	memcpy(card->ul_page[131], "\x04\x00\x00\xFF", 4);
	memcpy(card->ul_page[132], "\x00\x05\x00\x00", 4);
	memcpy(card->ul_page[133], "\xFF\xFF\xFF\xFF", 4);
	return 0;
}

/* ---- writing a card ---- */

static void wr_load(void)
{
	char l[48];
	FILE *fp = fopen(WRCONF, "r");

	if (!fp) return;
	while (fgets(l, sizeof l, fp)) {
		if (!strncmp(l, "b0=", 3)) wr_b0 = atoi(l + 3) ? 1 : 0;
		else if (!strncmp(l, "trl=", 4)) wr_trl = atoi(l + 4) ? 1 : 0;
		else if (!strncmp(l, "pw=", 3)) {
			wr_pw = atoi(l + 3);
			if (wr_pw < 0 || wr_pw > T2T_LEGACY) wr_pw = T2T_RANDOM;
		} else if (!strncmp(l, "own=", 4)) {
			strncpy(wr_own, l + 4, 8);
			wr_own[8] = 0;
		} else if (!strncmp(l, "idx=", 4)) wr_idx = (unsigned long) atol(l + 4);
	}
	fclose(fp);
}

static void wr_save(void)
{
	FILE *fp;

	mkdir(HOME, 0755);
	mkdir(NFCDIR, 0755);
	if ((fp = fopen(WRCONF, "w")) == NULL) return;
	fprintf(fp, "b0=%d\ntrl=%d\npw=%d\nown=%s\nidx=%lu\n",
		wr_b0, wr_trl, wr_pw, wr_own, wr_idx);
	fclose(fp);
}

static int hw_rng(unsigned char *buf, int n)
{
	int fd = open("/dev/random", O_RDONLY), got = 0, r;

	if (fd < 0) return -1;
	while (got < n && (r = (int) read(fd, buf + got, (size_t) (n - got))) > 0)
		got += r;
	close(fd);
	return got == n ? 0 : -1;
}

/* Write the file in `file` to the card in the field.  0 when everything
 * went, else -1; the two lines say what happened. */
static int do_write(char **l1, char **l2)
{
	static char a[28], b[28];
	struct nfc_wreport r;
	int rc;

	*l1 = a; *l2 = b;
	a[0] = b[0] = 0;
	wr_load();
	card_free();
	if (card_new() < 0) { *l1 = "No memory"; return -1; }
	if (nfc_file_load(card, file, NULL) != 0) {
		*l1 = "Cannot read the file";
		return -1;
	}
	(void) nfc_field(&xf, 1, NFC_TECH_A);
	if (card->type == NFC_DEV_MF_CLASSIC) {
		struct mf_wopts o;
		mf_found_t *f = malloc(sizeof *f);

		if (f == NULL) { rc = NFC_ERR_IO; memset(&r, 0, sizeof r); }
		else {
			memset(&o, 0, sizeof o);
			o.uid_block = (uint8_t) wr_b0;
			o.trailers = (uint8_t) wr_trl;
			o.force = (uint8_t) wr_force;
			rc = mf_write_card(&xf, card, f, &o, &r);
			free(f);
		}
	} else if (card->type == NFC_DEV_MF_ULTRALIGHT) {
		struct mful_wopts o;
		struct t2t_cfg c;
		uint8_t own[4];

		memset(&o, 0, sizeof o);
		memset(&c, 0, sizeof c);
		c.mode = (unsigned char) wr_pw;
		c.index = wr_idx ? wr_idx - 1 : 0;
		c.rng = hw_rng;
		c.note = "copy";
		if (c.mode == T2T_OWN) {
			if (unhex(wr_own, own, 4) != 4) c.mode = 255; /* BADCFG */
			else memcpy(c.own, own, 4);
		}
		o.pwd = &c;
		rc = mful_write_card(&xf, card, &o, &r);
	} else {
		rc = NFC_WERR_TYPE;
		memset(&r, 0, sizeof r);
		*l1 = "Cannot write this type";
		*l2 = "(Classic and NTAG only)";
		(void) nfc_field(&xf, 0, 0);
		return -1;
	}
	(void) nfc_field(&xf, 0, 0);
	if (rc == 0) {
		sprintf(a, "%u written", r.written);
		if (r.pwd_set) strcpy(b, "Password set, saved");
		else if (r.uid_done) strcpy(b, "UID written");
		else if (r.magic) strcpy(b, "Magic card");
		return 0;
	}
	switch (rc) {
	case NFC_ERR_TIMEOUT: strcpy(a, "No card"); strcpy(b, "Hold it to the back"); break;
	case NFC_WERR_TYPE: strcpy(a, "Wrong card"); strcpy(b, "other type or size"); break;
	case NFC_WERR_NOKEY: strcpy(a, "No key for a sector"); strcpy(b, "see Extra: keys"); break;
	case NFC_WERR_LOCK: strcpy(a, "Card is protected"); strcpy(b, "password unknown"); break;
	case NFC_WERR_PWD: strcpy(a, "Password not set"); strcpy(b, "see Write settings"); break;
	case NFC_WERR_BAD: strcpy(a, "Unsafe block skipped"); sprintf(b, "%u ok, %u failed", r.written, r.failed); break;
	default: sprintf(a, "Write failed (%d)", rc); sprintf(b, "%u ok, %u failed", r.written, r.failed);
	}
	return -1;
}

/* ---- Format tag (the user, 2026-12-01) ----
 * The card in the field read, then written blank, keeping its own UID:
 *   Classic: data blocks zero, every trailer FFFFFFFFFFFF FF0780 69
 *   FFFFFFFFFFFF (the transport keys, in the system dictionary already);
 *   block 0 untouched.  A tag answering SAK 00 with a 4-byte UID and no
 *   Ultralight pages is taken for a CUID whose block 0 was spoiled: it is
 *   written as a 1K with a sane block 0 (its UID, a random one if that is
 *   all zeros).
 *   NTAG/Ultralight: an empty NDEF message (03 00 FE) on page 4, the other
 *   user pages zero; no password set (a protected one is opened with the
 *   password dictionary first, its protection stays).
 * What a sector or card refuses is reported as for Write to card. */
static int do_format(char **l1, char **l2)
{
	static char a[28], b[28];
	struct nfc_wreport r;
	int rc, spoiled, i;
	uint16_t k;

	*l1 = a; *l2 = b;
	a[0] = b[0] = 0;
	card_free();
	if (do_read(NULL) < 0 || card == NULL) {
		*l1 = "No card"; *l2 = "Hold it to the back";
		return -1;
	}
	spoiled = card->type == NFC_DEV_MF_ULTRALIGHT && nblk == 0
		&& card->uid_len == 4;
	(void) nfc_field(&xf, 1, NFC_TECH_A);
	if (card->type == NFC_DEV_MF_CLASSIC || spoiled) {
		struct mf_wopts o;
		mf_found_t *f = malloc(sizeof *f);
		uint8_t *p;

		if (spoiled) {
			card->type = NFC_DEV_MF_CLASSIC;
			card->mfc.type = MF_TYPE_1K;
			card->mfc.block_count = 64;
		}
		for (k = 0; k < card->mfc.block_count; k++) {
			p = card->mfc.block[k].data;
			if (k == 0) continue;
			memset(p, 0, 16);
			if (k == mf_sector_trailer(mf_block_to_sector(k))) {
				memset(p, 0xFF, 16);
				p[6] = 0xFF; p[7] = 0x07; p[8] = 0x80; p[9] = 0x69;
			}
		}
		memset(&o, 0, sizeof o);
		o.trailers = 1;
		o.all = 1;
		if (spoiled) {
			p = card->mfc.block[0].data;
			memcpy(p, card->uid, 4);
			if (!(p[0] | p[1] | p[2] | p[3]) && hw_rng(p, 4) < 0) p[0] = 0x01;
			p[4] = p[0] ^ p[1] ^ p[2] ^ p[3];
			memcpy(p + 5, "\x08\x04\x00" "bcdefghi", 11);
			o.uid_block = 1;
			o.force = 1;
		}
		if (f == NULL) { rc = NFC_ERR_IO; memset(&r, 0, sizeof r); }
		else {
			rc = mf_write_card(&xf, card, f, &o, &r);
			free(f);
		}
	} else if (card->type == NFC_DEV_MF_ULTRALIGHT) {
		struct mful_wopts o;
		struct t2t_cfg c;
		int ue = mful_user_end(card->ul_pages);

		for (i = 4; i <= ue; i++) memset(card->ul_page[i], 0, 4);
		memcpy(card->ul_page[4], "\x03\x00\xFE\x00", 4);
		memset(&o, 0, sizeof o);
		memset(&c, 0, sizeof c);
		c.mode = T2T_LEGACY;
		o.pwd = &c;
		rc = mful_write_card(&xf, card, &o, &r);
	} else {
		(void) nfc_field(&xf, 0, 0);
		*l1 = "Cannot format this type";
		*l2 = "(Classic and NTAG only)";
		return -1;
	}
	(void) nfc_field(&xf, 0, 0);
	if (rc == 0) {
		sprintf(a, "Formatted: %u written", r.written);
		if (r.uid_done) strcpy(b, "Block 0 mended");
		return 0;
	}
	sprintf(a, "Format failed (%d)", rc);
	sprintf(b, "%u ok, %u failed", r.written, r.failed);
	return -1;
}

/* ---- the service scanner (#451) ---- */

/* Your dictionary if there is one, else the example. */
static const char *scan_dict(void)
{
	return access(AID_SCAN_DICT, R_OK) == 0 ? AID_SCAN_DICT : AID_EXAMPLE;
}

/* Scan the card in the field with dict.  The aid_scan result. */
static int do_scan(const char *dict)
{
	int r;

	if (scan == NULL && (scan = malloc(sizeof *scan)) == NULL)
		return NFC_ERR_IO;
	scandict = dict;
	(void) nfc_field(&xf, 1, NFC_TECH_A);
	r = aid_scan(&xf, dict, scan, NULL, NULL);
	(void) nfc_field(&xf, 0, 0);
	return r;
}

static void scan_free(void)
{
	free(scan);
	scan = NULL;
}

/* "Visa credit/debit" "Payments" "A0000000031010" "9000": a hit's text. */
static const char *sw_text(uint16_t sw)
{
	return sw == 0x6283 ? "blocked" : "selected";
}

/* ---- windows ---- */

static void w_main(void)
{
	gm_win("main", "list", loopback ? "NFC (loopback)" : "NFC", 0, 0);
	gm_item("read", "Read", "");
	gm_item("detect", "Detect reader", "");
	gm_item("saved", "Saved", "");
	gm_item("extra", "Extra actions", "");
	gm_item("add", "Add manually", "");
	gm_item("scan", "Scan services", "");
	gm_show();
	top = 'm';
}

static void w_note(const char *title, const char *l1, const char *l2)
{
	wnote = 0;
	gm_win("note", "text", title, 0, 0);
	gm_line(l1);
	if (l2) gm_line(l2);
	gm_show();
	top = 'n';
}

static void no_reader(void)
{
	w_note("Read", devwhy == 1 ? "Not in group nfc" : "No NFC device",
	       devwhy == 1 ? "(ask root to add you)" : "/dev/nfc: driver to come");
}

/* The card's rows (read or opened); id "card" or "info". */
static void card_rows(void)
{
	char u[21], r[16];

	gm_item("i_type", "Type", type_name(card));
	hex(u, card->uid, card->uid_len);
	gm_item("i_uid", "UID", u);
	hex(u, card->atqa, 2);
	hex(r, &card->sak, 1);
	strcat(u, " ");
	strcat(u, r);
	gm_item("i_as", "ATQA SAK", u);
	if (card->type == NFC_DEV_MF_CLASSIC) {
		int s = card->mfc.block_count / 4, b, n = 0;

		if (card->mfc.type == MF_TYPE_4K) s = 40;
		for (b = 0; b < 64 && b < card->mfc.block_count; b++)
			n += (int) (card->mfc.block_read >> b & 1);
		if (top != 'f') {
			sprintf(r, "%d/%d", keys_a + keys_b, 2 * s);
			gm_item("i_keys", "Keys found", r);
		}
		sprintf(r, "%d/%d", n, card->mfc.block_count);
		gm_item("i_blk", "Blocks read", r);
	} else if (card->type == NFC_DEV_MF_ULTRALIGHT) {
		sprintf(r, "%d", card->ul_pages);
		gm_item("i_pg", "Pages", r);
	}
	if (t4note) {
		gm_item("i_ndef", "NDEF", "");
		gm_line(t4note);
	}
}

static void w_card(void)
{
	char name[NAMEMAX + 8];

	card_name(name);
	gm_win("card", "list", type_name(card), 0, 0);
	card_rows();
	if (dictnote) gm_line(dictnote);
	gm_item("save", "Save", name);
	gm_show();
	top = 'r';
}

static void w_read(void)
{
	int r;

	if (!have_reader()) { no_reader(); return; }
	progress_on();
	r = do_read(NULL);
	progress_off();
	if (r < 0) {
		w_note("Read", "No card found", "Hold a card to the back");
		return;
	}
	if (pg_stop) dictnote = "Key search stopped";
	w_card();
}

static void w_file(void);
static void w_main(void);

#define KEEP	NFCDIR "/.lastdir"	/* the folder of the last Saved file */

/* The folder of the file f (a chosen Saved file) into KEEP, so that the
 * next Saved starts there, also after the app ends; written only when it
 * changed. */
static void keep_dir(const char *f)
{
	char d[PATHMAX], k[PATHMAX], *s;

	if (strlen(f) >= sizeof d) return;
	strcpy(d, f);
	if ((s = strrchr(d, '/')) == NULL) return;
	if (s != d) *s = 0;
	else s[1] = 0;
	if (gm_dirload(KEEP, k, sizeof k, NULL) != 1 || strcmp(k, d) != 0)
		(void) gm_dirsave(KEEP, d);
}

/* Saved: the shared picker (#608), in the folder of the card just left,
 * else the one kept in NFCDIR/.lastdir, else NFCDIR; it goes into any
 * folder this app may read. */
static void w_saved(void)
{
	char p[PATHMAX], *s;
	int r;

	mkdir(HOME, 0755);
	mkdir(NFCDIR, 0755);
	if (gm_dirload(KEEP, p, sizeof p, NFCDIR) < 0) strcpy(p, NFCDIR);
	if (file[0] && (s = strrchr(file, '/')) != NULL && s != file) {
		strcpy(p, file);
		p[s - file] = 0;
	}
	file[0] = 0;
	r = gm_pick(evp, EVSIZE, p, sizeof p, "Saved", ".nfc", GM_PICK_FILE);
	if (r < 0) exit(0);
	if (r == 0) {
		w_main();
		return;
	}
	strcpy(file, p);
	keep_dir(p);
	w_file();
}

static void w_file(void)
{
	char name[NAMEMAX + 8];
	const char *err = NULL;

	strncpy(name, base(file), sizeof name - 1);
	name[sizeof name - 1] = 0;
	top = 'f';
	gm_win("file", "list", name, 0, 0);
	if (card_new() < 0 || nfc_file_load(card, file, &err) != 0) {
		gm_line("Cannot read the file");
		if (err) gm_line(err);
	} else card_rows();
	card_free();
	gm_item("wr", "Write to card", "");
	gm_item("ed", "Edit", "");
	gm_item("del", "Delete", "");
	gm_show();
}

static void w_wconfirm(void)
{
	gm_win("wrq", "confirm", "Write to card", 0, 0);
	gm_line(base(file));
	gm_line("Hold the card to the back");
	gm_action("yes", "Write");
	gm_show();
	top = 'q';
}

static void w_wset(void)
{
	char ib[8];

	wr_load();
	gm_win_live("wset", "list", "Write settings", 1);
	gm_enum("wb0", "Block 0 (UID)", wr_b0, "Keep|Magic cards");
	gm_enum("wtr", "Sector keys", wr_trl, "Keep|Copy");
	gm_enum("wpw", "NTAG password", wr_pw, "Random|Own|Previous|Dictionary|Legacy");
	gm_input("wown", "Own (8 hex)", wr_own, 8);
	sprintf(ib, "%lu", wr_idx % 10000);
	gm_input("widx", "Dict. line", wr_idx ? ib : "", 4);
	gm_item("wnew", "New password", "");
	gm_show();
	top = 'w';
}

static void w_confirm(void)
{
	gm_win("delq", "confirm", "Delete", 0, 0);
	gm_line(base(file));
	gm_action("yes", "Delete");
	gm_show();
	top = 'c';
}

static void w_extra(void)
{
	gm_win("extra", "list", "Extra actions", 0, 0);
	gm_item("keys", "MIFARE Classic keys", "");
	gm_item("wset", "Write settings", "");
	gm_item("fmt", "Format tag", "");
	gm_item("unpw", "Remove password", "");
	gm_show();
	top = 'x';
}

static void w_pconfirm(void)
{
	gm_win("pwq", "confirm", "Remove password", 0, 0);
	gm_line("NTAG: no password, as new?");
	gm_line("It stays in the dictionary");
	gm_action("yes", "Remove");
	gm_show();
	top = 'P';
}

/* ---- Remove password (the user, 2026-12-05): the NTAG in the field is
 * opened with the password dictionary and left with no protection (AUTH0
 * FF, PWD FFFFFFFF, PACK 0000); its data stays. */
static int do_unpw(char **l1, char **l2)
{
	static char a[28];
	struct nfc_wreport r;
	int rc;

	*l1 = a; *l2 = "";
	(void) nfc_field(&xf, 1, NFC_TECH_A);
	rc = mful_remove_pwd(&xf, NULL, &r);
	(void) nfc_field(&xf, 0, 0);
	switch (rc) {
	case 0: strcpy(a, r.written ? "Password removed" : "It has no password");
		return 0;
	case NFC_ERR_TIMEOUT: strcpy(a, "No card"); *l2 = "Hold it to the back"; break;
	case NFC_WERR_TYPE: strcpy(a, "Not an NTAG"); *l2 = "(no password pages)"; break;
	case NFC_WERR_LOCK: strcpy(a, "Card is protected"); *l2 = "password unknown"; break;
	default: sprintf(a, "Failed (%d)", rc);
	}
	return -1;
}

static void w_fconfirm(void)
{
	gm_win("fmtq", "confirm", "Format tag", 0, 0);
	gm_line("Erase everything on it?");
	gm_line("Classic: default keys");
	gm_action("yes", "Format");
	gm_show();
	top = 'F';
}

static void dict_row(const char *key, const char *label, const char *path)
{
	mf_dict_t d;
	char r[16];

	if (mf_dict_open(&d, path) != 0) { gm_item(key, label, "none"); return; }
	sprintf(r, "%lu keys", mf_dict_count(&d));
	mf_dict_close(&d);
	gm_item(key, label, r);
}

static void w_keys(void)
{
	gm_win("keys", "list", "MIFARE Classic keys", 0, 0);
	dict_row("sys", "System dict", MF_DICT_SYS);
	dict_row("user", "User dict", MF_DICT_USER);
	gm_line("Your lists: nfc/assets/");
	gm_show();
	top = 'k';
}

/* The services a card answered to: ATQA/SAK and ATS first, then one row
 * per service (its name; its group on the right).  OK on one tells what
 * it is. */
static void w_scan(void)
{
	char r[48], k[6];
	unsigned i;

	gm_win("scan", "list", "Services", 0, 0);
	hex(r, scan->atqa, 2);
	sprintf(r + 4, " %02X", scan->sak);
	gm_item("s_as", "ATQA SAK", r);
	hex(r, scan->ats, scan->ats_len > 10 ? 10 : scan->ats_len);
	gm_item("s_ats", "ATS", r);
	for (i = 0; i < scan->nhits && i < AID_HITS_MAX; i++) {
		sprintf(k, "h%02u", i);
		gm_item(k, scan->hit[i].e.name[0] ? scan->hit[i].e.name : "?",
			scan->hit[i].e.group);
	}
	if (scan->nhits > AID_HITS_MAX) {
		sprintf(r, "+%u more (nfc scan)", scan->nhits - AID_HITS_MAX);
		gm_line(r);
	}
	if (scan->nhits == 0) gm_line("No service answered");
	sprintf(r, "%u AIDs tried%s", scan->tried, scan->lost ? ", card lost" : "");
	gm_line(r);
	gm_show();
	top = 'S';
}

/* What a found service is: its group's line from the dictionary. */
static void w_hit(unsigned i)
{
	aid_hit_t *h = &scan->hit[i];
	char d[AID_DESC_MAX], a[2 * AID_MAX + 1], *sp;

	gm_win("hit", "text", h->e.group[0] ? h->e.group : "Service", 0, 0);
	gm_line(h->e.name);
	if (aid_dict_group_desc(scandict, h->e.group, d, sizeof d) == 0) {
		/* two lines of about 30 characters, cut at a blank */
		sp = strlen(d) > 30 ? strchr(d + 20, ' ') : NULL;
		if (sp && sp - d <= 32) { *sp = 0; gm_line(d); gm_line(sp + 1); }
		else gm_line(d);
	}
	aid_hex(a, h->e.aid, h->e.aid_len);
	gm_line(a);
	sprintf(d, "SW %04X: %s", h->sw, sw_text(h->sw));
	gm_line(d);
	gm_show();
	top = 'h';
}

static void w_scanrun(void)
{
	char sak[24];
	int r;

	if (!have_reader()) { no_reader(); return; }
	if (lb) nfcloop_card(lb, NFCLOOP_T4T);	/* -L: the Type 4 card */
	r = do_scan(scan_dict());
	if (r == AID_SCAN_NODICT)
		w_note("Scan services", "No AID dictionary", "nfc/assets/aid_scan.nfc");
	else if (r == NFC_ERR_NOTSUP) {
		sprintf(sak, "(SAK %02X: no apps)", scan->sak);
		w_note("Scan services", "Not an ISO 14443-4 card", sak);
	} else if (r != NFC_OK)
		w_note("Scan services", "No card found", "Hold a card to the back");
	else {
		w_scan();
		return;
	}
	scan_free();
}

static void w_add(void)
{
	gm_win_live("add", "list", "Add manually", 1);
	gm_enum("type", "Type", add_type, "Classic 1K|NTAG215");
	gm_input("uid", "UID (hex)", add_uid, 20);
	gm_input("name", "Name", add_name, NAMEMAX);
	gm_item("make", "Save", "");
	gm_show();
	top = 'a';
}

/* ---- Edit (#569): blocks or pages in hex, text, a link; saved as a copy
 * NAME_e.nfc, never over the file.  Classic: a group is a sector; block 0
 * (the UID) and the trailers (keys, access bits) are shown, not edited
 * (Add manually makes a UID, Write settings decides about trailers).
 * Ultralight/NTAG: a group is 4 pages from page 4; NTAG21x's last 5
 * (locks, configuration, password) are left alone. ---- */

static int ul_last(void)		/* the last user page + 1 */
{
	int n = card->ul_pages;

	if (!strncmp(card->ul_subtype, "NTAG21", 6) && n > 9) n -= 5;
	return n;
}

static int ed_groups(void)
{
	if (card->type == NFC_DEV_MF_CLASSIC)
		return mf_block_to_sector(card->mfc.block_count - 1) + 1;
	if (card->type == NFC_DEV_MF_ULTRALIGHT && ul_last() > 4)
		return (ul_last() - 4 + 3) / 4;
	return 0;
}

/* Group g: its first block/page and how many. */
static int ed_span(int g, int *n)
{
	if (card->type == NFC_DEV_MF_CLASSIC) {
		*n = g < 32 ? 4 : 16;
		return g < 32 ? 4 * g : 128 + 16 * (g - 32);
	}
	*n = ul_last() - (4 + 4 * g);
	if (*n > 4) *n = 4;
	return 4 + 4 * g;
}

static void ed_key(char *k, int i)		/* "12" */
{
	sprintf(k, "%d", i);
}

static void w_edit(int first)
{
	char k[8], l[16], r[12];
	int all = ed_groups() + 3, i, n, b;

	if (first < 0 || first >= all) first = 0;
	ed_first = first;
	top = 'e';
	gm_win("edit", "list", "Edit", all, first);
	for (i = first; i < all && i < first + EPAGE; i++) {
		ed_key(k, i);
		if (i == 0) { gm_item(k, "Save as copy", "_e.nfc"); continue; }
		if (i == 1) {
			gm_item(k, card->type == NFC_DEV_MF_CLASSIC ? "Text"
				: "Text (NDEF)", "");
			continue;
		}
		if (i == 2) {
			gm_item(k, "Link (NDEF)", card->type ==
				NFC_DEV_MF_ULTRALIGHT ? "" : "NTAG only");
			continue;
		}
		b = ed_span(i - 3, &n);
		if (card->type == NFC_DEV_MF_CLASSIC) {
			sprintf(l, "Sector %d", i - 3);
			hex(r, card->mfc.block[b].data, 4);
		} else {
			sprintf(l, "Pages %d-%d", b, b + n - 1);
			hex(r, card->ul_page[b], 4);
		}
		gm_item(k, l, r);
	}
	gm_show();
}

static void w_grp(int g)
{
	char k[8], l[16], v[33];
	int n, b, i;

	ed_grp = g;
	top = 'g';
	b = ed_span(g, &n);
	sprintf(l, card->type == NFC_DEV_MF_CLASSIC ? "Sector %d" : "Pages %d+",
		card->type == NFC_DEV_MF_CLASSIC ? g : b);
	gm_win_live("grp", "list", l, 1);
	for (i = b; i < b + n; i++) {
		sprintf(k, "b%d", i);
		if (card->type == NFC_DEV_MF_CLASSIC) {
			hex(v, card->mfc.block[i].data, 16);
			sprintf(l, "Block %d", i);
			if (i == 0 || i == mf_sector_trailer(g)) {
				gm_item(k, l, i ? "trailer" : "UID");
				continue;
			}
			gm_input(k, l, v, 32);
		} else {
			hex(v, card->ul_page[i], 4);
			sprintf(l, "Page %d", i);
			gm_input(k, l, v, 8);
		}
	}
	gm_show();
}

/* A block/page typed in hex: kept only when it is whole and editable. */
static void ed_set(int i, const char *v)
{
	uint8_t d[16];

	if (card->type == NFC_DEV_MF_CLASSIC) {
		if (i <= 0 || i >= card->mfc.block_count
		    || i == mf_sector_trailer(mf_block_to_sector(i))
		    || unhex(v, d, 16) != 16) return;
		memcpy(card->mfc.block[i].data, d, 16);
		if (i < 64) card->mfc.block_read |= (uint64_t) 1 << i;
	} else if (i >= 4 && i < ul_last() && unhex(v, d, 4) == 4)
		memcpy(card->ul_page[i], d, 4);
}

/* Text on a Classic: ASCII into the data blocks from block 1 (no block
 * 0, no trailer), the last one padded with spaces. */
static int ed_text_mfc(const char *t)
{
	int n = (int) strlen(t), b, k;

	for (b = 1; n > 0 && b < card->mfc.block_count; b++) {
		if (b == mf_sector_trailer(mf_block_to_sector(b))) continue;
		k = n < 16 ? n : 16;
		memset(card->mfc.block[b].data, ' ', 16);
		memcpy(card->mfc.block[b].data, t, (size_t) k);
		t += k;
		n -= k;
	}
	return n > 0 ? -1 : 0;
}

/* An NDEF message of one short record (text "en", or a URI with no
 * prefix code) in a TLV from page 4, then the terminator TLV. */
static int ed_ndef(const char *t, int uri)
{
	uint8_t m[ETEXT + 16];
	int n = (int) strlen(t), pl = n + (uri ? 1 : 3), len = pl + 4, i = 0;

	m[i++] = 0x03; m[i++] = (uint8_t) len;
	m[i++] = 0xD1; m[i++] = 0x01; m[i++] = (uint8_t) pl;
	m[i++] = uri ? 'U' : 'T';
	if (uri) m[i++] = 0x00;
	else { m[i++] = 0x02; m[i++] = 'e'; m[i++] = 'n'; }
	memcpy(m + i, t, (size_t) n);
	i += n;
	m[i++] = 0xFE;
	if (4 + (i + 3) / 4 > ul_last()) return -1;
	memset(card->ul_page[4], 0, (size_t) ((i + 3) / 4 * 4));
	memcpy(card->ul_page[4], m, (size_t) i);
	return 0;
}

static void w_etext(int uri)
{
	top = uri ? 'u' : 't';
	gm_win_live(uri ? "eu" : "et", "list", uri ? "Link" : "Text", 1);
	gm_input("v", uri ? "Link" : "Text", uri ? ed_uri : ed_txt, ETEXT);
	gm_item("put", "Put into the card", "");
	if (ed_done == 1) gm_line("Done: Save as copy keeps it");
	else if (ed_done == 2) gm_line("Too long for this card");
	else gm_line(uri ? "e.g. https://example.org" : "ASCII");
	gm_show();
}

static void ed_save(void)
{
	char n[NAMEMAX + 4], p[PATHMAX], *d;

	strncpy(n, base(file), NAMEMAX);
	n[NAMEMAX] = 0;
	if ((d = strstr(n, ".nfc")) != NULL) *d = 0;
	n[NAMEMAX - 2] = 0;
	strcat(n, "_e");
	if (do_save(n, p) == 0) w_note("Saved", base(p), "Write it from Saved");
	else w_note("Save", "Cannot save in", NFCDIR);
	wnote = 3;
}

static void w_editopen(void)
{
	const char *err = NULL;

	if (card_new() < 0 || nfc_file_load(card, file, &err) != 0
	    || ed_groups() == 0) {
		card_free();
		w_note("Edit", "Cannot edit this file", err);
		return;
	}
	ed_done = 0;
	w_edit(0);
}

static void redraw(void)
{
	switch (top) {
	case 'f': case 'c': w_file(); break;
	case 'x': w_extra(); break;
	case 'w': w_wset(); break;
	case 'q': w_wconfirm(); break;
	case 'F': w_fconfirm(); break;
	case 'P': w_pconfirm(); break;
	case 'k': w_keys(); break;
	case 'a': w_add(); break;
	case 'e': if (card) { w_edit(ed_first); break; } w_main(); break;
	case 'g': if (card) { w_grp(ed_grp); break; } w_main(); break;
	case 't': case 'u': if (card) { w_etext(top == 'u'); break; }
		w_main(); break;
	case 'S': case 'h': if (scan) { w_scan(); break; } w_main(); break;
	case 'r': if (card) { w_card(); break; } /* FALLTHROUGH */
	default: w_main();
	}
}

/* ---- events ---- */

static void ok(const char *win, const char *key)
{
	char p[PATHMAX], name[PATHMAX];

	if (!strcmp(win, "main")) {
		if (!strcmp(key, "read")) w_read();
		else if (!strcmp(key, "detect"))
			w_note("Detect reader", "Needs /dev/nfc to listen",
			       "(the driver, Phase 13)");
		else if (!strcmp(key, "saved")) w_saved();
		else if (!strcmp(key, "extra")) w_extra();
		else if (!strcmp(key, "add")) w_add();
		else if (!strcmp(key, "scan")) w_scanrun();
		else gm_busy(0);
	} else if (!strcmp(win, "scan") && key[0] == 'h' && scan
		   && (unsigned) atoi(key + 1) < scan->nhits
		   && atoi(key + 1) < AID_HITS_MAX) {
		w_hit((unsigned) atoi(key + 1));
	} else if (!strcmp(win, "card") && !strcmp(key, "save") && card) {
		card_name(name);
		if (do_save(name, p) == 0) w_note("Saved", base(p), NULL);
		else w_note("Save", "Cannot save in", NFCDIR);
	} else if (!strcmp(win, "file") && !strcmp(key, "wr")) w_wconfirm();
	else if (!strcmp(win, "file") && !strcmp(key, "ed")) w_editopen();
	else if (!strcmp(win, "edit") && card) {
		int i = atoi(key);

		if (i == 0) ed_save();
		else if (i == 1 || (i == 2 && card->type == NFC_DEV_MF_ULTRALIGHT)) {
			ed_done = 0;
			w_etext(i == 2);
		} else if (i >= 3 && i - 3 < ed_groups()) w_grp(i - 3);
		else gm_busy(0);
	} else if ((!strcmp(win, "et") || !strcmp(win, "eu")) && card
		   && !strcmp(key, "put")) {
		int r;

		if (win[1] == 'u') r = ed_ndef(ed_uri, 1);
		else if (card->type == NFC_DEV_MF_CLASSIC) r = ed_text_mfc(ed_txt);
		else r = ed_ndef(ed_txt, 0);
		ed_done = r < 0 ? 2 : 1;
		w_etext(win[1] == 'u');
	}
	else if (!strcmp(win, "wrq") && !strcmp(key, "yes")) {
		char *l1, *l2;

		if (!have_reader()) { no_reader(); return; }
		progress_on();
		do_write(&l1, &l2);
		progress_off();
		card_free();
		w_note("Write", l1, l2[0] ? l2 : NULL);
		wnote = 1;
	} else if (!strcmp(win, "extra") && !strcmp(key, "unpw")) w_pconfirm();
	else if (!strcmp(win, "pwq") && !strcmp(key, "yes")) {
		char *l1, *l2;

		if (!have_reader()) { no_reader(); return; }
		progress_on();
		do_unpw(&l1, &l2);
		progress_off();
		w_note("Remove password", l1, l2[0] ? l2 : NULL);
	} else if (!strcmp(win, "extra") && !strcmp(key, "fmt")) w_fconfirm();
	else if (!strcmp(win, "fmtq") && !strcmp(key, "yes")) {
		char *l1, *l2;

		if (!have_reader()) { no_reader(); return; }
		progress_on();
		do_format(&l1, &l2);
		progress_off();
		card_free();
		wnote = 0;
		w_note("Format tag", l1, l2[0] ? l2 : NULL);
	} else if (!strcmp(win, "extra") && !strcmp(key, "wset")) w_wset();
	else if (!strcmp(win, "wset") && !strcmp(key, "wnew")) {
		/* on request: a new random password, in the dictionary first,
		 * then Previous for the copies that follow (user, 2026-12-05) */
		struct t2t_cfg c;
		unsigned char pw[4];
		static char hx[9];

		memset(&c, 0, sizeof c);
		c.rng = hw_rng;
		if (t2t_pwd_new(&c, pw) != T2T_OK) {
			w_note("New password", "Cannot save it in", "assets/t2t_pwd_user.nfc");
		} else {
			sprintf(hx, "%02X%02X%02X%02X", pw[0], pw[1], pw[2], pw[3]);
			wr_pw = T2T_PREVIOUS;
			wr_save();
			w_note("New password", hx, "saved; mode: Previous");
		}
		wnote = 2;
	}
	else if (!strcmp(win, "file") && !strcmp(key, "del")) w_confirm();
	else if (!strcmp(win, "delq") && !strcmp(key, "yes")) {
		(void) unlink(file);
		w_saved();
	} else if (!strcmp(win, "extra") && !strcmp(key, "keys")) w_keys();
	else if (!strcmp(win, "add") && !strcmp(key, "make")) {
		if (make_card() < 0) {
			w_note("Add manually", "UID: 4 or 7 bytes in hex",
			       "(NTAG215: 7)");
			return;
		}
		if (do_save(add_name[0] ? add_name : "Manual", p) == 0)
			w_note("Saved", base(p), NULL);
		else w_note("Save", "Cannot save in", NFCDIR);
		card_free();
	} else gm_busy(0);
}

static void submit(char **f)
{
	char *k, *v;
	int i;

	for (i = 2; i < GM_FIELDS && f[i] != NULL; i++) {
		k = gm_kv(f[i], &v);
		if (!strcmp(k, "wb0")) wr_b0 = atoi(v) ? 1 : 0;
		else if (!strcmp(k, "wtr")) wr_trl = atoi(v) ? 1 : 0;
		else if (!strcmp(k, "wpw")) {
			wr_pw = atoi(v);
			if (wr_pw < 0 || wr_pw > T2T_LEGACY) wr_pw = T2T_RANDOM;
		} else if (!strcmp(k, "wown")) {
			strncpy(wr_own, v, 8);
			wr_own[8] = 0;
		} else if (!strcmp(k, "widx")) wr_idx = (unsigned long) atol(v);
		else if (top == 'g' && k[0] == 'b' && card) ed_set(atoi(k + 1), v);
		else if ((top == 't' || top == 'u') && !strcmp(k, "v")) {
			char *d = top == 'u' ? ed_uri : ed_txt;

			strncpy(d, v, ETEXT);
			d[ETEXT] = 0;
			ed_done = 0;
		}
		else if (!strcmp(k, "type")) add_type = atoi(v) ? 1 : 0;
		else if (!strcmp(k, "uid")) {
			strncpy(add_uid, v, sizeof add_uid - 1);
			add_uid[sizeof add_uid - 1] = 0;
		} else if (!strcmp(k, "name") && !strchr(v, '/') && v[0] != '.') {
			strncpy(add_name, v, NAMEMAX);
			add_name[NAMEMAX] = 0;
		}
	}
	if (top == 'w') wr_save();
}

static void back(const char *win)
{
	if (!strcmp(win, "card")) { card_free(); top = 'm'; }
	else if (!strcmp(win, "file")) {
		top = 'm';
		if (file[0]) w_saved();
	}
	else if (!strcmp(win, "delq")) top = 'f';
	else if (!strcmp(win, "edit")) { card_free(); top = 'f'; }
	else if (!strcmp(win, "grp") || !strcmp(win, "et") || !strcmp(win, "eu"))
		top = 'e';
	else if (!strcmp(win, "keys") || !strcmp(win, "wset")) top = 'x';
	else if (!strcmp(win, "wrq")) top = 'f';
	else if (!strcmp(win, "fmtq") || !strcmp(win, "pwq")) top = 'x';
	else if (!strcmp(win, "hit")) top = 'S';
	else if (!strcmp(win, "scan")) { scan_free(); top = 'm'; }
	else if (!strcmp(win, "note") && wnote == 3) { wnote = 0; top = 'e'; }
	else if (!strcmp(win, "note"))
		top = wnote == 2 ? 'w' : wnote ? 'f' : card ? 'r' : 'm';
	else top = 'm';
}

/* ---- nfc scan: the scanner without a screen ---- */

static int cli_scan(const char *dict)
{
	char a[2 * AID_MAX + 1], u[21];
	unsigned i;
	int r;

	if (!have_reader()) {
		printf("nfc scan: %s\n", devwhy == 1 ? "not in group nfc"
		       : "no /dev/nfc");
		return 1;
	}
	if (lb) nfcloop_card(lb, NFCLOOP_T4T);
	r = do_scan(dict);
	if (r == AID_SCAN_NODICT) {
		printf("nfc scan: no dictionary %s\n", dict);
		return 1;
	}
	if (r != NFC_OK && r != NFC_ERR_NOTSUP) {
		printf("nfc scan: no card\n");
		return 1;
	}
	hex(u, scan->uid, scan->uid_len);
	printf("UID %s ATQA %02X%02X SAK %02X\n", u, scan->atqa[0],
	       scan->atqa[1], scan->sak);
	if (r == NFC_ERR_NOTSUP) {
		printf("nfc scan: not an ISO 14443-4 card\n");
		return 1;
	}
	hex(a, scan->ats, scan->ats_len);
	printf("ATS %s\n", a);
	for (i = 0; i < scan->nhits && i < AID_HITS_MAX; i++) {
		aid_hex(a, scan->hit[i].e.aid, scan->hit[i].e.aid_len);
		printf("%-12s %-32s %04X %s\n", scan->hit[i].e.group, a,
		       scan->hit[i].sw, scan->hit[i].e.name);
	}
	printf("nfc scan: %u AIDs tried, %u answered%s (%s)\n", scan->tried,
	       scan->nhits, scan->lost ? ", card lost" : "", dict);
	scan_free();
	return 0;
}

/* ---- nfc -t: the flow without a screen ---- */

static int nok, nbad;

static void t_check(int c, const char *what)
{
	printf("%s %s\n", c ? "ok  " : "BAD ", what);
	if (c) nok++; else nbad++;
}

static int selftest(void)
{
	static const char tmp[] = "/tmp/nfct.nfc";
	nfc_device_t *d2;
	const char *err = NULL;
	char *brk0 = sbrk(0);
	int r;

	r = do_read(dict_t);
	t_check(r == 0 && card->type == NFC_DEV_MF_CLASSIC
		&& card->mfc.type == MF_TYPE_1K && card->uid_len == 4,
		"loopback: MIFARE Classic 1K identified");
	t_check(r == 0 && keys_a == 16 && keys_b == 0,
		"Classic: key A of all 16 sectors from the dictionary, no key B");
	t_check(r == 0 && nblk == 64 && card->mfc.block[5].data[3] == 5 * 16 + 3,
		"Classic: 64 blocks read and decrypted");
	t_check(r == 0 && nfc_file_save(card, tmp) == 0,
		"Classic: saved as a .nfc file");
	if (r == 0 && (d2 = malloc(sizeof *d2)) != NULL) {
		t_check(nfc_file_load(d2, tmp, &err) == 0
			&& memcmp(d2->mfc.block, card->mfc.block, 64 * 16) == 0
			&& memcmp(d2->uid, card->uid, 4) == 0,
			"Classic: the file reads back the same");
		free(d2);
	}
	r = do_read(dict_t);
	t_check(r == 0 && card->type == NFC_DEV_MF_ULTRALIGHT
		&& !strcmp(card->ul_subtype, "NTAG215") && card->uid_len == 7,
		"loopback: NTAG215 identified (7-byte UID)");
	t_check(r == 0 && nblk == 135 && card->ul_page[3][0] == 0xE1,
		"NTAG215: 135 pages read");
	r = do_read(dict_t);
	t_check(r == 0 && card->type == NFC_DEV_ISO14443_3A
		&& card->sak == 0x20 && card->uid_len == 7,
		"loopback: ISO 14443-4A card identified (SAK 20)");
	t_check(r == 0 && t4note
		&& !strcmp(t4note, "URI https://example.org/minix/t"),
		"Type 4 Tag: NDEF URI read");
	{
		static const char sd[] = "/tmp/nfcscan.txt";
		FILE *fp = fopen(sd, "w");

		if (fp) {
			fputs("[Payments] Bank cards\nA0000000031010 Visa\n"
			      "A0000000041010 Mastercard\n[Access] Keys\n"
			      "A0000006472F0001 FIDO U2F\nzz bad line\n", fp);
			fclose(fp);
		}
		r = do_scan(sd);
		t_check(r == NFC_OK && scan->tried == 3 && scan->nhits == 2
			&& !strcmp(scan->hit[0].e.name, "Visa")
			&& !strcmp(scan->hit[1].e.group, "Access")
			&& scan->bad_lines == 1 && scan->ats_len == 5,
			"scan: Visa and FIDO U2F found, Mastercard not");
		scan_free();
		lbnext = NFCLOOP_MFC1K;
		r = do_read(dict_t);
		r = r == 0 ? do_scan(sd) : -1;
		t_check(r == NFC_ERR_NOTSUP,
			"scan: a MIFARE Classic has no applications");
		scan_free();
		unlink(sd);
	}
	nfcloop_card(lb, NFCLOOP_NONE);
	lbnext = NFCLOOP_NONE;
	t_check(do_read(dict_t) < 0 && card == NULL, "empty field: no card");
	strcpy(add_uid, "04112233445566");
	add_type = 1;
	t_check(make_card() == 0 && nfc_file_save(card, tmp) == 0
		&& nfc_file_load(card, tmp, &err) == 0 && card->ul_pages == 135
		&& card->uid[6] == 0x66, "Add manually: NTAG215 saved and read");
	add_type = 0;
	strcpy(add_uid, "XYZ");
	t_check(make_card() < 0, "Add manually: a bad UID refused");
	card_free();
	unlink(tmp);
	printf("nfc: heap peak %ld B\n", (long) ((char *) sbrk(0) - brk0));
	printf("nfc: %d ok, %d bad\n", nok, nbad);
	return nbad != 0;
}

/* ---- nfc emulate: the card side (issue #682) ----
 * nfc emulate -f FILE [-t SEC]: the NTAG / Ultralight FILE answers a reader
 * until SEC seconds pass or Ctrl+C.  Changes a reader writes live in RAM only
 * (the file is not touched).  Frames: read() gives the reader's frame with
 * its CRC checked and stripped, an empty read means the card was selected
 * afresh; NFCIOCXFER with NFC_XF_NO_RX sends the answer (data with
 * NFC_XF_CRC_TX, a 4-bit ACK/NAK as tx_bits 4). */
static volatile sig_atomic_t emu_stop;

static void emu_sig(int n)
{
	(void) n;
	emu_stop = 1;
}

static int cli_emulate(const char *path, int secs)
{
	uint8_t in[32], out[256];
	t2t_emu_t em;
	struct nfc_listen l;
	struct nfc_xfer_io io;
	nfc_device_t *d;
	const char *err = NULL;
	int feat = 0, n, r;

	if ((d = malloc(sizeof *d)) == NULL) return 1;
	if (nfc_file_load(d, path, &err) != 0) {
		printf("nfc: cannot open %s: %s\n", path, err ? err : "?");
		free(d);
		return 1;
	}
	if (d->type != NFC_DEV_MF_ULTRALIGHT || d->ul_pages < 16) {
		printf("nfc: emulate: only NTAG / Ultralight files so far\n");
		free(d);
		return 1;
	}
	if (nfcfd < 0) { printf("nfc: no %s\n", DEV_NFC); free(d); return 1; }
	if (ioctl(nfcfd, NFCIOCFEAT, &feat) < 0 || !(feat & NFC_CAN_LISTEN)) {
		printf("nfc: emulate: not supported by this driver yet\n");
		free(d);
		return 1;
	}
	memset(&l, 0, sizeof l);
	memcpy(l.atqa, d->atqa, 2);
	l.sak = d->sak;
	memcpy(l.uid, d->uid, d->uid_len);
	l.uid_len = d->uid_len;
	l.tech = NFC_TECH_A;
	if (ioctl(nfcfd, NFCIOCLISTEN, &l) < 0) {
		printf("nfc: emulate: cannot listen (%s)\n", strerror(errno));
		free(d);
		return 1;
	}
	t2t_emu_init(&em, d->ul_page, d->ul_pages, d->ul_ver, d->ul_sig,
		     d->ul_cnt2);
	signal(SIGINT, emu_sig);
	signal(SIGTERM, emu_sig);
	if (secs > 0) { signal(SIGALRM, emu_sig); alarm(secs); }
	printf("nfc: emulating %s, UID", d->ul_subtype[0] ? d->ul_subtype
	       : "NTAG/Ultralight");
	for (n = 0; n < d->uid_len; n++) printf(" %02X", d->uid[n]);
	printf(" (Ctrl+C stops)\n");
	fflush(stdout);
	while (!emu_stop) {
		n = read(nfcfd, in, sizeof in);
		if (n < 0) {	/* EAGAIN: no frame in the driver's window
				 * (the polled driver, #682 step a) */
			if (errno == EINTR || errno == EAGAIN) continue;
			break;
		}
		if (n == 0) { t2t_emu_reset(&em); continue; }
		r = t2t_emu_frame(&em, in, n, out, sizeof out);
		if (em.halted) t2t_emu_reset(&em);
		if (r == 0) continue;
		memset(&io, 0, sizeof io);
		io.flags = NFC_XF_NO_RX;
		if (r < 0) {			/* ACK / NAK, 4 bits */
			out[0] = (uint8_t) T2T_NIBBLE(r);
			io.tx_bits = 4;
		} else {
			io.tx_bits = (unsigned) r * 8;
			io.flags |= NFC_XF_CRC_TX;
		}
		io.tx = out;
		ioctl(nfcfd, NFCIOCXFER, &io);
	}
	alarm(0);
	l.uid_len = 0;
	ioctl(nfcfd, NFCIOCLISTEN, &l);		/* stop */
	printf("nfc: emulation ended: %u frames, PWD_AUTH %u ok %u bad, "
	       "%u writes (RAM only)\n", em.n_frames, em.n_auth_ok,
	       em.n_auth_bad, em.n_write);
	free(d);
	return 0;
}

int main(int argc, char **argv)
{
	char buf[128], ev[EVSIZE], *f[GM_FIELDS];

	if (argc > 1 && !strcmp(argv[1], "-c")) {
		nfc_open();
		if (nfcfd >= 0) { printf("nfc: %s opened\n", DEV_NFC); return 0; }
		printf("nfc: %s\n", devwhy == 1 ? "not in group nfc"
		       : "no /dev/nfc");
		return devwhy;
	}
	if (argc > 1 && !strcmp(argv[1], "-r")) {	/* read once, no screen */
		int r;
		const char *outf = argc > 3 && !strcmp(argv[2], "-o") ? argv[3] : NULL;

		nfc_open();
		if (nfcfd < 0) { printf("nfc: no %s\n", DEV_NFC); return 1; }
		r = do_read(NULL);
		if (r < 0 || card == NULL) {
			printf("nfc: no card\n");
			return 1;
		}
		/* the family as the stock scanner names it, then our name */
		/* SAK 00 with no answer to an Ultralight read: a plain
		 * ISO 14443-3A tag, as the stock scanner says */
		if (card->type == NFC_DEV_MF_ULTRALIGHT && nblk == 0)
			printf("nfc: ISO14443-3A, UID");
		else printf("nfc: %s%s, UID", card->type == NFC_DEV_MF_ULTRALIGHT
			? "NTAG/Ultralight " : "", type_name(card));
		for (r = 0; r < card->uid_len; r++) printf(" %02X", card->uid[r]);
		printf(", ATQA %02X%02X, SAK %02X\n", card->atqa[0],
			card->atqa[1], card->sak);
		if (card->type == NFC_DEV_MF_ULTRALIGHT && nblk > 0)
			printf("nfc: pages read %d\n", nblk);
		else if (card->type == NFC_DEV_MF_CLASSIC) {
			printf("nfc: read 0, keys %d/%d, blocks %d/%d\n",
			       keys_a + keys_b, 2 * (card->mfc.block_count / 4),
			       nblk, (int) card->mfc.block_count);
			printf("nfc: blocks read %08lx%08lx\n",
				(unsigned long) (card->mfc.block_read >> 32),
				(unsigned long) card->mfc.block_read);
		} else if (t4note != NULL) printf("nfc: %s\n", t4note);
		/* -o FILE (carddet): the card as a .nfc file, only after a read */
		if (outf != NULL && nfc_file_save(card, outf) != 0) {
			printf("nfc: cannot save %s\n", outf);
			return 1;
		}
		return 0;
	}
	/* -w FILE [-f]: write a saved card from the console (the window's
	 * Write to card, with its Write settings); -f takes a tag answering
	 * SAK 00 as the file's Classic type, to mend a spoiled CUID block 0 */
	if (argc > 1 && !strcmp(argv[1], "-P")) {	/* Remove password */
		char *l1, *l2;
		int r;

		nfc_open();
		if (nfcfd < 0) { printf("nfc: no %s\n", DEV_NFC); return 1; }
		r = do_unpw(&l1, &l2);
		printf("nfc: %s%s%s\n", l1, l2[0] ? ", " : "", l2);
		return r < 0;
	}
	if (argc > 1 && !strcmp(argv[1], "-F")) {	/* Format tag */
		char *l1, *l2;
		int r;

		nfc_open();
		if (nfcfd < 0) { printf("nfc: no %s\n", DEV_NFC); return 1; }
		r = do_format(&l1, &l2);
		printf("nfc: %s%s%s\n", l1, l2[0] ? ", " : "", l2);
		return r < 0;
	}
	if (argc > 2 && !strcmp(argv[1], "-w")) {
		char *l1, *l2;
		int r;

		strncpy(file, argv[2], PATHMAX - 1);
		wr_force = argc > 3 && !strcmp(argv[3], "-f");
		nfc_open();
		if (nfcfd < 0) { printf("nfc: no %s\n", DEV_NFC); return 1; }
		r = do_write(&l1, &l2);
		printf("nfc: %s%s%s\n", l1, l2[0] ? ", " : "", l2);
		return r < 0;
	}
	if (argc > 1 && !strcmp(argv[1], "-t")) {
		loopback = 1;
		dict_t = argc > 2 ? argv[2] : MF_DICT_SYS;
		nfc_open();
		return selftest();
	}
	if (argc > 1 && !strcmp(argv[1], "emulate")) {
		const char *f = NULL;
		int a, secs = 0;

		for (a = 2; a < argc; a++) {
			if (!strcmp(argv[a], "-f") && a + 1 < argc) f = argv[++a];
			else if (!strcmp(argv[a], "-t") && a + 1 < argc)
				secs = atoi(argv[++a]);
			else f = NULL, a = argc + 1;
		}
		if (f == NULL) {
			fprintf(stderr, "Usage: nfc emulate -f FILE [-t SEC]\n");
			return 2;
		}
		nfc_open();
		return cli_emulate(f, secs);
	}
	if (argc > 1 && !strcmp(argv[1], "scan")) {
		int a = 2;

		if (argc > a && !strcmp(argv[a], "-L")) { loopback = 1; a++; }
		nfc_open();
		return cli_scan(argc > a ? argv[a] : scan_dict());
	}
	if (argc > 1 && !strcmp(argv[1], "-L")) loopback = 1;
	else if (argc > 1 && argv[1][0] != '/') {
		fprintf(stderr, "Usage: nfc [FILE | -L | -t [DICT] | -c | -r [-o FILE] | -w FILE [-f] | -F | -P | emulate -f FILE [-t SEC] | scan [-L] [DICT]]\n");
		return 2;
	}
	nfc_open();
	if (gm_init(buf, sizeof buf) < 0) {
		fprintf(stderr, "nfc: start it from the launcher\n");
		return 1;
	}
	evp = ev;
	if (argc > 1 && argv[1][0] == '/' && strlen(argv[1]) < PATHMAX) {
		strcpy(file, argv[1]);		/* Archive's Open */
		w_file();
	} else w_main();
	for (;;) {
		switch (gm_event(ev, sizeof ev, f, GM_FIELDS)) {
		case GM_OK: ok(f[1], f[2]); break;
		case GM_SUBMIT: submit(f); break;
		case GM_PAGE:
			if (top == 'e' && card && f[1] && !strcmp(f[1], "edit")
			    && f[2]) w_edit(atoi(f[2]));
			break;
		case GM_BACK: back(f[1]); break;
		case GM_REDRAW: redraw(); break;
		case GM_CLOSE: return 0;
		}
	}
}
