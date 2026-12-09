/* homelock - the screens of the encrypted /home (issue #584).
 *
 *	homelock DEV RESCUE	"/home locked": /etc/homeopen runs it when the
 *				key cannot be loaded.  Menu: unlock with the key
 *				file in Rescue (its passphrase from the keyboard
 *				here, or a line on the USB console), USB files
 *				(to put the key file into Rescue from a
 *				computer), Format the card (all of /home is
 *				lost: asked twice), Continue without /home.
 *	homelock new DEV FILE	a new key (first onboarding, Format): makes the
 *				passphrase (dckey gen), shows it once in groups
 *				of four, on the LCD and on the console, and when
 *				the user says it is saved makes the key and the
 *				wrapped key file FILE (dckey new -p).
 *
 * Exit status, locked: 0 unlocked (the key is stored and loaded), 3 go on
 * without /home, 4 format, 1 an error.  new: 0 done, 1 failed or cancelled.
 *
 * The passphrase is never kept: it goes to dckey through a pipe and out of
 * the buffer.  Nothing is written to the card here.  RAM: all stack but
 * gui.c's frame buffer.  Style: Pine, a black title bar and a hint line.
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "gui.h"

#define DCKEY		"/bin/dckey"
#define HINT_Y		57
#define PASS_MAX	32
#define BLOB_LEN	68

static struct gui_in in;
static int con = 1;			/* the console still gives lines */

/*---------------------------------------------------------------------------*
 *				screens					     *
 *---------------------------------------------------------------------------*/
static void hint(const char *s)
{
	gui_hline(0, GUI_W - 1, HINT_Y - 2, 1);
	gui_text(1, HINT_Y, s, 0);
}

/* The next button, or GUI_FD when a line is waiting on the console (read
 * into line, without its end; "" for an empty one). */
static int next(char *line, int size)
{
	int k, n;

	k = gui_wait(&in, 0, -1, con ? 0 : -1);
	if (k != GUI_FD) return k & 0x3F;
	n = (int) read(0, line, size - 1);
	if (n <= 0) {			/* end of file: no console */
		con = 0;
		return 0;
	}
	while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) n--;
	line[n] = 0;
	return GUI_FD;
}

static void note(const char *title, const char *a, const char *b, const char *h)
{
	char line[PASS_MAX + 2];
	int k;

	gui_clear();
	gui_title(title);
	gui_center(18, a, 0);
	if (b != NULL) gui_center(28, b, 0);
	hint(h != NULL ? h : "Any key");
	gui_flush();
	do k = next(line, sizeof line); while (k == 0 && con);
}

/* A menu: the selected row is a full bar.  The item OK was pressed on; or
 * -2 with a console line in line.  Back does nothing: nothing here may
 * end by accident. */
static int menu(const char *title, const char *status, const char *const *item,
		int n, char *line, int size)
{
	int sel = 0, i, k;

	for (;;) {
		gui_clear();
		gui_title(title);
		gui_text(2, 10, status, 0);
		for (i = 0; i < n; i++) {
			int y = 20 + i * 9;

			if (i == sel) gui_fill(0, y - 1, GUI_W - 1, y + 6, 1);
			gui_text(4, y, item[i], i == sel);
		}
		hint("OK select");
		gui_flush();
		k = next(line, size);
		if (k == GUI_FD) return -2;
		if (k == KEY_UP) sel = (sel + n - 1) % n;
		if (k == KEY_DOWN) sel = (sel + 1) % n;
		if (k == KEY_OK) return sel;
	}
}

/* No / Yes, No first and the one a stray OK picks. */
static int yesno(const char *title, const char *a, const char *b)
{
	char line[PASS_MAX + 2];
	int yes = 0, k;

	for (;;) {
		gui_clear();
		gui_title(title);
		gui_center(14, a, 0);
		gui_center(24, b, 0);
		gui_fill(20, 38, 55, 46, !yes);
		gui_text(32, 40, "No", !yes);
		gui_fill(72, 38, 107, 46, yes);
		gui_text(82, 40, "Yes", yes);
		hint("Left Right  OK select");
		gui_flush();
		k = next(line, sizeof line);
		if (k == KEY_LEFT || k == KEY_RIGHT) yes = !yes;
		if (k == KEY_BACK) return 0;
		if (k == KEY_OK) return yes;
	}
}

/* The passphrase keyboard: every character the generator can make (the 88
 * of the on-screen keyboard without the two quotes; tests/diskcrypt checks
 * that these pages are exactly dc_charset), 3 rows of 10 on 4 pages. */
