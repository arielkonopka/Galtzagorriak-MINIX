/* spiflash - dump, program and verify 25xx SPI flash chips on the header
 * (Galtzagorriak MINIX)
 *
 * Usage:	spiflash -i		JEDEC id, status registers, SFDP header
 *		spiflash -r FILE	dump the chip to FILE
 *		spiflash -w FILE	program FILE into the chip
 *		spiflash -v FILE	verify the chip against FILE
 *		spiflash -s BYTES	chip size for -r (default 4 MB)
 *		spiflash -c KHZ		clock in kHz (default 1000, max 2000)
 *
 * The chip goes on the header as stock firmware's SPI flash app: MOSI pin 2
 * (PA7), MISO pin 3 (PA6), CS pin 4 (PA4), SCK pin 5 (PB3); 3.3 V on pin 9,
 * GND on pin 8; the chip's WP and HOLD to 3.3 V.  3.3 V chips only.
 *
 * Reads go through /dev/spi (root:gui 660), programming through
 * /dev/spiprog (root:spiprog 660).  The kernel clocks the pins itself and
 * refuses any opcode but the safe lists (<minix/spi.h>): a read can never
 * change a chip, and a program can neither erase all of it nor write its
 * status registers.  A page program may not run over its 256-byte page;
 * the tool splits the file accordingly.  After each erase or program the
 * tool polls the status register until the chip is not busy.
 *
 * -r reads in pieces of at most 1024 bytes, each its own transaction with
 * its own address; the kernel cuts a read to what takes 10 ms at the
 * clock, and the count it returns says how many came.  -w erases 4 KB
 * sectors first (opcode 20), then programs 256-byte pages (opcode 02),
 * both with a write enable (06) before each.  -v reads the chip and
 * compares, reporting the first differing offset.
 */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/poll.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <minix/spi.h>

#define PAGE		256	/* a flash page */
#define SECTOR		4096	/* a 4 KB erase sector */
#define DEF_SIZE	(4L * 1024 * 1024)	/* 4 MB, a common chip */
#define MAX_3BYTE	0x1000000UL	/* 16 MB: 3-byte addresses wrap above */

static unsigned long size = DEF_SIZE;
static unsigned long khz = 1000;

static int do_verify(const char *path);	/* defined below */

static void usage(void)
{
	fprintf(stderr, "Usage: spiflash -i | -r FILE | -w FILE | -v FILE\n"
		"  [-s BYTES] [-c KHZ]\n"
		"  -i: JEDEC id and status; -r: dump; -w: program; -v: verify\n"
		"  -s: chip size for -r (default 4194304); -c: clock kHz\n");
	exit(1);
}

/* Set the clock and mode on either device. */
static int conf(int fd)
{
	struct spi_conf c;

	c.hz = khz * 1000;
	c.mode = 0;
	if (ioctl(fd, SPIIOCCONF, &c) < 0) {
		perror("spiflash: SPIIOCCONF");
		return -1;
	}
	return 0;
}

/* Keep an opcode on /dev/spi: the bytes, nothing sent. */
static int keep(int fd, const unsigned char *op, int n)
{
	if (write(fd, op, n) != n) {
		perror("spiflash: /dev/spi write");
		return -1;
	}
	return 0;
}

/* One read transaction: the kept opcode, then n bytes into buf.  Returns
 * the count the kernel gave, which may be less than n. */
static int rd(int fd, unsigned char *buf, int n)
{
	int r = read(fd, buf, n);

	if (r < 0) {
		perror("spiflash: /dev/spi read");
		return -1;
	}
	return r;
}

/* The JEDEC id: manufacturer, memory type, capacity.  A chip that is not
 * there reads all FF or all 00; both mean no chip. */
static int jedec(int fd)
{
	unsigned char op = 0x9F, id[3];

	if (keep(fd, &op, 1) < 0)
		return -1;
	if (rd(fd, id, 3) != 3) {
		fprintf(stderr, "spiflash: no JEDEC id\n");
		return -1;
	}
	if ((id[0] == 0xFF && id[1] == 0xFF && id[2] == 0xFF) ||
	    (id[0] == 0x00 && id[1] == 0x00 && id[2] == 0x00)) {
		fprintf(stderr, "spiflash: no chip (JEDEC id %02X %02X %02X)\n",
			id[0], id[1], id[2]);
		return -1;
	}
	printf("JEDEC: %02X %02X %02X\n", id[0], id[1], id[2]);
	return 0;
}

/* One status register: op 05, 35 or 15. */
static int status(int fd, unsigned char op, const char *name)
{
	unsigned char o = op, v;

	if (keep(fd, &o, 1) < 0)
		return -1;
	if (rd(fd, &v, 1) != 1) {
		fprintf(stderr, "spiflash: no %s\n", name);
		return -1;
	}
	printf("%s: %02X\n", name, v);
	return v;
}

