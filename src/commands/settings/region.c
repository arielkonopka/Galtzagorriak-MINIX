/* Region (spec Q, RQ.1, K.7): the radio region the Sub-GHz transmit rules
 * come from, read-only here as in stock's Region screen.  Changing it is
 * `region set CC' (root, asks, logs: RQ.4); this group only shows
 *	Set		the code in /etc/flipper/region (given to the kernel
 *			at the next boot by /etc/rc)
 *	Kernel		the region the kernel applies now (SGIOCGREGION)
 *	Transmit	whether the kernel allows any transmit (no region:
 *			receive only)
 *	Country		OK opens the list of the countries that have a table
 *			in /usr/share/region/CC.reg; choosing one runs
 *			`region set -y CC' (it checks the table and its
 *			SHA-256, writes the file, logs: RQ.4).  Kernel and
 *			Transmit follow at once (SGIOCREGNEW, #670).
 * Each row is read when the window is made (SG_TEXT): nothing in RAM. */
#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <minix/subghz.h>
#include "sgroup.h"
#include "gm.h"

#define DIR_RG	"/usr/share/region"
#define RPAGE	12

#define FILE_RG	"/etc/flipper/region"

const struct srow region_rows[] = {
	{ "Set", S_TEXT, S_NOSAVE, 0, 0, 0, "", "" },
	{ "Kernel", S_TEXT, S_NOSAVE, 0, 0, 0, "", "" },
	{ "Transmit", S_TEXT, S_NOSAVE, 0, 0, 0, "", "" },
	{ "Country", S_ITEM, S_NOSAVE, 0, 0, 0, "", "" },
};

static int kernel(void)			/* 'C' << 8 | 'C', 0 none, -1 ? */
{
	int fd, v = 0;

	if ((fd = open("/dev/subghz", O_RDONLY)) < 0) return -1;
	if (ioctl(fd, SGIOCGREGION, &v) != 0) v = -1;
	close(fd);
	return v;
}

/* The countries the system ships a table for (flipper/rootfs/usr/share/
 * region/CC.reg), the list only: a code is offered when its file is on the
 * card.  No directory is read here (setgroup has no heap for a DIR). */
static const char codes[] = "ALATBABEBGCACYCZDEDKEEESEUFIFRGBGRHRHUIEITLTLU"
	"LVMKMTNLNOPLPTROSESISKUS";

/* Country number n (0 up) among those on the card into cc (3 bytes):
 * 1, or 0 past the end.  *total: how many are there. */
static int country(int n, char *cc, int *total)
{
	char path[sizeof DIR_RG + 8];
	int i, found = 0, cnt = 0;

	for (i = 0; codes[i] != 0; i += 2) {
		strcpy(path, DIR_RG "/");
		path[sizeof DIR_RG] = codes[i];
		path[sizeof DIR_RG + 1] = codes[i + 1];
		strcpy(path + sizeof DIR_RG + 2, ".reg");
		if (access(path, R_OK) != 0) continue;
		if (cnt == n) {
			cc[0] = codes[i];
			cc[1] = codes[i + 1];
			cc[2] = 0;
			found = 1;
		}
		cnt++;
	}
	*total = cnt;
	return found;
}

/* One page of the list from entry first. */
static void list(int first)
{
	char cc[3], key[8];
	int i, all;

	(void) country(0, cc, &all);
	if (first < 0 || first >= all) first = 0;
	gm_win("country", "list", "Country", all, first);
	for (i = first; i < all && i < first + RPAGE; i++) {
		if (!country(i, cc, &all)) break;
		key[0] = (char) ('0' + i / 10);
		key[1] = (char) ('0' + i % 10);
		key[2] = 0;
		gm_item(key, cc, "");
	}
	(void) gm_show();
}

static void choose(int n)		/* region set -y CC, wait for it */
{
	char cc[3];
	int all, st;
	pid_t pid;

	if (!country(n, cc, &all)) return;
	if ((pid = fork()) == 0) {
		execl("/bin/region", "region", "set", "-y", cc, (char *) NULL);
		_exit(127);
	}
	if (pid > 0) (void) waitpid(pid, &st, 0);
}

static int event(int type, char **f)
{
	int v = 0;
	const char *p;

	if (f[1] == NULL || strcmp(f[1], "country") != 0) return 0;
	if (type != GM_OK && type != GM_PAGE) return 1;
	if (f[2] == NULL) return 0;
	for (p = f[2]; *p >= '0' && *p <= '9' && v < 1000; p++)
		v = v * 10 + (*p - '0');
	if (type == GM_PAGE) {
		list(v);
		return 1;
	}
	choose(v);
	sg_show(sg_find("region"));
	return 1;
}

int region_fn(int op, int row, void *buf)
{
	char *v = buf;
	int fd, n = 0, k;

	if (op == SG_OPEN) {
		list(0);
		return 0;
	}
	if (op == SG_EVENT) return event(row, (char **) buf);
	if (op != SG_TEXT) return 0;
	strcpy(v, "none");
	if (row == 3) {
		strcpy(v, "choose");
		return 0;
	}
	if (row == 0) {
		if ((fd = open(FILE_RG, O_RDONLY)) >= 0) {
			n = (int) read(fd, v, 2);
			close(fd);
		}
		if (n == 2 && v[0] >= 'A' && v[0] <= 'Z' && v[1] >= 'A'
		    && v[1] <= 'Z') v[2] = 0;
		else strcpy(v, "none");
		return 0;
	}
	k = kernel();
	if (k < 0) strcpy(v, "?");
	else if (row == 1 && k != 0) {
		v[0] = (char) (k >> 8 & 0xFF);
		v[1] = (char) (k & 0xFF);
		v[2] = 0;
	} else if (row == 2) strcpy(v, k ? "region rules" : "off (rx only)");
	return 0;
}
