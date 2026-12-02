/* info - "About" app: system name, version, uptime (page 1); Left and Right
 * (or Up and Down) go on to the space on the card, RAM and flash (#513).
 * The numbers come from statfs() and MEMINFO (free -v), not from df. */
#include <lib.h>
#include <sys/types.h>
#include <sys/statfs.h>
#include <minix/callnr.h>
#include <string.h>
#include <sys/times.h>
#include <sys/utsname.h>
#include <signal.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>
#include <minix/gzversion.h>
#include "gui.h"

static void tick(int sig)
{
	signal(SIGALRM, tick);
}

#define NPAGE 4

/* KB as "812 KB", "512 MB" or "27 GB" */
static void kbs(char *out, long kb)
{
	if (kb >= 10L * 1024 * 1024) sprintf(out, "%ld GB", kb >> 20);
	else if (kb >= 10L * 1024) sprintf(out, "%ld MB", kb >> 10);
	else sprintf(out, "%ld KB", kb);
}

static void card_page(void)
{
	static const char *const mp[3] = { "/", "/usr", "/home" };
	struct statfs st;
	char line[40], a[12], b[12];
	int i;

	for (i = 0; i < 3; i++) {
		if (statfs(mp[i], &st) != 0) {
			sprintf(line, "%s: not mounted", mp[i]);
		} else {
			kbs(a, st.f_bfree * (st.f_bsize / 1024));
			kbs(b, st.f_blocks * (st.f_bsize / 1024));
			sprintf(line, "%s %s of %s%s", mp[i], a, b,
				st.f_flag & ST_ESTIMATE ? "~" : "");
		}
		gui_center(14 + 10 * i, line, 0);
	}
	gui_center(44, "free of the whole", 0);
}

static void ram_page(void)
{
	message m;
	char line[40];
	int total;

	m.m1_p1 = NULL;
	m.m1_i1 = 0;
	m.m1_i2 = 0;
	if ((total = _syscall(MM, MEMINFO, &m)) < 0) {
		gui_center(26, "no answer from MM", 0);
		return;
	}
	sprintf(line, "RAM free %d KB", total / 1024);
	gui_center(18, line, 0);
	sprintf(line, "largest hole %d KB", m.m2_i1 / 1024);
	gui_center(30, line, 0);
}

static void flash_page(void)
{
	message m;
	struct fcinfo fi;
	struct fccount fc;
	char line[40];

	m.m1_p1 = (char *) &fi;
	m.m1_i1 = 0;
	m.m1_i2 = MI_FCACHE;
	if (_syscall(MM, MEMINFO, &m) == 0) {
		sprintf(line, "installed %d: %lu of %lu KB", fi.inst_entries,
			fi.inst_used / 1024, fi.inst_size / 1024);
		gui_center(12, line, 0);
		sprintf(line, "cache %d: %lu of %lu KB", fi.entries,
			fi.used / 1024, fi.size / 1024);
		gui_center(22, line, 0);
		sprintf(line, "CPU2 from %08lx", fi.sfsa);
		gui_center(42, line, 0);
	}
	m.m1_p1 = (char *) &fc;
	m.m1_i1 = -1;
	m.m1_i2 = MI_FCBUDGET;
	if (_syscall(MM, MEMINFO, &m) == 0) {
		sprintf(line, "erased today %lu of %lu", fc.today, fc.budget);
		gui_center(32, line, 0);
	}
}

int main(void)
{
	struct utsname u;
	struct tms t;
	char line[40];
	long up;
	int k, page = 0;

	if (gui_open() < 0) return 1;
	signal(SIGALRM, tick);
	uname(&u);
	do {
		up = times(&t) / CLK_TCK;
		gui_clear();
		gui_title(page == 0 ? "ABOUT" : page == 1 ? "CARD" :
			  page == 2 ? "RAM" : "FLASH");
		if (page == 0) {
		/* 32 columns: one fact per line (user, 2026-11-16) */
		sprintf(line, "%s %s", u.sysname, u.release);
		gui_center(10, line, 0);
		gui_center(18, "based on " GZ_BASE, 0);
		sprintf(line, "on %s, ABI %d", u.machine, GZ_ABI);
		gui_center(26, line, 0);
		sprintf(line, "host %.26s", u.nodename);
		gui_center(34, line, 0);
		sprintf(line, "up %ld:%02ld:%02ld", up / 3600, up / 60 % 60, up % 60);
		gui_center(42, line, 0);
		} else if (page == 1) card_page();
		else if (page == 2) ram_page();
		else flash_page();
		/* the galtzagorriak's question, under the system's facts
		 * (the user, 2026-12-01): "what to do?" */
		sprintf(line, "%s<> %d/%d  BACK", page == 0 ? "Zer egin?  " : "",
			page + 1, NPAGE);
		gui_center(54, line, 0);
		gui_flush();
		/* the uptime ticks: redraw every second (the key read gives
		 * EINTR at the alarm); keys other than Back change nothing */
		alarm(1);
		while ((k = gui_key()) != 0 && k != KEY_BACK) {
			if (k == KEY_RIGHT || k == KEY_DOWN) break;
			if (k == KEY_LEFT || k == KEY_UP) break;
		}
		alarm(0);
		if (k == KEY_RIGHT || k == KEY_DOWN) page = (page + 1) % NPAGE;
		else if (k == KEY_LEFT || k == KEY_UP)
			page = (page + NPAGE - 1) % NPAGE;
	} while (k != KEY_BACK);
	return 0;
}