/* KB-PAGES */
static const char *const kb_page[4] = {
	"abcdefghijklmnopqrstuvwxyz.,-_",
	"ABCDEFGHIJKLMNOPQRSTUVWXYZ/:;!",
	"0123456789?@#&*()+=<          ",
	">[]%$~^|                      "
};
/* END-KB-PAGES */
static const char *const kb_fn[4] = { "Page", "Bksp", "Clr", "Done" };

/* Edit buf (at most max - 1 characters).  1 done, 0 Back, 2 a console line
 * came (in buf). */
static int keyboard(const char *title, char *buf, int max)
{
	char line[PASS_MAX + 2], star[PASS_MAX + 2];
	int page = 0, cx = 0, cy = 0, len = (int) strlen(buf), r, c, w, k;

	for (;;) {
		gui_clear();
		gui_title(title);
		/* typed characters are hidden but the last, as a password field */
		memset(star, '*', len);
		star[len] = 0;
		if (len > 0) star[len - 1] = buf[len - 1];
		gui_text(2, 10, star, 0);
		gui_vline(2 + len * 4, 9, 15, 1);
		for (r = 0; r < 3; r++)
			for (c = 0; c < 10; c++) {
				char s[2];

				s[0] = kb_page[page][r * 10 + c];
				s[1] = 0;
				if (s[0] == ' ') continue;
				if (r == cy && c == cx) gui_fill(3 + c * 12, 21 + r * 10,
						10 + c * 12, 28 + r * 10, 1);
				gui_text(5 + c * 12, 22 + r * 10, s, r == cy && c == cx);
			}
		for (c = 0; c < 4; c++) {
			if (cy == 3 && c == cx) gui_fill(c * 32, 52, c * 32 + 30, 58, 1);
			gui_text(3 + c * 32, 53, kb_fn[c], cy == 3 && c == cx);
		}
		gui_flush();
		w = cy < 3 ? 10 : 4;
		k = next(line, sizeof line);
		if (k == GUI_FD) {
			strncpy(buf, line, max - 1);
			buf[max - 1] = 0;
			return 2;
		}
		if (k == KEY_BACK) return 0;
		if (k == KEY_UP) cy = (cy + 3) % 4;
		if (k == KEY_DOWN) cy = (cy + 1) % 4;
		if (k == KEY_LEFT) cx = (cx + w - 1) % w;
		if (k == KEY_RIGHT) cx = (cx + 1) % w;
		if (cy == 3 && cx > 3) cx = 3;
		if (k != KEY_OK) continue;
		if (cy < 3) {
			c = kb_page[page][cy * 10 + cx];
			if (c != ' ' && len < max - 1) {
				buf[len++] = (char) c;
				buf[len] = 0;
			}
		} else switch (cx) {
		case 0: page = (page + 1) % 4; break;
		case 1: if (len > 0) buf[--len] = 0; break;
		case 2: len = 0; buf[0] = 0; break;
		default: return len > 0;
		}
	}
}

/*---------------------------------------------------------------------------*
 *				programs				     *
 *---------------------------------------------------------------------------*/
/* Run argv; input (or NULL) to its standard input, its standard output into
 * out (size bytes, NUL ended; or NULL: dropped).  The exit status, or -1. */
static int run(char *const argv[], const char *input, char *out, int size)
{
	int in_p[2], out_p[2], pid, st, n = 0, r;

	if (pipe(in_p) < 0) return -1;
	if (pipe(out_p) < 0) {
		close(in_p[0]); close(in_p[1]);
		return -1;
	}
	if ((pid = fork()) < 0) {
		close(in_p[0]); close(in_p[1]); close(out_p[0]); close(out_p[1]);
		return -1;
	}
	if (pid == 0) {
		int nul = open("/dev/null", O_WRONLY);

		dup2(in_p[0], 0);
		dup2(out ? out_p[1] : nul, 1);
		dup2(nul, 2);
		close(in_p[0]); close(in_p[1]); close(out_p[0]); close(out_p[1]);
		execv(argv[0], argv);
		_exit(127);
	}
	close(in_p[0]);
	close(out_p[1]);
	signal(SIGPIPE, SIG_IGN);
	if (input != NULL) r = (int) write(in_p[1], input, strlen(input));
	close(in_p[1]);
	(void) r;
	if (out != NULL) {
		while (n < size - 1 && (r = (int) read(out_p[0], out + n, size - 1 - n)) > 0)
			n += r;
		out[n] = 0;
	}
	close(out_p[0]);
	if (waitpid(pid, &st, 0) < 0) return -1;
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* A key file in dir (*.gzkey, 68 bytes, GZKB): its path, 1; else 0. */
static int keyfile(const char *dir, char *path, int size)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	unsigned char b[BLOB_LEN + 1];
	int found = 0, fd, n, l;

	if (d == NULL) return 0;
	while (!found && (e = readdir(d)) != NULL) {
		l = (int) strlen(e->d_name);
		if (l < 7 || strcmp(e->d_name + l - 6, ".gzkey") != 0) continue;
		if ((int) strlen(dir) + 1 + l >= size) continue;
		strcpy(path, dir);
		strcat(path, "/");
		strcat(path, e->d_name);
		if ((fd = open(path, O_RDONLY)) < 0) continue;
		n = (int) read(fd, b, sizeof b);
		close(fd);
		found = n == BLOB_LEN && memcmp(b, "GZKB", 4) == 0;
	}
	closedir(d);
	return found;
}

