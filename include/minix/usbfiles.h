/* <minix/usbfiles.h> - "USB files": the MTP interface on demand (#572).
 *
 * The Flipper enumerates without its MTP interface, so a PC shows no "new
 * file device" at every start.  USBIOCSFILES 1 on /dev/mtpline (root)
 * disconnects from the bus for a moment and enumerates again with it; 0
 * takes it away the same way.  USBIOCGFILES reads the state.  QEMU: the
 * line is a serial port, the state is kept and nothing else happens.
 */
#ifndef _MINIX__USBFILES_H
#define _MINIX__USBFILES_H

#include <sys/ioctl.h>

#define USBIOCSFILES	_IOW('U', 1, int)
#define USBIOCGFILES	_IOR('U', 2, int)

/* "USB drive" (spec R10.3, usbdrive): 1 enumerates again as a mass storage
 * device alone, whose packets are the line's; 0 as before. */
#define USBIOCSDRIVE	_IOW('U', 3, int)
#define USBIOCGDRIVE	_IOR('U', 4, int)

#endif /* _MINIX__USBFILES_H */
