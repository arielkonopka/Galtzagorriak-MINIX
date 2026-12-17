/* groups.c - the groups of the system settings (spec K.7), in the order of
 * the launcher's SETTINGS page.  A switch, not a table of pointers: a
 * pointer table would be relocated into RAM in a PIC program. */
#include <string.h>
#include "sgroup.h"

short sg_val[SG_ROWS];

static const char names[SG_N][10] = { "display", "sound", "led", "time",
	"power", "region", "about", "bluetooth", "usb", "storage" };
static const char titles[SG_N][14] = { "Display", "Sound & Vibro", "LED",
	"Time & Date", "Power-off", "Region", "About", "Bluetooth", "USB",
	"Storage" };

const char *sg_name(int g)
{
	return names[g];
}

const char *sg_title(int g)
{
	return titles[g];
}

int sg_find(const char *name)
{
	int g;

	for (g = 0; g < SG_N; g++) if (strcmp(names[g], name) == 0) return g;
	return -1;
}

const struct srow *sg_rows(int g, int *n)
{
	switch (g) {
	case 0: *n = 3; return display_rows;
	case 1: *n = 3; return sound_rows;
	case 2: *n = 3; return led_rows;
	case 3: *n = 5; return time_rows;
	case 4: *n = 10; return power_rows;
	case 5: *n = 4; return region_rows;
	case 6: *n = 8; return about_rows;
	case 7: *n = 3; return bluetooth_rows;
	case 8: *n = 1; return usb_rows;
	default: *n = 2; return storage_rows;
	}
}

int sg_call(int g, int op, int row, void *buf)
{
	switch (g) {
	case 0: return display_fn(op, row, buf);
	case 1: return sound_fn(op, row, buf);
	case 2: return led_fn(op, row, buf);
	case 3: return time_fn(op, row, buf);
	case 4: return power_fn(op, row, buf);
	case 5: return region_fn(op, row, buf);
	case 6: return about_fn(op, row, buf);
	case 7: return bluetooth_fn(op, row, buf);
	case 8: return usb_fn(op, row, buf);
	default: return storage_fn(op, row, buf);
	}
}