/*---------------------------------------------------------------------------*
 *				/home locked				     *
 *---------------------------------------------------------------------------*/
/* The key file's passphrase: 0 the key is loaded, else a message shown. */
static int unlock(const char *dev, const char *file, const char *pass)
{
	char in_s[PASS_MAX + 3];
	char *const argv[] = { DCKEY, "restore", (char *) dev, (char *) file, NULL };
	int st;

	gui_clear();
	gui_title("/home locked");
	gui_center(26, "Unlocking...", 0);
	gui_flush();
	strncpy(in_s, pass, PASS_MAX);
	in_s[PASS_MAX] = 0;
	strcat(in_s, "\n");
	st = run(argv, in_s, NULL, 0);
	memset(in_s, 0, sizeof in_s);
	if (st == 0) return 0;
	if (st == 4) note("/home locked", "Wrong passphrase,",
			  "or not this card's key", NULL);
	else note("/home locked", "The key file did not work", NULL, NULL);
	return -1;
}

/* USB files with only Rescue (the PC puts the key file there): needs the
 * USB tools of #572; without them a note says where to turn it on. */
static void usb(void)
{
	char line[PASS_MAX + 2];
	char *const on[] = { "/bin/usbfiles", "on", NULL };
	char *const off[] = { "/bin/usbfiles", "off", NULL };
	char *const dd[] = { "/bin/devd", NULL };
	struct stat sb;
	int pid, k;

	if (stat("/bin/usbfiles", &sb) < 0 || stat("/bin/devd", &sb) < 0) {
		note("USB files", "Settings > USB files", "once the system is up", NULL);
		return;
	}
	if ((pid = fork()) == 0) {		/* what starts mtpd, as rc would */
		execv(dd[0], dd);
		_exit(127);
	}
	run(on, NULL, NULL, 0);
	gui_clear();
	gui_title("USB files: Rescue");
	gui_center(16, "Connect the cable and", 0);
	gui_center(26, "put the key file into", 0);
	gui_center(36, "the storage \"Rescue\"", 0);
	hint("Back: done");
	gui_flush();
	do k = next(line, sizeof line); while (k != KEY_BACK && con);
	run(off, NULL, NULL, 0);
	if (pid > 0) {
		kill(pid, SIGTERM);
		waitpid(pid, NULL, 0);
	}
}

static int locked_screen(const char *dev, const char *rescue)
{
	static const char *const item[4] = {
		"Unlock with the key file", "USB files (Rescue)",
		"Format the card", "Continue without /home"
	};
	char path[64], line[PASS_MAX + 2], pass[PASS_MAX + 2], status[34];
	int have, c, k;

	for (;;) {
		have = keyfile(rescue, path, sizeof path);
		if (have)
			snprintf(status, sizeof status, "Key file: %s",
				 strrchr(path, '/') + 1);
		else
			strcpy(status, "No key file in Rescue");
		c = menu("/home locked", status, item, 4, line, sizeof line);
		if (c == -2) {			/* a passphrase typed on the console */
			if (!have) {
				note("/home locked", "No key file in Rescue", NULL, NULL);
				continue;
			}
			if (unlock(dev, path, line) == 0) return 0;
			continue;
		}
		if (c == 0) {
			if (!have) {
				note("/home locked", "No key file in Rescue.",
				     "Use USB files, or Back", "Any key");
				continue;
			}
			pass[0] = 0;
			k = keyboard("Passphrase", pass, sizeof pass);
			if (k == 0) continue;
			if (unlock(dev, path, pass) == 0) {
				memset(pass, 0, sizeof pass);
				return 0;
			}
			memset(pass, 0, sizeof pass);
		} else if (c == 1) {
			usb();
		} else if (c == 2) {
			if (yesno("Format the card?", "ALL files in /home are lost",
				  "(Rescue and the system stay)")
			    && yesno("Format the card?", "Really? A new key, an empty",
				     "/home. This cannot be undone"))
				return 4;
		} else {
			return 3;
		}
	}
}

