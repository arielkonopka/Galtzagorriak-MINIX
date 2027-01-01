/* winsrv - the window server of the desktop (spec K.8), see winsrv.c */
#ifndef GUI_WINSRV_H
#define GUI_WINSRV_H

#include <pwd.h>
#include <time.h>

/* extra: one more argument (a file to open, issue #413), or NULL. */
/* log: 1 write the records to stderr (GuiLog); WIN_LOCKED: the app is the
 * lock screen: it gets no keys, the hint line says how to unlock, and
 * Back, OK, Back in a row close it; win_run() then returns win_unlocked. */
#define WIN_LOCKED	2
extern const char win_unlocked[];
int launcher_rep_ms(void);	/* launcher.c: its Repeat period, ms (0 off) */
int gui_gid(void);		/* launcher.c: the gid of group gui, or -1 */
#define BLINK_MS	1000
int clock_blinks(void);		/* launcher.c: BLINK_MS, a program of the RUNNING
				 * page is there or the USB files are on; more:
				 * the same in the dark; 0 */
char *win_run(const char *label, const char *cmd, struct passwd *pw,
	      int log, char *extra);
int win_next(char **label, char **file);
int win_pending(void);
void win_reap(int now);

/* Today's holiday and name day, "" for none; holiday_today() is the holiday,
 * else the name day (holidayui.c, #493). */
const char *holiday_only(void);
const char *nameday_today(void);
const char *holiday_today(void);

/* The desk clock's temperature, "" for none (tempui.c). */
const char *temp_now(time_t now);
int temp_wait(time_t now);	/* ms to a redraw it wants, -1: none */
void temp_fresh(void);		/* the next temp_now() reads again */

#endif /* GUI_WINSRV_H */
