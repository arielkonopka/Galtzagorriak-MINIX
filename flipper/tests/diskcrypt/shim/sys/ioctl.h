/* The PC has no MINIX <sys/ioctl.h>: the same macros under the glibc names. */
#include_next <sys/ioctl.h>
#ifndef _IORW
#define _IORW(x, y, t)	_IOWR(x, y, t)
#endif

#ifndef U8_T_DEFINED
#define U8_T_DEFINED
typedef unsigned char u8_t;
#endif
