/* The PC's stand-in for <minix/partition.h>: the types, and bread/bwrite
 * on a file (the "card" image), counted in sectors. */
#ifndef SHIM_PARTITION_H
#define SHIM_PARTITION_H
#include <stdint.h>
#include <unistd.h>
#include <sys/ioctl.h>
struct part_range { uint32_t first, count; };
#define DIOCGETPS 0x6400b
static inline int bread(int fd, unsigned long sector, void *buf, unsigned count)
{
	return pread(fd, buf, count * 512, (off_t) sector * 512) == (ssize_t) (count * 512) ? 0 : -1;
}
static inline int bwrite(int fd, unsigned long sector, const void *buf, unsigned count)
{
	return pwrite(fd, buf, count * 512, (off_t) sector * 512) == (ssize_t) (count * 512) ? 0 : -1;
}
#endif
