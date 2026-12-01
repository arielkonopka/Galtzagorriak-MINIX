/* cardlog: see cardlog.h */
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "cardlog.h"

int rename(const char *, const char *);

static char *num(char *p, unsigned v, int w)	/* w digits, zero-padded */
{
	p += w;
	while (w-- > 0) { *--p = (char) ('0' + v % 10); v /= 10; }
	return p;
}

void cardlog3(const char *tag, const char *a, const char *b, const char *c)
{
	char line[160];
	struct stat st;
	struct tm *t;
	time_t now = time((time_t *) 0);
	int fd, n = 0;
	const char *parts[4];
	int i;

	t = gmtime(&now);
	if (t != (struct tm *) 0) {
		num(line, (unsigned) t->tm_year + 1900, 4); line[4] = '-';
		num(line + 5, (unsigned) t->tm_mon + 1, 2); line[7] = '-';
		num(line + 8, (unsigned) t->tm_mday, 2); line[10] = ' ';
		num(line + 11, (unsigned) t->tm_hour, 2); line[13] = ':';
		num(line + 14, (unsigned) t->tm_min, 2); line[16] = ':';
		num(line + 17, (unsigned) t->tm_sec, 2); line[19] = 'Z';
		line[20] = ' ';
		n = 21;
	}
	parts[0] = tag; parts[1] = a; parts[2] = b; parts[3] = c;
	for (i = 0; i < 4; i++) {
		const char *p = parts[i];

		if (p == (const char *) 0) continue;
		while (*p != 0 && n < (int) sizeof line - 2) {
			line[n++] = *p == '\n' ? ' ' : *p;
			p++;
		}
		if (i == 0) {
			if (n < (int) sizeof line - 3) { line[n++] = ':'; line[n++] = ' '; }
		}
	}
	line[n++] = '\n';
	if (stat(CARDLOG_PATH, &st) == 0 && st.st_size > CARDLOG_MAX)
		(void) rename(CARDLOG_PATH, CARDLOG_OLD);
	if ((fd = open(CARDLOG_PATH, O_WRONLY | O_APPEND | O_CREAT, 0666)) < 0)
		return;
	(void) write(fd, line, (size_t) n);
	(void) close(fd);
}

void cardlog(const char *tag, const char *text)
{
	cardlog3(tag, text, (const char *) 0, (const char *) 0);
}
