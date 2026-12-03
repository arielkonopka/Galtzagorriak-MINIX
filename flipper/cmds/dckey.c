/* dckey - the key of the encrypted /home (issue #584).
 *
 *	dckey state DEV			plain, locked, open or blank (DCIOCSTATE)
 *	dckey wait DEV [SECS]		wait for the key to be loaded (CPU2 may
 *					answer late), at most SECS (8)
 *	dckey gen [LEN]			print a new passphrase (the on-screen
 *					keyboard's characters, no quotes, 12-24
 *					of them unless LEN says)
 *	dckey new [-p] [-i N] DEV FILE	first onboarding: the kernel makes the
 *					key and loads it; FILE gets the backup,
 *					the key wrapped with a passphrase.  The
 *					passphrase is made here and printed on
 *					standard output; with -p it is read from
 *					standard input instead.  -i: iterations
 *	dckey restore DEV FILE		the passphrase from standard input, the
 *					key from FILE; the kernel checks it
 *					against the partition (read only) and
 *					only then stores it.  FILE is wiped
 *	dckey check FILE		is FILE a key backup of ours?
 *
 * The data key never leaves the kernel: this program derives a key
 * encryption key from the passphrase (PBKDF2-HMAC-SHA-256, about 1.5 s on
 * the Flipper) and hands that to the kernel, which wraps and unwraps
 * (<minix/diskcrypt.h>).  The passphrase is stored nowhere.
 *
 * Exit status: 0 done / open; 1 error; 2 usage; state and wait: 0 open,
 * 1 locked, 2 plain (the driver says: not an encrypted partition), 4
 * blank (an encrypted partition without a key yet), 3 no
 * such device, or a kernel without the encrypted partition layer (ENOTTY:
 * /etc/setup asks `dckey state /dev/hd1` to know if it may make /home
 * encrypted); restore: 4 wrong passphrase or not this partition's key, 3
 * not a key file.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/diskcrypt.h>
#include "dcutil.h"

#ifndef CLK_TCK
#define CLK_TCK	(unsigned long) sysconf(_SC_CLK_TCK)
#endif

#ifdef DC_MODEL
#include "dcmodel.h"
#define IOCTL		dc_ioctl
#define RANDOM_DEV	"/dev/urandom"
#else
#include <sys/ioctl.h>
#define IOCTL		ioctl
#ifdef HOST
#define RANDOM_DEV	"/dev/urandom"
#else
#define RANDOM_DEV	"/dev/random"
#endif
#endif

static int rndfd = -1;

static int rnd(void *arg, unsigned char *b, unsigned n)
{
	int r;

	(void) arg;
	if (rndfd < 0 && (rndfd = open(RANDOM_DEV, O_RDONLY)) < 0) return -1;
	while (n > 0) {
		if ((r = read(rndfd, b, n)) <= 0) return -1;
		b += r;
		n -= r;
	}
	return 0;
}

static int usage(void)
{
	fprintf(stderr, "Usage: dckey state DEV | wait DEV [SECS] | gen [LEN]\n"
		"       dckey new [-p] [-i N] DEV FILE | restore DEV FILE | check FILE\n");
	return 2;
}

static int dev_state(const char *dev)
{
	int fd, st;

	if ((fd = open(dev, O_RDONLY)) < 0) return -1;
	if (IOCTL(fd, DCIOCSTATE, &st) < 0) st = -1;	/* ENOTTY: no such layer */
	close(fd);
	return st;
}

static const char *const sname[] = { "plain", "locked", "open", "blank" };

static int cmd_state(const char *dev)
{
	int st = dev_state(dev);

	if (st < 0) {
		fprintf(stderr, "dckey: %s: %s\n", dev, strerror(errno));
		return 3;
	}
	puts(sname[st]);
	return st == DC_OPEN ? 0 : st == DC_LOCKED ? 1 : st == DC_BLANK ? 4 : 2;
}

static int cmd_wait(const char *dev, int secs)
{
	int st;

	for (;;) {
		if ((st = dev_state(dev)) < 0) return 3;
		if (st != DC_LOCKED) return st == DC_OPEN ? 0 : st == DC_BLANK ? 4 : 2;
		if (secs-- <= 0) return 1;
		sleep(1);
	}
}