/* The SFDP header: opcode 5A, 3-byte address 0, one dummy byte; the first
 * bytes are the SFDP version and the parameter header count. */
static int sfdp(int fd)
{
	unsigned char op[5] = { 0x5A, 0, 0, 0, 0 }, buf[16];
	int n;

	if (keep(fd, op, 5) < 0)
		return -1;
	n = rd(fd, buf, 16);
	if (n < 8) {
		fprintf(stderr, "spiflash: no SFDP\n");
		return -1;
	}
	printf("SFDP: %02X.%02X.%02X.%02X, %d parameter headers\n",
		buf[0], buf[1], buf[2], buf[3], buf[6] + 1);
	return 0;
}

static int do_info(void)
{
	int fd;

	if ((fd = open("/dev/spi", O_RDONLY)) < 0) {
		perror("spiflash: /dev/spi");
		return 1;
	}
	if (conf(fd) < 0)
		return 1;
	if (jedec(fd) < 0) {
		close(fd);
		return 1;
	}
	status(fd, 0x05, "status 1");
	status(fd, 0x35, "status 2");
	status(fd, 0x15, "status 3");
	sfdp(fd);
	close(fd);
	return 0;
}

/* Read `size' bytes from the chip into FILE, in pieces. */
static int do_read(const char *path)
{
	int fd, out, first = 1;
	long off = 0;
	unsigned char op[4] = { 0x03, 0, 0, 0 }, buf[SPI_RDMAX];

	if ((fd = open("/dev/spi", O_RDONLY)) < 0) {
		perror("spiflash: /dev/spi");
		return 1;
	}
	if ((out = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
		perror("spiflash: output file");
		close(fd);
		return 1;
	}
	if (conf(fd) < 0)
		return 1;
	while (off < (long) size) {
		long left = (long) size - off;
		int want = left > SPI_RDMAX ? SPI_RDMAX : (int) left;
		int n;

		/* The read opcode takes a 3-byte address. */
		op[1] = (unsigned char) (off >> 16);
		op[2] = (unsigned char) (off >> 8);
		op[3] = (unsigned char) off;
		if (keep(fd, op, 4) < 0)
			return 1;
		n = rd(fd, buf, want);
		if (n <= 0) {
			fprintf(stderr, "spiflash: read failed at %ld\n", off);
			return 1;
		}
		/* The kernel may cut the read short; start the next
		 * transaction at the address it reached. */
		if (write(out, buf, n) != n) {
			perror("spiflash: write file");
			return 1;
		}
		off += n;
		if (n < want && first) {
			fprintf(stderr, "spiflash: short read at %ld: %d of %d\n",
				off - n, n, want);
			first = 0;
		}
	}
	close(out);
	close(fd);
	printf("Read %ld bytes to %s\n", (long) size, path);
	return 0;
}

/* Poll the status register until the chip is not busy (bit 0 clear). */
static int wait_ready(int sfd)
{
	int i;

	for (i = 0; i < 1000; i++) {
		unsigned char op = 0x05, v;

		if (keep(sfd, &op, 1) < 0)
			return -1;
		if (rd(sfd, &v, 1) != 1)
			return -1;
		if ((v & 1) == 0)
			return 0;
		(void) poll((struct pollfd *) 0, 0, 1000);	/* 1 ms */
	}
	fprintf(stderr, "spiflash: chip stays busy\n");
	return -1;
}

/* One write transaction on /dev/spiprog: the whole buffer at once. */
static int prog(int pfd, const unsigned char *buf, int n)
{
	if (write(pfd, buf, n) != n) {
		perror("spiflash: /dev/spiprog");
		return -1;
	}
	return 0;
}

/* Program FILE into the chip: erase 4 KB sectors, then pages. */
static int do_write(const char *path)
{
	int pfd, sfd, in;
	long fsize, off;
	unsigned char buf[PAGE + 5], en = 0x06;

	if ((in = open(path, O_RDONLY)) < 0) {
		perror("spiflash: input file");
		return 1;
	}
	fsize = lseek(in, 0, SEEK_END);
	lseek(in, 0, SEEK_SET);
	if (fsize <= 0 || fsize > (long) size) {
		fprintf(stderr, "spiflash: file size %ld, chip %lu\n",
			fsize, size);
		return 1;
	}
	if ((pfd = open("/dev/spiprog", O_WRONLY)) < 0) {
		perror("spiflash: /dev/spiprog");
		close(in);
		return 1;
	}
	if ((sfd = open("/dev/spi", O_RDONLY)) < 0) {
		perror("spiflash: /dev/spi");
		close(pfd);
		close(in);
		return 1;
	}
	if (conf(pfd) < 0 || conf(sfd) < 0)
		return 1;

	/* Erase 4 KB sectors first. */
	for (off = 0; off < fsize; off += SECTOR) {
		unsigned char er[4] = { 0x20,
			(unsigned char) (off >> 16),
			(unsigned char) (off >> 8),
			(unsigned char) off };

		if (prog(pfd, &en, 1) < 0)
			return 1;
		if (prog(pfd, er, 4) < 0)
			return 1;
		if (wait_ready(sfd) < 0)
			return 1;
	}

	/* Program 256-byte pages. */
	for (off = 0; off < fsize; off += PAGE) {
		int n = (int) (fsize - off);
		int got;

		if (n > PAGE)
			n = PAGE;
		got = read(in, buf + 4, n);
		if (got != n) {
			fprintf(stderr, "spiflash: short read at %ld\n", off);
			return 1;
		}
		buf[0] = 0x02;		/* page program, 3-byte address */
		buf[1] = (unsigned char) (off >> 16);
		buf[2] = (unsigned char) (off >> 8);
		buf[3] = (unsigned char) off;
		if (prog(pfd, &en, 1) < 0)
			return 1;
		if (prog(pfd, buf, n + 4) < 0)
			return 1;
		if (wait_ready(sfd) < 0)
			return 1;
	}
	close(sfd);
	close(pfd);
	close(in);
	printf("Programmed %ld bytes from %s; verifying...\n", fsize, path);
	return do_verify(path);
}

/* Verify the chip against FILE: read and compare. */
static int do_verify(const char *path)
{
	int fd, in;
	long fsize, off = 0;
	unsigned char op[4] = { 0x03, 0, 0, 0 }, buf[SPI_RDMAX], ref[SPI_RDMAX];

	if ((in = open(path, O_RDONLY)) < 0) {
		perror("spiflash: input file");
		return 1;
	}
	fsize = lseek(in, 0, SEEK_END);
	lseek(in, 0, SEEK_SET);
	if (fsize <= 0) {
		fprintf(stderr, "spiflash: empty file\n");
		close(in);
		return 1;
	}
	if ((unsigned long) fsize > MAX_3BYTE) {
		fprintf(stderr, "spiflash: file %ld exceeds 16 MB (3-byte addresses)\n",
			fsize);
		close(in);
		return 1;
	}
	if ((fd = open("/dev/spi", O_RDONLY)) < 0) {
		perror("spiflash: /dev/spi");
		close(in);
		return 1;
	}
	if (conf(fd) < 0)
		return 1;
	while (off < fsize) {
		long left = fsize - off;
		int want = left > SPI_RDMAX ? SPI_RDMAX : (int) left;
		int n, i;

		op[1] = (unsigned char) (off >> 16);
		op[2] = (unsigned char) (off >> 8);
		op[3] = (unsigned char) off;
		if (keep(fd, op, 4) < 0)
			return 1;
		n = rd(fd, buf, want);
		if (n <= 0) {
			fprintf(stderr, "spiflash: read failed at %ld\n", off);
			return 1;
		}
		if (read(in, ref, n) != n) {
			fprintf(stderr, "spiflash: short read at %ld\n", off);
			return 1;
		}
		for (i = 0; i < n; i++)
			if (buf[i] != ref[i]) {
				printf("Mismatch at 0x%06lX: chip %02X, file %02X\n",
					off + i, buf[i], ref[i]);
				close(in);
				close(fd);
				return 1;
			}
		off += n;
	}
	close(in);
	close(fd);
	printf("Verified %ld bytes against %s\n", fsize, path);
	return 0;
}

int main(int argc, char **argv)
{
	int i, mode = 0;
	char *file = NULL;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-i") == 0) mode = 'i';
		else if (strcmp(argv[i], "-r") == 0) mode = 'r';
		else if (strcmp(argv[i], "-w") == 0) mode = 'w';
		else if (strcmp(argv[i], "-v") == 0) mode = 'v';
		else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc)
			size = strtoul(argv[++i], 0, 0);
		else if (strcmp(argv[i], "-c") == 0 && i + 1 < argc)
			khz = strtoul(argv[++i], 0, 0);
		else if (argv[i][0] != '-') file = argv[i];
		else usage();
	}
	if (mode == 0 || (mode != 'i' && file == 0))
		usage();
	if (khz < 1 || khz > SPI_KHZ_MAX) {
		fprintf(stderr, "spiflash: clock %lu kHz out of range\n", khz);
		return 1;
	}
	if (size > MAX_3BYTE) {
		fprintf(stderr, "spiflash: size %lu exceeds 16 MB (3-byte addresses)\n",
			size);
		return 1;
	}
	switch (mode) {
	case 'i': return do_info();
	case 'r': return do_read(file);
	case 'w': return do_write(file);
	case 'v': return do_verify(file);
	}
	return 1;
}
