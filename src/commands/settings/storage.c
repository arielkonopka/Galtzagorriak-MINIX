/* Storage (spec K.7, the user's wish 2026-12-03): the SD card's check.
 * A running system has no room to start fsck by hand (#399, #584), so the
 * card is checked at a start, before anything else runs:
 *	Check card	no | next start: /etc/.fsck-boot, which /etc/rc sees
 *			and hands to /etc/fsckrun (check and repair /usr and
 *			/home, then a restart; a locked /home is never
 *			touched).  Nothing restarts now: the next start does
 *			it, whenever that is.
 *	Last check	what the last start found: "clean", or "errors"
 *			(/etc/.fsck-errors, which /etc/rc leaves for the
 *			launcher's title)
 * Both rows are S_NOSAVE: the state is the flag files themselves.
 * setgroup runs as root.  RAM: none. */
#include <sys/types.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include "sgroup.h"

#define REQ	"/etc/.fsck-boot"
#define ERRS	"/etc/.fsck-errors"

const struct srow storage_rows[] = {
	{ "Check card", S_ENUM, S_NOSAVE, 0, 1, 1, "", "no|next start" },
	{ "Last check", S_TEXT, S_NOSAVE, 0, 0, 0, "", "" },
};

int storage_fn(int op, int row, void *buf)
{
	int fd;

	switch (op) {
	case SG_LOAD:
		sg_val[0] = access(REQ, F_OK) == 0;
		break;
	case SG_APPLY:
		if (row != 0) break;		/* (at boot: nothing to apply) */
		if (sg_val[0]) {
			if ((fd = open(REQ, O_WRONLY | O_CREAT, 0600)) >= 0)
				close(fd);
		} else
			(void) unlink(REQ);
		sync();
		break;
	case SG_TEXT:
		if (row == 1)
			strcpy((char *) buf,
			       access(ERRS, F_OK) == 0 ? "errors" : "clean");
		break;
	}
	return 0;
}
