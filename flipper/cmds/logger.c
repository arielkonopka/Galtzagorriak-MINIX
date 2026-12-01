/* logger - a line into the system log on the SD card (#558)
 *
 *	logger TAG [TEXT ...]	"YYYY-MM-DD HH:MM:SSZ TAG: TEXT" appended to
 *				/var/log/messages (cardlog, src/lib/cardlog);
 *				without TEXT, standard input's first line
 *
 * For scripts (/etc/rc logs every start with its reset cause).  Exit
 * status: 0, 2 usage. */
#include <sys/types.h>
#include <string.h>
#include <unistd.h>
#include "cardlog.h"

int main(int argc, char **argv)
{
	char text[128];
	int i, n = 0, r;

	if (argc < 2) {
		(void) write(2, "usage: logger TAG [TEXT ...]\n", 29);
		return 2;
	}
	if (argc == 2) {		/* the first line of standard input */
		while (n < (int) sizeof text - 1 && (r = (int) read(0, text + n, 1)) == 1
		       && text[n] != '\n') n++;
	} else
		for (i = 2; i < argc; i++) {
			int l = (int) strlen(argv[i]);

			if (n > 0 && n < (int) sizeof text - 1) text[n++] = ' ';
			if (l > (int) sizeof text - 1 - n) l = (int) sizeof text - 1 - n;
			memcpy(text + n, argv[i], (size_t) l);
			n += l;
		}
	text[n] = 0;
	cardlog(argv[1], text);
	return 0;
}
