/* bleown - the one owner of /dev/ble, so that two Bluetooth programs can
 * run at once (the keyboard of blekbd with blehid or BLE Devices, #642).
 *
 * CPU2's event queue is one for the whole stack and the kernel keeps no
 * BLE state, so two readers of /dev/ble steal each other's events.  This
 * is the only reader: programs join through src/lib/bleio (which starts
 * bleown when it is not running), send their packets to the FIFO
 * /tmp/bleown, and get back the events that are theirs (src/lib/bleown:
 * the answer to their command, the events of their links by connection
 * handle, advertising reports while they scan).  Nothing is copied or
 * kept but a few bytes of routing state; the kernel is not changed.
 *
 * It also keeps the bonds: the card's copy goes into the stack before
 * /dev/ble is opened, and a changed set goes back to the card a few
 * seconds after pairing and when bleown ends (so a keyboard paired by
 * blekbd alone survives a restart; before, only blehid saved them).
 *
 * A request's pid is the sender's word: programs of group ble trust each
 * other (they may open /dev/ble themselves).
 * It ends by itself 5 s after the last program left.  Runs as root
 * (set-uid, /dev/ble and /dev/mem; real uid root too, so only root can
 * signal it); the FIFO is root's and group ble's, and programs take no
 * other for it (bleio checks the owner).
 * Exit status of the starter: 0 when it is ready (or already runs), 1 not.
 * RAM: about 1 KB while it runs.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>		/* rename() only */
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "bleio.h"
#include "bleown.h"

#define BLE_GID		15
#define KEYS		"/etc/flipper/bt.keys"
#define NVM		0x2003A800L	/* the kernel's BLE_NVM (board.c) */
#define NVMLEN		(507 * 4)
#define MAGIC		0x4B455953L	/* the marker after it: loaded */
#define IDLE_S		5
#define SAVE_S		3

static struct bo bo;
static struct { int pid, fd; } cl[BO_CLIENTS];
static int req = -1, ble = -1, keep = -1;
static time_t save_at;			/* when to save the bonds, 0: no */
static char keys_ok;			/* the card's copy may be replaced */

static void say(const char *a)
{
	(void) write(2, "bleown: ", 8);
	(void) write(2, a, strlen(a));
	(void) write(2, "\n", 1);
}

static void nap(int ms)
{
	(void) poll((struct pollfd *) 0, 0, ms);
}

/* ---- the bonds (as blehid's: SRAM2 <-> the card), in 64 B pieces ---- */

static unsigned long hashmem(int fd, long off)	/* of NVMLEN bytes, or ~0 */
{
	unsigned char c[64];
	unsigned long h = 5381;
	int o, k, i;

	if (lseek(fd, (off_t) off, SEEK_SET) == (off_t) -1) return ~0UL;
	for (o = 0; o < NVMLEN; o += k) {
		k = NVMLEN - o > 64 ? 64 : NVMLEN - o;
		if (read(fd, c, (size_t) k) != k) return ~0UL;
		for (i = 0; i < k; i++) h = h * 33 + c[i];
	}
	return h;
}

static void load_keys(void)
{
	unsigned char c[64];
	long mark = MAGIC;
	int k, m, o, n;

	if ((k = open(KEYS, O_RDONLY)) < 0) { keys_ok = 1; return; }
	if ((m = open("/dev/mem", O_WRONLY)) < 0
	    || lseek(m, (off_t) NVM, SEEK_SET) == (off_t) -1) {
		close(k);
		return;
	}
	for (o = 0; o < NVMLEN; o += n) {
		n = NVMLEN - o > 64 ? 64 : NVMLEN - o;
		if (read(k, c, (size_t) n) != n || write(m, c, (size_t) n) != n)
			break;
	}
	if (o == NVMLEN && write(m, (char *) &mark, 4) == 4)
		keys_ok = 1;			/* quiet: at every start (#702) */
	else
		say("bonds not loaded");
	close(k);
	close(m);
}