/* One line from standard input, without its end; the length, or -1. */
static int readpass(char *buf, int size)
{
	int n = 0, r;
	char c;

	while ((r = read(0, &c, 1)) == 1) {
		if (c == '\n') break;
		if (c == '\r') continue;
		if (n < size - 1) buf[n++] = c;
		else return -1;
	}
	buf[n] = 0;
	return n > 0 ? n : -1;
}

/* The key file into path, atomically: written aside, synced, renamed. */
static int putfile(const char *path, const unsigned char *b, unsigned n)
{
	char tmp[256];
	int fd;

	if (strlen(path) + 5 > sizeof(tmp)) return -1;
	strcpy(tmp, path);
	strcat(tmp, ".new");
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) return -1;
	if (write(fd, b, n) != (int) n || close(fd) < 0) {
		unlink(tmp);
		return -1;
	}
	if (rename(tmp, path) < 0) {
		unlink(tmp);
		return -1;
	}
	sync();
	return 0;
}

static int getfile(const char *path, unsigned char *b, unsigned size)
{
	int fd, n;

	if ((fd = open(path, O_RDONLY)) < 0) return -1;
	n = read(fd, b, size);
	close(fd);
	return n;
}

/* Wipe and remove a file: its blocks are overwritten first (the card may
 * keep old physical sectors, but not by our doing). */
static void wipe(const char *path)
{
	static const unsigned char zero[DC_BLOB_LEN];
	int fd = open(path, O_WRONLY);

	if (fd >= 0) {
		if (write(fd, zero, sizeof(zero)) < 0) {
			/* nothing to do: unlink follows */
		}
		close(fd);
		sync();
	}
	unlink(path);
	sync();
}

static unsigned long iterations(unsigned long fixed)
{
	static unsigned char salt[DC_SALTLEN];
	unsigned char kek[DC_KEYLEN];
	struct tms t;
	long a, b;

	if (fixed != 0) return fixed;
	a = times(&t);
	dc_kdf("calibrate", 9, salt, 2000, kek);
	b = times(&t);
	return dc_calibrate(2000, (unsigned long) (b - a), CLK_TCK, 1500);
}

/* DCIOCNEWKEY or DCIOCUNWRAP with the device KEK in slot; EIO (the slot does
 * not load: this Flipper's CPU2 has another storage) tries a new KEK (0). */
static int kwcall(int fd, unsigned long req, struct dc_kw *kw, int slot)
{
	static char sector[512];
	int r;

	kw->dk_sector = sector;
	kw->dk_slot = slot;
	r = IOCTL(fd, req, kw);
	if (r < 0 && errno == EIO && slot != 0) {
		kw->dk_slot = 0;
		r = IOCTL(fd, req, kw);
	}
	return r;
}

static int cmd_new(const char *dev, const char *file, int fromstdin,
		   unsigned long iter)
{
	struct dc_kw nk;
	int slot = 0;
	unsigned char salt[DC_SALTLEN], blob[DC_BLOB_LEN];
	char pass[DC_PASS_MAX + 1];
	int fd, n;

	if (fromstdin) {
		if ((n = readpass(pass, sizeof(pass))) < 0) {
			fprintf(stderr, "dckey: no passphrase on standard input\n");
			return 1;
		}
	} else if ((n = dc_gen(pass, 0, rnd, NULL)) < 0) {
		fprintf(stderr, "dckey: no random numbers\n");
		return 1;
	}
	if (rnd(NULL, salt, sizeof(salt)) < 0) {
		fprintf(stderr, "dckey: no random numbers\n");
		return 1;
	}
	iter = iterations(iter);
	dc_kdf(pass, n, salt, iter, nk.dk_kek);
	if ((fd = open(dev, O_RDWR)) < 0) {
		fprintf(stderr, "dckey: %s: %s\n", dev, strerror(errno));
		return 1;
	}
	/* A card with a key-check sector keeps its KEK (Format the card), a
	 * blank partition gets a new one (0: a FUS flash write, once). */
	if (IOCTL(fd, DCIOCSLOT, &slot) < 0) slot = 0;
	if (kwcall(fd, DCIOCNEWKEY, &nk, slot) < 0) {
		fprintf(stderr, "dckey: no new key (%s)\n", strerror(errno));
		close(fd);
		return 1;
	}
	close(fd);
	dc_blob_put(blob, iter, salt, nk.dk_wrapped);
	memset(&nk, 0, sizeof(nk));
	if (putfile(file, blob, sizeof(blob)) < 0) {
		fprintf(stderr, "dckey: cannot write %s: the key has no backup, "
			"make a new one\n", file);
		return 1;
	}
	if (!fromstdin) {
		puts(pass);
		fflush(stdout);
	}
	memset(pass, 0, sizeof(pass));
	return 0;
}

