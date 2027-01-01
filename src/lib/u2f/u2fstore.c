/* SPDX-License-Identifier: GPL-3.0-or-later
 * u2fstore - the U2F app's files, see u2fstore.h.  No stdio, no malloc:
 * each file is small and read whole into a buffer on the stack. */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>		/* rename() only */
#include <string.h>
#include <unistd.h>
#include "u2f.h"
#include "u2fstore.h"
#include "sha256.h"

#define PATHMAX		128
#define TXTMAX		384

#define T_CERTKEY	"Flipper U2F Certificate Key File"
#define T_DEVKEY	"Galtzagorriak U2F Device Key File"
#define T_COUNTER	"Galtzagorriak U2F Counter File"

const char *u2fs_error(int e)
{
	switch (e) {
	case U2FS_NOCERT:    return "no assets/cert.der";
	case U2FS_NOKEY:     return "no assets/cert_key.u2f";
	case U2FS_ENCRYPTED: return "cert_key.u2f is encrypted (stock)";
	case U2FS_DEVKEY:    return "minix.key cannot be used";
	case U2FS_COUNTER:   return "minix.cnt cannot be read";
	case U2FS_WRITE:     return "cannot write to the card";
	}
	return "";
}

static int path(char *p, const char *dir, const char *name)
{
	if (strlen(dir) + 1 + strlen(name) + 5 > PATHMAX) return -1;
	strcpy(p, dir);
	strcat(p, "/");
	strcat(p, name);
	return 0;
}

/* The whole file into b (at most max - 1 bytes, NUL ended): its length,
 * -1 when it does not exist, -2 when it cannot be read or is too big. */
static int slurp(const char *p, char *b, int max)
{
	int fd, n = 0, k = 0;

	if ((fd = open(p, O_RDONLY)) < 0) return -1;
	while (k < max && (n = (int) read(fd, b + k, (size_t) (max - k))) > 0)
		k += n;
	close(fd);
	if (n < 0 || k >= max) return -2;
	b[k] = 0;
	return k;
}

/* The line "key: value" of text: a pointer to the value, or NULL. */
static const char *value(const char *t, const char *key)
{
	size_t kl = strlen(key);

	while (*t) {
		if (strncmp(t, key, kl) == 0 && t[kl] == ':') {
			t += kl + 1;
			while (*t == ' ') t++;
			return t;
		}
		while (*t && *t != '\n') t++;
		if (*t) t++;
	}
	return NULL;
}

static int hexd(int c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

int u2fs_hex(const char *t, const char *key, unsigned char *out, unsigned n)
{
	const char *v = value(t, key);
	unsigned i;
	int a, b;

	if (v == NULL) return -1;
	for (i = 0; i < n; i++) {
		while (*v == ' ') v++;
		if ((a = hexd(v[0])) < 0 || (b = hexd(v[1])) < 0) return -1;
		out[i] = (unsigned char) (a << 4 | b);
		v += 2;
	}
	while (*v == ' ' || *v == '\r') v++;
	return *v == 0 || *v == '\n' ? 0 : -1;
}

int u2fs_num(const char *t, const char *key, unsigned long *r)
{
	const char *v = value(t, key);
	unsigned long x = 0;
	int k = 0;

	if (v == NULL) return -1;
	while (*v >= '0' && *v <= '9') {
		if (++k > 10) return -1;
		x = x * 10 + (unsigned long) (*v++ - '0');
	}
	while (*v == ' ' || *v == '\r') v++;
	if (k == 0 || (*v != 0 && *v != '\n') || x > 0xFFFFFFFFUL) return -1;
	*r = x;
	return 0;
}

static int header(const char *t, const char *type)
{
	const char *v = value(t, "Filetype");
	unsigned long ver;
	size_t l = strlen(type);

	return v != NULL && strncmp(v, type, l) == 0
	       && (v[l] == '\n' || v[l] == '\r' || v[l] == 0)
	       && u2fs_num(t, "Version", &ver) == 0 && ver == 1 ? 0 : -1;
}

/* n bytes into dir/name: name.tmp, mode 0600, sync, rename. */
static int put(const char *dir, const char *name, const void *text, int n)
{
	char p[PATHMAX], tmp[PATHMAX];
	int fd, ok;

	if (path(p, dir, name) < 0) return -1;
	strcpy(tmp, p);
	strcat(tmp, ".tmp");
	(void) unlink(tmp);
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600)) < 0) return -1;
	ok = write(fd, text, (size_t) n) == n;
	if (close(fd) < 0) ok = 0;
	if (ok) sync();
	if (!ok || rename(tmp, p) < 0) {
		(void) unlink(tmp);
		return -1;
	}
	return 0;
}

