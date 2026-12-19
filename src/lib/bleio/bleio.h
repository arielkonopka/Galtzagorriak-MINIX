/* bleio - a program's way to the Bluetooth stack: through `bleown`, the one
 * reader of /dev/ble, so that several programs can use Bluetooth at once
 * (the keyboard in blekbd, BLE Devices, blehid, #642).
 *
 * bleio_open() joins bleown (starting it when it is not running); the
 * read and write calls are then the same as on /dev/ble itself: write one
 * H4 command packet, read one event (0x04, code, length, parameters),
 * EAGAIN when none waits.  The events are those of this program's own
 * commands and links (see src/lib/bleown).  When bleown cannot be started
 * (not installed) the program opens /dev/ble itself, as before.
 */
#ifndef BLEIO_H
#define BLEIO_H

#define BLEIO_REQ	"/tmp/bleown"		/* the clients' requests */

struct bleio {
	int rfd, wfd;		/* events (a FIFO) and commands (a FIFO) */
	int keep;		/* our own write end of the events' FIFO */
	int via;		/* 1: through bleown, 0: /dev/ble itself */
};

#define BLEIO_CENTRAL	1	/* scans and connects out */
#define BLEIO_PERIPH	2	/* advertises and takes a host */

/* 0, or -1 with errno (ENXIO: no stack).  Waits for a stack that starts. */
int bleio_open(struct bleio *b, int role);
void bleio_close(struct bleio *b);
/* Like read(2) and write(2) on /dev/ble: the length, or -1 with errno. */
int bleio_read(const struct bleio *b, void *p, int max);
int bleio_write(const struct bleio *b, const void *p, int n);
/* Wrap a /dev/ble that the caller opened itself (host tests). */
void bleio_direct(struct bleio *b, int fd);

#endif
