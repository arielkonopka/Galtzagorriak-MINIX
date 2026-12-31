/* winfit - do an app's windows fit the desktop?  (spec K.8)
 *
 * Usage:	winfit <records
 *
 * Reads the records a window app writes (its fd 4) and takes them in with the
 * desktop's own parser, winrec.c: one line a window with its rows, bytes and
 * the string pool, and exit status 1 if the desktop would say "bad window". */
#include <stdio.h>
#include <string.h>
#include "../../gui/winrec.h"

int main(void)
{
	static struct wr_win w;
	char line[1024], *f[WR_FIELDS];
	int n, len, r, bad = 0, wins = 0, in = 0;

	while (fgets(line, sizeof line, stdin) != NULL) {
		len = (int) strlen(line);
		if (len > 0 && line[len - 1] == '\n') line[len - 1] = 0;
		if (len >= WR_LINE) {
			printf("too long a record (%d): %.40s...\n", len, line);
			w.bad = 1;
			continue;
		}
		n = wr_split(line, f, WR_FIELDS);
		r = n < 0 ? WR_BAD : wr_record(in ? &w : NULL, f, n, len);
		if (r == WR_START) {
			wr_start(&w, f, n, len);
			in = 1;
			continue;
		}
		if (n < 1 || strcmp(f[0], "show") != 0) {
			if (r == WR_BAD && !w.bad) {
				printf("refused: %s %s\n", n > 0 ? f[0] : "?",
					n > 1 ? f[1] : "");
				w.bad = 1;
			}
			continue;
		}
		wins++;
		in = 0;
		printf("%-8s %2d of %d rows, %3d of %d bytes, %3d of %d in the pool%s\n",
			w.pool, w.nrows, WR_ROWS, w.bytes, WR_BYTES, w.used,
			WR_POOL, r == WR_SHOW ? "" : "  BAD WINDOW");
		if (r != WR_SHOW) bad++;
	}
	printf("winfit: %d windows, %d bad\n", wins, bad);
	return bad != 0 || wins == 0;
}