/*---------------------------------------------------------------------------*
 *				a new key				     *
 *---------------------------------------------------------------------------*/
static int new_screen(const char *dev, const char *file)
{
	char pass[PASS_MAX + 2], in_s[PASS_MAX + 3];
	char *const gen[] = { DCKEY, "gen", NULL };
	char *const mk[] = { DCKEY, "new", "-p", (char *) dev, (char *) file, NULL };
	char line[PASS_MAX + 2];
	int n, i, k, st;

	if (run(gen, NULL, pass, sizeof pass) != 0) return 1;
	n = (int) strlen(pass);
	while (n > 0 && (pass[n - 1] == '\n' || pass[n - 1] == '\r')) pass[--n] = 0;
	if (n < 12) return 1;
	printf("\nThe passphrase of the new key (write it down, e.g. into KeePass,\n"
	       "together with the key file; it is shown only now):\n\n    %s\n\n"
	       "Press Enter here, or OK on the Flipper, when it is saved.\n", pass);
	fflush(stdout);
	for (;;) {
		gui_clear();
		gui_title("New key: passphrase");
		for (i = 0; i < n; i += 8) {
			char row[10];
			int m = n - i < 8 ? n - i : 8, j, o = 0;

			for (j = 0; j < m; j++) {
				if (j == 4) row[o++] = ' ';
				row[o++] = pass[i + j];
			}
			row[o] = 0;
			gui_text_big(28, 11 + i / 8 * 14, row, 2);
		}
		hint("Write it down.  OK: saved");
		gui_flush();
		k = next(line, sizeof line);
		if (k == GUI_FD) break;			/* Enter on the console */
		if (k != KEY_OK) continue;
		if (yesno("New key", "Is the passphrase saved?", "It is not shown again"))
			break;
	}
	gui_clear();
	gui_title("New key");
	gui_center(26, "Making the key...", 0);
	gui_flush();
	strcpy(in_s, pass);
	strcat(in_s, "\n");
	memset(pass, 0, sizeof pass);
	st = run(mk, in_s, NULL, 0);
	memset(in_s, 0, sizeof in_s);
	if (st != 0) {
		note("New key", "No key was made", "(see the console)", NULL);
		return 1;
	}
	note("New key", "Key file in Rescue:", strrchr(file, '/') + 1,
	     "Any key");
	return 0;
}

/*---------------------------------------------------------------------------*
 *			the random root password (#627)		     *
 *---------------------------------------------------------------------------*/
/* "passwd -r" sets it (the hash goes to /etc/shadow) and prints it; it is
 * shown here and on the console until the user confirms, and kept nowhere. */
static int rootpw_screen(void)
{
	char pass[16], line[16];
	char *const mk[] = { "/bin/passwd", "-r", NULL };
	int n, k;

	if (run(mk, NULL, pass, sizeof pass) != 0) return 1;
	n = (int) strlen(pass);
	while (n > 0 && (pass[n - 1] == '\n' || pass[n - 1] == '\r')) pass[--n] = 0;
	if (n != 8) return 1;
	printf("\nThe root password (write it down; it is shown only now,\n"
	       "change it later with passwd):\n\n    %s\n\n"
	       "Press Enter here, or OK on the Flipper, when it is saved.\n", pass);
	fflush(stdout);
	for (;;) {
		gui_clear();
		gui_title("Root password");
		gui_text_big(28, 20, pass, 2);
		hint("Write it down.  OK: saved");
		gui_flush();
		k = next(line, sizeof line);
		if (k == GUI_FD) break;
		if (k != KEY_OK) continue;
		if (yesno("Root password", "Is it saved?", "It is not shown again"))
			break;
	}
	memset(pass, 0, sizeof pass);
	return 0;
}

int main(int argc, char **argv)
{
	int r;

	if (argc == 2 && strcmp(argv[1], "rootpw") == 0) {
		if (gui_open() < 0) return 1;
		r = rootpw_screen();
		gui_clear();
		gui_flush();
		gui_close();
		return r;
	}
	if (!((argc == 3 && strcmp(argv[1], "new") != 0)
	      || (argc == 4 && strcmp(argv[1], "new") == 0))) {
		fprintf(stderr, "Usage: homelock DEV RESCUE | homelock new DEV FILE | homelock rootpw\n");
		return 2;
	}
	if (gui_open() < 0) {
		/* no LCD: the console only */
		fprintf(stderr, "homelock: no screen\n");
		return 1;
	}
	if (argc == 4) r = new_screen(argv[2], argv[3]);
	else r = locked_screen(argv[1], argv[2]);
	gui_clear();
	gui_flush();
	gui_close();
	return r;
}