static char *ultoa10(char *e, unsigned long v)	/* digits end at e */
{
	*e = 0;
	do *--e = (char) ('0' + v % 10); while ((v /= 10) > 0);
	return e;
}

int u2fs_counter_save(const char *dir, unsigned long c)
{
	char t[96], d[12];

	strcpy(t, "Filetype: " T_COUNTER "\nVersion: 1\nCounter: ");
	strcat(t, ultoa10(d + 11, c));
	strcat(t, "\n");
	return put(dir, "minix.cnt", t, (int) strlen(t)) < 0 ? -1 : 0;
}

/* A 32 byte key as a stock key file: head, then "Data: XX XX ...". */
static int key_save(const char *dir, const char *name, const char *head,
		    const unsigned char *k)
{
	static const char hx[] = "0123456789ABCDEF";
	char t[200], *p;
	int i;

	strcpy(t, head);
	strcat(t, "Data:");
	p = t + strlen(t);
	for (i = 0; i < 32; i++) {
		*p++ = ' ';
		*p++ = hx[k[i] >> 4];
		*p++ = hx[k[i] & 15];
	}
	*p++ = '\n';
	*p = 0;
	i = put(dir, name, t, (int) strlen(t));
	memset(t, 0, sizeof t);
	return i;
}

/* The key's own attestation certificate (no certificate is shipped): an
 * X.509 v3, self-signed, "CN=Galtzagorriak U2F".  Fixed but for the
 * serial number, the public key and the signature, so no DER builder. */
#define NAME	0x30, 0x1C, 0x31, 0x1A, 0x30, 0x18, 0x06, 0x03, 0x55, 0x04, \
		0x03, 0x0C, 0x11, 'G','a','l','t','z','a','g','o','r','r', \
		'i','a','k',' ','U','2','F'
#define ECDSA	0x30, 0x0A, 0x06, 0x08, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x04, \
		0x03, 0x02			/* ecdsa-with-SHA256 */
static const unsigned char tbs_head[] = {
	0x30, 0x81, 0xD4,			/* the signed part */
	0xA0, 0x03, 0x02, 0x01, 0x02,		/* v3 */
	0x02, 0x08, 0, 0, 0, 0, 0, 0, 0, 0,	/* serial, at SERIAL */
	ECDSA, NAME,
	0x30, 0x20,				/* valid 2024 .. 9999 */
	0x17, 0x0D, '2','4','0','1','0','1','0','0','0','0','0','0','Z',
	0x18, 0x0F, '9','9','9','9','1','2','3','1','2','3','5','9','5','9',
	'Z',
	NAME,
	0x30, 0x59, 0x30, 0x13,			/* the public key: P-256 */
	0x06, 0x07, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x02, 0x01,
	0x06, 0x08, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x03, 0x01, 0x07,
	0x03, 0x42, 0x00,			/* then its 65 bytes */
};
static const unsigned char sig_alg[] = { ECDSA };
#define SERIAL	10

/* A new certificate into cert (U2F_MAXCERT B), its key into u->cert_key;
 * the length, or -1. */
static int cert_make(struct u2f *u, unsigned char *cert,
		     void (*rnd)(unsigned char *b, unsigned n))
{
	unsigned char pub[65], hash[32], sig[64], *tbs = cert + 4, *p;
	struct sha256 s;
	unsigned n, len;
	int tries = 8;

	do {
		if (tries-- == 0) return -1;	/* no randomness */
		rnd(u->cert_key, 32);
	} while (u->ops->p256_pub(u->ops->ctx, u->cert_key, pub) < 0);
	memcpy(tbs, tbs_head, sizeof tbs_head);
	rnd(tbs + SERIAL, 8);
	tbs[SERIAL] = (tbs[SERIAL] & 0x3F) | 0x40;	/* positive, minimal */
	memcpy(tbs + sizeof tbs_head, pub, 65);
	len = sizeof tbs_head + 65;
	sha256_init(&s);
	sha256_update(&s, tbs, len);
	sha256_final(&s, hash);
	if (u->ops->p256_sign(u->ops->ctx, u->cert_key, hash, sig) < 0)
		return -1;
	p = tbs + len;
	memcpy(p, sig_alg, sizeof sig_alg);
	p += sizeof sig_alg;
	n = u2f_der_sig(p + 3, sig);
	p[0] = 0x03;				/* BIT STRING */
	p[1] = (unsigned char) (n + 1);
	p[2] = 0;
	p += 3 + n;
	len = (unsigned) (p - tbs);
	cert[0] = 0x30;
	cert[1] = 0x82;
	cert[2] = (unsigned char) (len >> 8);
	cert[3] = (unsigned char) len;
	return (int) len + 4;
}

