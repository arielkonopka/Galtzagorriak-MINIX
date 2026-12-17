/* holidayui - today's holiday for the lock screen (#493).
 *
 * holiday_today() returns "" or the name of today's holiday from
 * /usr/share/holidays (src/lib/holiday) for the country of
 * /etc/flipper/region, then (a day without a holiday) the name day from
 * /usr/share/namedays, "" without a file or a match.  The lock screen shows
 * it in place of the unlock hint.  Looked up once a day, and again when
 * the region file changes (travel, #670: one stat, no read): the answer is
 * kept (37 bytes of bss) for the date and file time it was found for. */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <pwd.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "holiday.h"
#include "winsrv.h"

#define HOL_FILE	"/usr/share/holidays"
#define NAME_FILE	"/usr/share/namedays"

const char *holiday_today(void)
{
	static char name[33];
	static int day = -1;
	static time_t rgt;
	struct stat st;
	time_t now = time((time_t *) NULL);
	struct tm *tm = localtime(&now);
	int key = (tm->tm_year * 12 + tm->tm_mon) * 32 + tm->tm_mday;
	char cc[8];
	int fd, n, i;

	if (stat("/etc/flipper/region", &st) < 0) st.st_mtime = 0;
	if (key == day && st.st_mtime == rgt) return name;
	day = key;
	rgt = st.st_mtime;
	name[0] = 0;
	strcpy(cc, "*");
	if ((fd = open("/etc/flipper/region", O_RDONLY)) >= 0) {
		n = (int) read(fd, cc, sizeof cc - 1);
		close(fd);
		for (i = 0; i < n && cc[i] > ' '; i++) ;
		cc[i < 0 ? 0 : i] = 0;
	}
	if (!hol_today(HOL_FILE, cc, tm->tm_year + 1900, tm->tm_mon + 1,
		       tm->tm_mday, name, sizeof name))
		hol_today(NAME_FILE, cc, tm->tm_year + 1900, tm->tm_mon + 1,
			  tm->tm_mday, name, sizeof name);
	return name;
}
