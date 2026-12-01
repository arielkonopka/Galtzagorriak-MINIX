/* cardlog - one line into the system log on the SD card (#558, the user's
 * request 2026-12-01): "2026-12-01 18:05:01Z TAG: text".  No daemon, no
 * stdio, nothing kept: each call opens /var/log/messages for appending,
 * writes the line in one write() (whole lines, also from several programs
 * at once) and closes it.  Past CARDLOG_MAX bytes the file becomes
 * messages.0 (the one before is dropped).  Errors are ignored: a log that
 * cannot be written must not stop the program. */
#ifndef CARDLOG_H
#define CARDLOG_H

#define CARDLOG_PATH	"/var/log/messages"
#define CARDLOG_OLD	"/var/log/messages.0"
#define CARDLOG_MAX	65536L

void cardlog(const char *tag, const char *text);
void cardlog3(const char *tag, const char *a, const char *b, const char *c);

#endif
