/* holidayui - today's holiday and name day for the desk clock and the
 * lock screen (#493).
 *
 * The holiday comes from /usr/share/holidays and the name day from
 * /usr/share/namedays (src/lib/holiday) for the country of
 * /etc/flipper/region, "" without a file or a match.  The desk clock shows
 * both (holiday_only, nameday_today); the small lock screen and the clock
 * skins have one line, holiday_today: the holiday, else the name day.
 * Looked up once a day, and again when the region file changes (travel,
 * #670: one stat, no read): the two answers are kept (66 bytes of bss) for
 * the date and file time they were found for. */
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

static char hol[33], nam[33];

static void look_up(void)
{
	static int day = -1;
	static time_t rgt;
	struct stat st;
	time_t now = time((time_t *) NULL);
	struct tm *tm = localtime(&now);
	int key = (tm->tm_year * 12 + tm->tm_mon) * 32 + tm->tm_mday;
	char cc[8];
	int fd, n, i;

	if (stat("/etc/flipper/region", &st) < 0) st.st_mtime = 0;
	if (key == day && st.st_mtime == rgt) return;
	day = key;
	rgt = st.st_mtime;
	hol[0] = nam[0] = 0;
	strcpy(cc, "*");
	if ((fd = open("/etc/flipper/region", O_RDONLY)) >= 0) {
		n = (int) read(fd, cc, sizeof cc - 1);
		close(fd);
		for (i = 0; i < n && cc[i] > ' '; i++) ;
		cc[i < 0 ? 0 : i] = 0;
	}
	(void) hol_today(HOL_FILE, cc, tm->tm_year + 1900, tm->tm_mon + 1,
			 tm->tm_mday, hol, sizeof hol);
	(void) hol_today(NAME_FILE, cc, tm->tm_year + 1900, tm->tm_mon + 1,
			 tm->tm_mday, nam, sizeof nam);
}

const char *holiday_only(void)
{
	look_up();
	return hol;
}

const char *nameday_today(void)
{
	look_up();
	return nam;
}

const char *holiday_today(void)
{
	look_up();
	return hol[0] != 0 ? hol : nam;
}