#define OWN_KEY	"# made on this Flipper"

/* The first start: no certificate and no key, or a pair of ours cut short.
 * The key file goes first and says it is ours; the certificate last. */
static int cert_first(const char *dir, struct u2f *u, unsigned char *cert,
		      void (*rnd)(unsigned char *b, unsigned n))
{
	char p[PATHMAX], t[TXTMAX];
	int n;

	if (path(p, dir, "assets/cert.der") < 0) return U2FS_NOCERT;
	if (access(p, F_OK) == 0) return U2FS_OK;
	if (path(p, dir, "assets/cert_key.u2f") < 0) return U2FS_NOKEY;
	n = slurp(p, t, sizeof t);
	if (n != -1 && (n < 0 || strstr(t, OWN_KEY) == NULL))
		return U2FS_OK;		/* the user's key: wait for theirs */
	if ((n = cert_make(u, cert, rnd)) < 0) return U2FS_NOCERT;
	if (key_save(dir, "assets/cert_key.u2f", "Filetype: " T_CERTKEY
		     "\nVersion: 1\nType: 2\n" OWN_KEY "\n", u->cert_key) < 0
	    || put(dir, "assets/cert.der", cert, n) < 0)
		return U2FS_WRITE;
	return U2FS_OK;
}

/* 32 zeros: what rnd() leaves when it has no randomness.  Never a device
 * key: every site's key comes from it. */
static int nokey(const unsigned char *k)
{
	unsigned char v = 0;
	int i;

	for (i = 0; i < 32; i++) v |= k[i];
	return v == 0;
}

int u2fs_load(const char *dir, struct u2f *u, unsigned char *cert,
	      void (*rnd)(unsigned char *b, unsigned n))
{
	char p[PATHMAX], t[TXTMAX];
	unsigned long type, c;
	int n, fd, e;

	if ((e = cert_first(dir, u, cert, rnd)) != U2FS_OK) return e;

	/* the certificate: DER, a SEQUENCE */
	if (path(p, dir, "assets/cert.der") < 0) return U2FS_NOCERT;
	if ((fd = open(p, O_RDONLY)) < 0) return U2FS_NOCERT;
	n = (int) read(fd, cert, U2F_MAXCERT);
	if (n == U2F_MAXCERT && read(fd, t, 1) == 1) n = -1;	/* too big */
	close(fd);
	if (n < 16 || cert[0] != 0x30) return U2FS_NOCERT;
	u->cert = cert;
	u->cert_len = (unsigned) n;

	/* its key */
	if (path(p, dir, "assets/cert_key.u2f") < 0
	    || slurp(p, t, sizeof t) < 0 || header(t, T_CERTKEY) < 0
	    || u2fs_num(t, "Type", &type) < 0)
		return U2FS_NOKEY;
	if (type != 2) return U2FS_ENCRYPTED;
	if (u2fs_hex(t, "Data", u->cert_key, 32) < 0) return U2FS_NOKEY;

	/* the device key: made once */
	if (path(p, dir, "minix.key") < 0) return U2FS_DEVKEY;
	n = slurp(p, t, sizeof t);
	if (n == -1) {
		rnd(u->device_key, 32);
		if (nokey(u->device_key)) return U2FS_DEVKEY;
		if (key_save(dir, "minix.key", "Filetype: " T_DEVKEY
			     "\nVersion: 1\n", u->device_key) < 0)
			return U2FS_WRITE;
	} else if (n < 0 || header(t, T_DEVKEY) < 0
		   || u2fs_hex(t, "Data", u->device_key, 32) < 0
		   || nokey(u->device_key))
		return U2FS_DEVKEY;

	/* the counter: 0 only when there is no file */
	if (path(p, dir, "minix.cnt") < 0) return U2FS_COUNTER;
	n = slurp(p, t, sizeof t);
	if (n == -1) c = 0;
	else if (n < 0 || header(t, T_COUNTER) < 0
		 || u2fs_num(t, "Counter", &c) < 0)
		return U2FS_COUNTER;
	u->counter = c;
	memset(t, 0, sizeof t);
	return U2FS_OK;
}
