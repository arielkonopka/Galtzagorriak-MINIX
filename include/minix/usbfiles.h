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

#endif /* _MINIX__USBFILES_H */
