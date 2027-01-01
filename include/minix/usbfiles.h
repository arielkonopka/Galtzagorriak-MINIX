/* <minix/usbfiles.h> - "USB files": the MTP interface on demand (#572).
 *
 * The Flipper enumerates without its MTP interface, so a PC shows no "new
 * file device" at every start.  USBIOCSFILES 1 on /dev/mtpline (root)
 * disconnects from the bus for a moment and enumerates again with it; 0
 * takes it away the same way.  USBIOCGFILES reads the state; open the
 * line O_RDONLY for it: an open for writing is a new mtpd's and drops what
 * the last one left half sent.  QEMU: the line is a serial port, the state
 * is kept and nothing else happens.
 */
#ifndef _MINIX__USBFILES_H
#define _MINIX__USBFILES_H

#include <sys/ioctl.h>

#define USBIOCSFILES	_IOW('U', 1, int)
#define USBIOCGFILES	_IOR('U', 2, int)

/* "USB drive" (spec R10.3, usbdrive): 1 enumerates again as a mass storage
 * device alone, whose packets are the line's; 0 as before.  USB_AS_U2F
 * (R17.1): a FIDO U2F HID device alone; the line carries its 64 byte
 * reports, one frame each.  USB_AS_CCID: a smart card reader alone; the
 * line carries its bulk messages, and event frames its slot changes (the
 * interrupt endpoint).  USB_AS_MIDI: a USB-MIDI device alone; the line
 * carries its 4 byte event packets, one or more per frame, and a write is
 * one whole frame that never waits (dropped when the computer reads
 * nothing).  A kernel without a value takes it for 1, so ask with
 * USBIOCGDRIVE afterwards. */
#define USBIOCSDRIVE	_IOW('U', 3, int)
#define USBIOCGDRIVE	_IOR('U', 4, int)
#define USB_AS_NORMAL	0
#define USB_AS_DRIVE	1
#define USB_AS_U2F	2
#define USB_AS_CCID	3
#define USB_AS_MIDI	4

#endif /* _MINIX__USBFILES_H */
