/* dctest - the encrypted partitions' ioctls (#584, <minix/diskcrypt.h>),
 * for tools/dctest.py in QEMU (and by hand on the Flipper).
 *
 * Usage:
 *   dctest state DEV		print the DCIOCSTATE number
 *   dctest slot DEV		print the KEK slot (DCIOCSLOT)
 *   dctest newkey DEV KEK SLOT	DCIOCNEWKEY; print "slot N wrapped HEX"
 *   dctest unwrap DEV KEK WRAPPED SLOT	DCIOCUNWRAP; print "slot N"
 *   dctest rewrap DEV KEK	DCIOCREWRAP; print "wrapped HEX"
 *   dctest read DEV		read() and bread() of the first sector
 *   dctest write DEV		write() of the first sector (its own data
 *				back), bwrite() of the second
 *   dctest fake N		DIOCFAKECARD N on /dev/hd0 (QEMU: 4 the key
 *				storage lost, 5 back)
 * KEK and WRAPPED in hex.  Each prints "r=0" or "r=<errno>" last.  Exit
 * status 0, or 1 when the call failed.
 */
#include "t.h"
#include <sys/ioctl.h>
#include <minix/partition.h>
#include <minix/diskcrypt.h>

static char sec[512], buf[1024];

static int unhex(const char *s, u8_t *out, int n)
{
	int i, v;

	if ((int) strlen(s) != 2 * n) return -1;
	for (i = 0; i < n; i++) {
		if (sscanf(s + 2 * i, "%2x", &v) != 1) return -1;
		out[i] = (u8_t) v;
	}
	return 0;
}

static void hex(const u8_t *p, int n)
{
	while (n-- > 0) printf("%02x", *p++);
}

static int done(int r)
{
	printf("r=%d\n", r < 0 ? errno : 0);
	return r < 0;
}

int main(int argc, char **argv)
{
	struct dc_kw kw;
	int fd, r, v;

	if (argc < 3) {
		fprintf(stderr, "Usage: dctest state|slot|newkey|unwrap|rewrap|read|write DEV ...; dctest fake N\n");
		return 2;
	}
	if (strcmp(argv[1], "fake") == 0) {
		v = atoi(argv[2]);
		if ((fd = open("/dev/hd0", O_RDONLY)) < 0) return done(-1);
		return done(ioctl(fd, DIOCFAKECARD, &v));
	}
	if ((fd = open(argv[2], O_RDWR)) < 0) return done(-1);
	memset(&kw, 0, sizeof(kw));
	kw.dk_sector = sec;
	if (strcmp(argv[1], "state") == 0 || strcmp(argv[1], "slot") == 0) {
		r = ioctl(fd, argv[1][1] == 't' ? DCIOCSTATE : DCIOCSLOT, &v);
		if (r == 0) printf("%d\n", v);
		return done(r);
	}
	if (strcmp(argv[1], "newkey") == 0 && argc == 5) {
		if (unhex(argv[3], kw.dk_kek, DC_KEYLEN) < 0) return 2;
		kw.dk_slot = atoi(argv[4]);
		r = ioctl(fd, DCIOCNEWKEY, &kw);
		if (r == 0) {
			printf("slot %d wrapped ", kw.dk_slot);
			hex(kw.dk_wrapped, DC_WRAPLEN);
			printf("\n");
		}
		return done(r);
	}
	if (strcmp(argv[1], "unwrap") == 0 && argc == 6) {
		if (unhex(argv[3], kw.dk_kek, DC_KEYLEN) < 0
		    || unhex(argv[4], kw.dk_wrapped, DC_WRAPLEN) < 0) return 2;
		kw.dk_slot = atoi(argv[5]);
		r = ioctl(fd, DCIOCUNWRAP, &kw);
		if (r == 0) printf("slot %d\n", kw.dk_slot);
		return done(r);
	}
	if (strcmp(argv[1], "rewrap") == 0 && argc == 4) {
		if (unhex(argv[3], kw.dk_kek, DC_KEYLEN) < 0) return 2;
		r = ioctl(fd, DCIOCREWRAP, &kw);
		if (r == 0) {
			printf("wrapped ");
			hex(kw.dk_wrapped, DC_WRAPLEN);
			printf("\n");
		}
		return done(r);
	}
	if (strcmp(argv[1], "read") == 0) {
		memset(buf, 0x55, sizeof(buf));
		r = read(fd, buf, sizeof(buf));
		if (r != (int) sizeof(buf)) {
			if (r >= 0) errno = EIO;
			return done(-1);
		}
		return done(bread(fd, 0, sec, 1));
	}
	if (strcmp(argv[1], "write") == 0) {
		if (read(fd, buf, sizeof(buf)) != (int) sizeof(buf)) return done(-1);
		if (lseek(fd, 0L, SEEK_SET) != 0
		    || write(fd, buf, sizeof(buf)) != (int) sizeof(buf))
			return done(-1);
		return done(bwrite(fd, 1, buf + 512, 1));
	}
	return 2;
}
