/* <minix/gpio.h> - ioctls of /dev/gpio, the Flipper's header pins
 * (Galtzagorriak MINIX).  Reads and writes of /dev/gpio are described in
 * kernel/arm/flipdev.c; these are the timed operations a process cannot
 * do by itself.
 */
#ifndef _MINIX_GPIO_H
#define _MINIX_GPIO_H

#include <sys/ioctl.h>

#define GPIO_DHT_MAX	90	/* segments kept: an answer has 84 */

/* GPIOCDHT (#358): one read of an AM2301 / DHT21 / DHT22 on a header pin.
 * The kernel pulls the pin low for 1.1 ms, lets it go (input with the
 * pull-up), then times the sensor's answer: n levels (segments) of us[]
 * microseconds each, alternating, the first at level first.  The capture
 * ends 200 us after the last change (the line idles high), or when us[] is
 * full.  Interrupts stay enabled; the device task is busy for about 7 ms.
 * EBUSY while the pin is watched for edges, is an output or is a
 * peripheral's.  With GPIO_DHT_FREE added to the pin also while it is an
 * input or an ADC stream runs: for a reader nobody asked at that moment
 * (the desk clock), which must not take away what another program set.
 * The sensor needs 2 s between reads; the caller waits (no state in the
 * kernel's RAM).  Decode with src/lib/dht. */
#define GPIO_DHT_FREE	0x100

struct gpio_dht {
	int pin;			/* in: 0..7, the order of gpio(1) */
	int n;				/* out: segments in us[] */
	int first;			/* out: level of us[0] (0 or 1) */
	unsigned short us[GPIO_DHT_MAX];	/* out */
};

#define GPIOCDHT	_IORW('G', 1, struct gpio_dht)

#endif /* _MINIX_GPIO_H */