static void save_keys(void)
{
	unsigned char c[64];
	unsigned long h1, h2;
	int m, k, o = 0, n, same = 0;

	if (!keys_ok) return;		/* the stack runs without the card's */
	if ((m = open("/dev/mem", O_RDONLY)) < 0) return;
	h1 = hashmem(m, NVM);
	nap(100);			/* equal twice: the stack is not writing */
	h2 = hashmem(m, NVM);
	if (h1 != h2 || h1 == ~0UL) { close(m); save_at = time((time_t *) 0) + SAVE_S; return; }
	if ((k = open(KEYS, O_RDONLY)) >= 0) {
		same = hashmem(k, 0) == h1;
		close(k);
		if (same) { close(m); return; }
	}
	if ((k = open(KEYS ".new", O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0) {
		close(m);
		return;
	}
	n = 0;
	if (lseek(m, (off_t) NVM, SEEK_SET) != (off_t) -1)
		for (o = 0; o < NVMLEN; o += n) {
			n = NVMLEN - o > 64 ? 64 : NVMLEN - o;
			if (read(m, c, (size_t) n) != n
			    || write(k, c, (size_t) n) != n) break;
		}
	close(m);
	if (o == NVMLEN && close(k) == 0 && rename(KEYS ".new", KEYS) == 0)
		say("bonds saved");
	else {
		(void) unlink(KEYS ".new");
		if (o != NVMLEN) close(k);
	}
}

/* The bonds could not be loaded because the stack runs already ("ble
 * boot" loaded them, blehid -L): if the stack reports bonded hosts it has
 * the card's, and changes may go back to the card (blehid's rule).
 * Before, only a bleown that had loaded them saved them, which was never
 * after a boot: a pairing was lost at the next restart. */
static void stack_keys(void)
{
	static const unsigned char q[4] = { 0x01, 0xA3, 0xFC, 0 };
	unsigned char ev[100];
	int t, r;

	if (keys_ok || write(ble, q, 4) != 4) return;
	for (t = 0; t < 50; t++) {		/* 1 s for the answer */
		if ((r = (int) read(ble, ev, sizeof ev)) >= 8 && ev[1] == 0x0E
		    && ev[4] == 0xA3 && ev[5] == 0xFC) {
			if (ev[6] == 0 && ev[7] > 0) {
				keys_ok = 1;
				say("the stack has the bonds");
			}
			return;
		}
		nap(20);
	}
}

static void later(void)
{
	save_at = time((time_t *) 0) + SAVE_S;
}

/* ---- clients ---- */

static int find(int pid)
{
	int i;

	for (i = 0; i < BO_CLIENTS; i++)
		if (bo.role[i] != 0 && cl[i].pid == pid) return i;
	return -1;
}

/* A client is gone (it left, or its FIFO has no reader): its links end. */
static void leave(int i)
{
	unsigned short h[BO_CONNS];
	unsigned char p[7];
	int k, m;

	m = bo_drop(&bo, i, h, BO_CONNS);
	close(cl[i].fd);
	for (k = 0; k < m; k++) {
		p[0] = 0x01; p[1] = 0x93; p[2] = 0xFC; p[3] = 3;	/* terminate */
		p[4] = (unsigned char) h[k];
		p[5] = (unsigned char) (h[k] >> 8);
		p[6] = 0x13;			/* by the local user */
		(void) write(ble, p, 7);
	}
}

static void give(int i, const unsigned char *ev, int n)
{
	if (write(cl[i].fd, ev, (size_t) n) < 0 && errno == EPIPE)
		leave(i);		/* a full pipe (EAGAIN): this one is lost */
}

static void join(int pid, int role)
{
	char name[24], d[8];
	unsigned char ev[4] = { 0x04, 0xFE, 1, 0 };
	struct stat sb;
	int i, n = 0, p = pid, fd;

	if (find(pid) >= 0 || (role != BLEIO_CENTRAL && role != BLEIO_PERIPH)
	    || (i = bo_add(&bo, role)) < 0) {
		ev[3] = 1;
		i = -1;
	}
	memcpy(name, "/tmp/bleown.", 12);
	do d[n++] = (char) ('0' + p % 10); while ((p /= 10) > 0);
	for (p = 12; n > 0; ) name[p++] = d[--n];
	name[p] = 0;
	if ((fd = open(name, O_WRONLY | O_NONBLOCK)) >= 0
	    && (fstat(fd, &sb) < 0 || !S_ISFIFO(sb.st_mode))) {
		close(fd);		/* root writes only into a FIFO */
		fd = -1;
	}
	if (fd < 0) {
		if (i >= 0) (void) bo_drop(&bo, i, (unsigned short *) 0, 0);
		return;
	}
	if (i >= 0) { cl[i].pid = pid; cl[i].fd = fd; }
	(void) write(fd, ev, 4);
	if (i < 0) close(fd);
}

/* One request: [n][pid lo][pid hi][body] */
static void request(void)
{
	unsigned char b[96];
	unsigned char refuse[7];
	int n, i, pid, r;

	for (;;) {
		if (read(req, b, 1) != 1) return;
		n = b[0];
		if (n < 3 || n > 92) {	/* out of step: drop what waits */
			while (read(req, b, sizeof b) > 0) ;
			return;
		}
		if (read(req, b + 1, (size_t) n) != n) return;
		pid = b[1] | b[2] << 8;
		if (b[3] == 0xE0) { if (n >= 4) join(pid, b[4]); continue; }
		if ((i = find(pid)) < 0) continue;
		if (b[3] == 0xE1) { leave(i); continue; }
		if (b[3] == 0x01) {
			if (bo_cmd(&bo, i, b + 3, n - 2)) {
				bo_refusal(b + 3, refuse);
				give(i, refuse, 7);
				continue;
			}
			if (b[4] == 0x94 && b[5] == 0xFC) later();	/* clear */
			if (b[4] == 0xAA && b[5] == 0xFC) later();	/* forget */
		}
		r = (int) write(ble, b + 3, (size_t) (n - 2));
		if (r < 0 && b[3] == 0x01) {	/* the stack did not take it */
			bo_refusal(b + 3, refuse);
			refuse[3] = 0x1F;		/* unspecified error */
			give(i, refuse, 7);
		}
	}
}

static void events(void)
{
	unsigned char ev[100];
	unsigned m;
	int r, i, k;

	for (k = 0; k < 32 && (r = (int) read(ble, ev, sizeof ev)) >= 3; k++) {
		m = bo_route(&bo, ev, r);
		for (i = 0; i < BO_CLIENTS; i++)
			if (m & 1u << i) give(i, ev, r);
		if (r >= 7 && ev[1] == 0xFF && ev[3] == 0x01 && ev[4] == 0x04)
			later();		/* ACI 0x0401: pairing complete */
	}
}

static int fast(void)		/* a link or a scan that wants quick events */
{
	int i;

	for (i = 0; i < BO_CLIENTS; i++)
		if (bo.role[i] == BLEIO_CENTRAL
		    && (bo_links(&bo, i) || (bo.scanmask & 1u << i))) return 1;
	return 0;
}

/* The number of programs that are there: one that ended without leaving
 * (an app is stopped by a signal) is found by its process id. */
static int nclients(void)
{
	int i, n = 0;

	for (i = 0; i < BO_CLIENTS; i++) {
		if (bo.role[i] == 0) continue;
		if (kill((pid_t) cl[i].pid, 0) < 0 && errno == ESRCH) leave(i);
		else n++;
	}
	return n;
}

static void cleanup(int sig)
{
	(void) sig;
	save_keys();
	(void) unlink(BLEIO_REQ);
	_exit(0);
}

/* The FIFO: a live one means another bleown runs (then we are done).  Only
 * root's FIFO counts: /tmp is everyone's, and a file or a FIFO another user
 * left under this name would keep every Bluetooth program waiting for an
 * owner that is not there (security review 2026-12-28).  Root may remove it. */
static int own_fifo(void)
{
	struct stat sb;
	int w, ours;

	if ((w = open(BLEIO_REQ, O_WRONLY | O_NONBLOCK)) >= 0) {
		ours = fstat(w, &sb) == 0 && S_ISFIFO(sb.st_mode)
							&& sb.st_uid == 0;
		close(w);
		if (ours) return 1;
	}
	(void) unlink(BLEIO_REQ);
	if (mkfifo(BLEIO_REQ, 0660) < 0
	    || (req = open(BLEIO_REQ, O_RDONLY | O_NONBLOCK)) < 0
	    || (keep = open(BLEIO_REQ, O_WRONLY | O_NONBLOCK)) < 0) {
		say("cannot make " BLEIO_REQ);
		return -1;
	}
	(void) chmod(BLEIO_REQ, 0660);
	(void) chown(BLEIO_REQ, 0, BLE_GID);
	return 0;
}

int main(void)
{
	struct pollfd p;
	time_t idle, now;
	int t, r;

	/* Root in full: the user who started it must not be able to stop it
	 * with a signal under the other programs (it is set-uid). */
	(void) setuid(0);
	if ((r = own_fifo()) != 0) return r > 0 ? 0 : 1;
	bo_init(&bo);
	(void) signal(SIGPIPE, SIG_IGN);
	(void) signal(SIGTERM, cleanup);
	(void) signal(SIGINT, cleanup);
	load_keys();			/* before the stack starts */
	for (t = 0; (ble = open("/dev/ble", O_RDWR | O_NONBLOCK)) < 0; t++) {
		if (errno != EAGAIN || t == 60) {
			say("no Bluetooth stack: Settings > Bluetooth on");
			(void) unlink(BLEIO_REQ);
			return 1;
		}
		nap(50);
	}
	stack_keys();
	if ((t = fork()) < 0) { (void) unlink(BLEIO_REQ); return 1; }
	if (t > 0) return 0;		/* ready: the starter goes on */
	(void) setsid();
	if ((t = open("/dev/null", O_RDWR)) >= 0) {
		(void) dup2(t, 0); (void) dup2(t, 1); (void) dup2(t, 2);
		if (t > 2) close(t);
	}
	idle = time((time_t *) 0);
	for (;;) {
		p.fd = req; p.events = POLLIN; p.revents = 0;
		(void) poll(&p, 1, fast() ? 20 : 250);
		if (p.revents & POLLIN) request();
		events();
		now = time((time_t *) 0);
		if (save_at != 0 && now >= save_at) {
			save_at = 0;
			save_keys();
		}
		if (nclients() > 0) idle = now;
		else if (now - idle >= IDLE_S) cleanup(0);
	}
}