static int cmd_restore(const char *dev, const char *file)
{
	struct dc_kw uw;
	unsigned char blob[DC_BLOB_LEN + 1], salt[DC_SALTLEN];
	char pass[DC_PASS_MAX + 1];
	unsigned long iter;
	int fd, n, slot = 0;

	n = getfile(file, blob, sizeof(blob));
	if (n < 0) {
		fprintf(stderr, "dckey: %s: %s\n", file, strerror(errno));
		return 1;
	}
	if (dc_blob_get(blob, n, &iter, salt, uw.dk_wrapped) < 0) {
		fprintf(stderr, "dckey: %s is not a key file\n", file);
		return 3;
	}
	if ((n = readpass(pass, sizeof(pass))) < 0) {
		fprintf(stderr, "dckey: no passphrase on standard input\n");
		return 1;
	}
	dc_kdf(pass, n, salt, iter, uw.dk_kek);
	memset(pass, 0, sizeof(pass));
	if ((fd = open(dev, O_RDWR)) < 0) {
		fprintf(stderr, "dckey: %s: %s\n", dev, strerror(errno));
		return 1;
	}
	/* the KEK the key-check sector names, else (a new Flipper) a new one */
	if (IOCTL(fd, DCIOCSLOT, &slot) < 0) slot = 0;
	n = kwcall(fd, DCIOCUNWRAP, &uw, slot);
	close(fd);
	memset(&uw, 0, sizeof(uw));
	if (n < 0) {
		if (errno == EEXIST) {
			fprintf(stderr, "dckey: the key is loaded already\n");
			return 1;
		}
		if (errno == EACCES) {
			fprintf(stderr, "dckey: wrong passphrase, or not this card's key\n");
			return 4;
		}
		fprintf(stderr, "dckey: %s\n", strerror(errno));
		return 1;
	}
	wipe(file);
	return 0;
}

static int cmd_check(const char *file)
{
	unsigned char blob[DC_BLOB_LEN + 1], salt[DC_SALTLEN], w[DC_WRAPLEN];
	unsigned long iter;
	int n = getfile(file, blob, sizeof(blob));

	return n >= 0 && dc_blob_get(blob, n, &iter, salt, w) == 0 ? 0 : 3;
}

int main(int argc, char **argv)
{
	unsigned long iter = 0;
	int fromstdin = 0, a;
	char *cmd;

	if (argc < 2) return usage();
	cmd = argv[1];
	if (strcmp(cmd, "state") == 0 && argc == 3) return cmd_state(argv[2]);
	if (strcmp(cmd, "wait") == 0 && (argc == 3 || argc == 4))
		return cmd_wait(argv[2], argc == 4 ? atoi(argv[3]) : 8);
	if (strcmp(cmd, "gen") == 0 && argc <= 3) {
		char p[DC_GEN_MAX + 1];

		if (dc_gen(p, argc == 3 ? atoi(argv[2]) : 0, rnd, NULL) < 0)
			return 1;
		puts(p);
		return 0;
	}
	if (strcmp(cmd, "check") == 0 && argc == 3) return cmd_check(argv[2]);
	if (strcmp(cmd, "restore") == 0 && argc == 4)
		return cmd_restore(argv[2], argv[3]);
	if (strcmp(cmd, "new") == 0) {
		for (a = 2; a < argc && argv[a][0] == '-'; a++) {
			if (strcmp(argv[a], "-p") == 0) fromstdin = 1;
			else if (strcmp(argv[a], "-i") == 0 && a + 1 < argc)
				iter = strtoul(argv[++a], NULL, 10);
			else return usage();
		}
		if (argc - a != 2) return usage();
		return cmd_new(argv[a], argv[a + 1], fromstdin, iter);
	}
	return usage();
}
