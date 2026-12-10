/* lfrfid - the 125 kHz RFID app: read a tag and save it to the SD card,
 * write a saved tag to a blank fob or card, and emulate saved tags.
 *
 * Every protocol the `rfid` command knows (the 25 of liblfrfid: EM4100,
 * Electra, HID, Indala, FDX-B ...) goes through here: reading, writing and
 * emulating are all the tested `rfid` command (fork + exec), so this app
 * holds no decoder or waveform of its own.  Its first output line is
 * "PROTO B0 B1 ...", the stock "Key type" and "Data" bytes; the lines
 * under it are the stock info text (FC and card number, an epilogue ...).
 * The saved tags are stock `.rfid` files under /home/flipper/lfrfid.
 *
 * The screens are the shared ones of the stock app ports (gui/ui.c, issue
 * #413): the list asks for its rows one at a time, so the saved tags are
 * never held in memory (no table of names in .bss).  `lfrfid FILE` opens
 * one saved tag's actions (Archive's Open).
 */
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "gui.h"
#include "ui.h"
#include "gm.h"
#include "../cmds/rfid_pw.h"

#define DIR_RFID	"/home/flipper/lfrfid"	/* as Archive, Card detect and MTP */
#define DIR_OLD		"/home/lfrfid"		/* before #608 */
#define PATHMAX		128
#define DATAMAX		32		/* LFRFID_DATA_MAX: Indala224 has 28 */
#define PROTOMAX	16		/* "SecurakeyRKKT" and the like */
#define OUTMAX		256		/* what is kept of rfid's output */

struct tag {
	char proto[PROTOMAX];		/* the stock "Key type" */
	unsigned char d[DATAMAX];	/* the stock "Data" bytes */
	int n;
};

static char out[OUTMAX];		/* the last rfid output */

/* ---- the rfid command ---- */

/* Start /bin/rfid with args (NULL-terminated), its stdout and stderr on a
 * pipe; the pid, the pipe's read end in *rd, or -1. */
static pid_t start_rfid(char *const argv[], int *rd)
{
	int pfd[2];
	pid_t pid;

	if (pipe(pfd) < 0) return -1;
	if ((pid = fork()) < 0) { close(pfd[0]); close(pfd[1]); return -1; }
	if (pid == 0) {
		dup2(pfd[1], 1);
		dup2(pfd[1], 2);
		close(pfd[0]);
		close(pfd[1]);
		execv("/bin/rfid", argv);
		_exit(127);
	}
	close(pfd[1]);
	*rd = pfd[0];
	return pid;
}

/* Read the pipe to its end (a full pipe would block rfid, a closed one
 * kill it), keeping the first OUTMAX - 1 bytes in out[]; then the exit
 * status of pid, or -1. */
static int finish_rfid(pid_t pid, int rd, int got)
{
	char junk[64];
	int n, st;

	for (;;) {
		if (got < OUTMAX - 1) n = read(rd, out + got, OUTMAX - 1 - got);
		else n = read(rd, junk, sizeof junk);
		if (n <= 0) break;
		if (got < OUTMAX - 1) got += n;
	}
	out[got] = 0;
	close(rd);
	while (waitpid(pid, &st, 0) < 0) ;
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* Run rfid to its end; its exit status, its output in out[]. */
static int run_rfid(char *const argv[])
{
	pid_t pid;
	int rd;

	out[0] = 0;
	if ((pid = start_rfid(argv, &rd)) < 0) return -1;
	return finish_rfid(pid, rd, 0);
}

/* The first line of out[], for a note (rfid's "rfid: " cut off). */
static const char *first_line(void)
{
	char *s = out;

	if (strncmp(s, "rfid: ", 6) == 0) s += 6;
	s[strcspn(s, "\n")] = 0;
	return s;
}

/* Hex bytes "B0 B1 ..." up to the end of the line into t; their count. */
static int parse_bytes(const char *s, struct tag *t)
{
	unsigned v;
	char *e;

	for (t->n = 0; t->n < DATAMAX; t->n++) {
		while (*s == ' ' || *s == '\t') s++;
		if (!isxdigit((unsigned char) *s)) break;
		v = (unsigned) strtoul(s, &e, 16);
		if (e - s > 2) break;
		t->d[t->n] = (unsigned char) v;
		s = e;
	}
	return t->n;
}

/* "PROTO B0 B1 ..." into t; 1 if it is one. */
static int parse_tag(const char *s, struct tag *t)
{
	int i = 0;

	while (*s == ' ') s++;
	while (*s && *s != ' ' && *s != '\n' && i < PROTOMAX - 1)
		t->proto[i++] = *s++;
	t->proto[i] = 0;
	if (i == 0 || *s != ' ') return 0;
	return parse_bytes(s, t) > 0;
}

/* The tag's bytes as one hex run ("1A2B3C"), as rfid takes them. */
static void hex_of(const struct tag *t, char *s)
{
	int i;

	for (i = 0; i < t->n; i++) sprintf(s + 2 * i, "%02X", t->d[i]);
	s[2 * t->n] = 0;
}

/* Read a tag: 1 and the tag in t (out[] holds rfid's lines), or 0.
 * rfid tries the ASK and FSK decoders, then PSK, as the stock reader. */
static int read_tag(struct tag *t)
{
	char *av[] = { "rfid", NULL };

	return run_rfid(av) == 0 && parse_tag(out, t);
}

/* Write t to a tag: 1 if written (verified by rfid), 0 if not. */
static int write_tag(const struct tag *t)
{
	char hex[2 * DATAMAX + 1], proto[PROTOMAX];
	char *av[] = { "rfid", "write", proto, hex, NULL };

	strcpy(proto, t->proto);
	hex_of(t, hex);
	return run_rfid(av) == 0;
}

/* ---- saved .rfid files ---- */

/* The tag lives in the file's contents (the stock "Key type" and "Data"
 * lines), not its name, so a tag keeps working after it is renamed. */
static int load_tag(const char *path, struct tag *t)
{
	char line[120], *p;
	FILE *f;
	int kt = 0, ok = 0;

	if ((f = fopen(path, "r")) == NULL) return 0;
	while (fgets(line, sizeof line, f) != NULL) {
		line[strcspn(line, "\r\n")] = 0;
		if (strncmp(line, "Key type:", 9) == 0) {
			for (p = line + 9; *p == ' '; p++) ;
			if (*p == 0 || strlen(p) >= PROTOMAX) break;
			strcpy(t->proto, p);
			kt = 1;
		} else if (kt && strncmp(line, "Data:", 5) == 0) {
			ok = parse_bytes(line + 5, t) > 0;
			break;
		}
	}
	fclose(f);
	return ok;
}

static int same_tag(const struct tag *a, const struct tag *b)
{
	return strcmp(a->proto, b->proto) == 0 && a->n == b->n
		&& memcmp(a->d, b->d, (size_t) a->n) == 0;
}

/* The stock format, as `rfid -o` writes it. */
static int write_file(const char *path, const struct tag *t)
{
	FILE *f;
	int i;

	if ((f = fopen(path, "w")) == NULL) return 0;
	fprintf(f, "Filetype: Flipper RFID key\nVersion: 1\nKey type: %s\n"
		"# Data size for %s is %d\nData:", t->proto, t->proto, t->n);
	for (i = 0; i < t->n; i++) fprintf(f, " %02X", t->d[i]);
	fprintf(f, "\n");
	return fclose(f) == 0;
}

/* A new save's name, without .rfid: an EM4100 is its number in hex, as
 * before; another protocol is "Proto_<hex>" (letters and digits of the
 * name).  Cut to what the folder takes (14 characters on a V1/V2 /home). */
static void default_name(const struct tag *t, char *s, int max)
{
	char hex[2 * DATAMAX + 1];
	const char *p;
	int k = 0;

	hex_of(t, hex);
	if (strcmp(t->proto, "EM4100") != 0) {
		for (p = t->proto; *p; p++)
			if ((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'Z')
			    || (*p >= 'a' && *p <= 'z')) s[k++] = *p;
		s[k++] = '_';
	}
	strcpy(s + k, hex);
	if ((int) strlen(s) > max) {
		if (k == 0) memmove(s, s + strlen(s) - max, (size_t) max + 1);
		else s[max] = 0;
	}
}

/* Save t in DIR_RFID (or over path, if not NULL): the name on the
 * keyboard, filled in.  1 saved, 0 not, -1 Back. */
static int save_tag(const struct tag *t, const char *over)
{
	char path[PATHMAX], nn[56];
	struct tag old;
	int max, l;

	if (over) return write_file(over, t);
	mkdir("/home/flipper", 0755);
	mkdir(DIR_RFID, 0755);			/* harmless if it exists */
	max = gm_namemax(DIR_RFID) - 5;
	if (max > (int) sizeof nn - 1) max = sizeof nn - 1;
	default_name(t, nn, max);
	for (;;) {
		if (!ui_text("SAVE AS", nn, max + 1)) return -1;
		l = (int) strlen(nn);
		if (strchr(nn, '/') || (int) sizeof DIR_RFID + l + 6 > PATHMAX) {
			ui_note("not a name", "BACK to change it");
			continue;
		}
		sprintf(path, "%s/%s.rfid", DIR_RFID, nn);
		/* a name taken by another tag: ask again */
		if (access(path, F_OK) == 0 && !(load_tag(path, &old) && same_tag(&old, t))) {
			ui_note("name taken", "BACK to change it");
			continue;
		}
		return write_file(path, t);
	}
}

/* Files saved before #608 sat in /home/lfrfid with no extension: move
 * them to the shared folder once, adding .rfid where the name allows (a
 * name that is taken, or too long, stays where it is). */
static void migrate_old(void)
{
	DIR *d;
	struct dirent *e;
	char from[PATHMAX], to[PATHMAX], nm[64];
	int max;

	if ((d = opendir(DIR_OLD)) == NULL) return;
	mkdir("/home/flipper", 0755);
	mkdir(DIR_RFID, 0755);
	max = gm_namemax(DIR_RFID);
	while ((e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.' || strlen(e->d_name) + 6 > sizeof nm) continue;
		strcpy(nm, e->d_name);
		if (strlen(nm) < 5 || strcmp(nm + strlen(nm) - 5, ".rfid") != 0)
			strcat(nm, ".rfid");
		if ((int) strlen(nm) > max) continue;
		sprintf(from, "%s/%s", DIR_OLD, e->d_name);
		sprintf(to, "%s/%s", DIR_RFID, nm);
		if (access(to, F_OK) != 0) (void) rename(from, to);
	}
	closedir(d);
}

/* Rename a saved tag (in its folder); 1 on success, path is the new one. */
static int rename_tag(char *path, const char *newname)
{
	char b[PATHMAX], *s = strrchr(path, '/');
	int dl = s ? (int) (s - path) + 1 : 0;

	if (newname[0] == 0 || strcmp(path + dl, newname) == 0) return 1;
	if (strchr(newname, '/') || dl + strlen(newname) + 1 > PATHMAX) return 0;
	memcpy(b, path, (size_t) dl);
	strcpy(b + dl, newname);
	if (access(b, F_OK) == 0 || rename(path, b) != 0) return 0;
	strcpy(path, b);
	return 1;
}

/* ---- screens ---- */

#define menu(t, items, n)	ui_menu(t, items, n)
#define msg(l1, l2)		ui_msg(l1, l2)

/* A tag: its protocol, its bytes (ten a line) and, when info is given,
 * rfid's info lines under them (FC and card, an epilogue ...), as many as
 * fit above the hint. */
static void show_tag(const char *title, const struct tag *t, const char *info,
	const char *hint)
{
	char line[34];
	int y = 11, i, k, n;

	gui_clear();
	gui_title(title);
	gui_center(y, t->proto, 0);
	for (i = 0; i < t->n; i += 10) {
		y += 7;
		for (k = 0; k < 10 && i + k < t->n; k++)
			sprintf(line + 3 * k, "%02X ", t->d[i + k]);
		line[3 * k - 1] = 0;
		gui_center(y, line, 0);
	}
	while (info && *info && y < 40) {
		while (*info == ' ') info++;
		n = (int) strcspn(info, "\n");
		if (n > 0) {
			y += 7;
			sprintf(line, "%.32s", info);
			line[n < 32 ? n : 32] = 0;
			gui_center(y, line, 0);
		}
		info += n + (info[n] != 0);
	}
	if (hint) gui_center(54, hint, 0);
	gui_flush();
}

/* Emulate t until OK/Back: `rfid emulate` runs until it is killed (the
 * kernel drops the field when /dev/rfid closes).  An rfid that ends at
 * once (a frame it cannot play) says why. */
static void do_emulate(const struct tag *t)
{
	char hex[2 * DATAMAX + 1], proto[PROTOMAX];
	char *av[] = { "rfid", "emulate", proto, hex, NULL };
	struct pollfd pf;
	pid_t pid;
	int rd, k, got = 0, n;

	strcpy(proto, t->proto);
	hex_of(t, hex);
	out[0] = 0;
	if ((pid = start_rfid(av, &rd)) < 0) { ui_note("cannot run rfid", NULL); return; }
	/* its output reaches the pipe when it ends (stdio buffers it): an
	 * end within a second is a refusal, silence is a running emulation */
	pf.fd = rd;
	pf.events = POLLIN;
	while (got < OUTMAX - 1 && poll(&pf, 1, 1000) > 0) {
		if ((n = read(rd, out + got, OUTMAX - 1 - got)) <= 0) {
			finish_rfid(pid, rd, got);
			ui_note("cannot emulate", first_line());
			return;
		}
		got += n;
		out[got] = 0;
		if (strstr(out, "emulating")) break;	/* it flushed: running */
	}
	gui_led(0, 40, 0);
	for (;;) {
		show_tag("EMULATING", t, NULL, "hold to reader; OK/BACK");
		k = gui_key() & ~KEY_LONG;
		if (k == KEY_OK || k == KEY_BACK) break;
	}
	(void) kill(pid, SIGKILL);
	(void) finish_rfid(pid, rd, got);
	gui_led(0, 0, 0);
}

/* Read a tag, offer to save it. */
static void do_read(void)
{
	struct tag t;
	char info[OUTMAX];
	int k, r;

	for (;;) {				/* `rfid` itself tries for ~2 s */
		msg("Reading...", "hold tag to the back");
		if (read_tag(&t)) break;
		gui_clear();
		gui_center(22, "no tag", 0);
		gui_center(40, "OK retry  BACK exit", 0);
		gui_flush();
		if ((gui_key() & ~KEY_LONG) == KEY_BACK) return;
	}
	strcpy(info, out + strcspn(out, "\n"));	/* the lines under the first */
	for (;;) {
		show_tag("READ", &t, info, "OK save  BACK cancel");
		k = gui_key() & ~KEY_LONG;
		if (k == KEY_BACK) return;
		if (k == KEY_OK) {
			if ((r = save_tag(&t, NULL)) < 0) continue;
			ui_note(r ? "saved" : "could not save", NULL);
			return;
		}
	}
}

/* Edit t's bytes, five on the screen at a time; 1 if OK was pressed on
 * them, 0 on Back. */
static int edit_tag(struct tag *t)
{
	int sel = 0, i, k, first;
	char line[24];

	for (;;) {
		first = sel - sel % 5;
		gui_clear();
		gui_title(t->proto);
		for (i = first; i < first + 5 && i < t->n; i++) {
			sprintf(line, "%02X", t->d[i]);
			gui_text(14 + (i - first) * 20, 24, line, i == sel);
		}
		sprintf(line, "byte %d of %d", sel + 1, t->n);
		if (t->n > 5) gui_center(34, line, 0);
		gui_center(44, "L/R pick  U/D change", 0);
		gui_center(54, "OK done  BACK cancel", 0);
		gui_flush();
		k = gui_key() & ~KEY_LONG;
		if (k == KEY_BACK) return 0;
		if (k == KEY_LEFT) sel = (sel + t->n - 1) % t->n;
		if (k == KEY_RIGHT) sel = (sel + 1) % t->n;
		if (k == KEY_UP) t->d[sel]++;
		if (k == KEY_DOWN) t->d[sel]--;
		if (k == KEY_OK) return 1;
	}
}

/* A saved tag (path): Emulate / Write / Edit / Rename / Info / Delete. */
static void do_saved_one(const char *file)
{
	static const char *const acts[] =
		{ "Emulate", "Write to tag", "Edit", "Rename", "Info", "Delete" };
	struct tag t;
	char path[PATHMAX];
	int a;

	if (strlen(file) >= PATHMAX) return;
	strcpy(path, file);
	if (!load_tag(path, &t)) { ui_note("not an RFID key file", NULL); return; }
	for (;;) {
		char title[24], *b = strrchr(path, '/');

		sprintf(title, "%.14s", b ? b + 1 : path);
		a = menu(title, acts, 6);
		if (a < 0) return;
		if (a == 0) do_emulate(&t);
		else if (a == 1) {
			msg("Writing...", "hold a blank fob");
			if (write_tag(&t)) ui_note("written", "BACK to return");
			else ui_note("not written", first_line());
		} else if (a == 2) {
			struct tag e = t;

			if (edit_tag(&e)) {
				if (save_tag(&e, path)) t = e;
				else ui_note("could not save", NULL);
			}
		} else if (a == 3) {			/* Rename */
			char nn[56], full[64];
			int max = gm_namemax(DIR_RFID) - 5, l;

			strncpy(nn, b ? b + 1 : path, sizeof nn - 1);
			nn[sizeof nn - 1] = 0;
			l = (int) strlen(nn);
			if (l > 5 && strcmp(nn + l - 5, ".rfid") == 0) nn[l - 5] = 0;
			if (ui_text("NAME", nn, max + 1 < (int) sizeof nn ? max + 1 : (int) sizeof nn)) {
				sprintf(full, "%s.rfid", nn);
				if (!rename_tag(path, full))
					ui_note("rename failed", NULL);
			}
		} else if (a == 4) {
			show_tag("INFO", &t, NULL, "BACK to return");
			gui_key();
		} else {
			unlink(path);
			return;
		}
	}
}

/* Saved: the folder picker over the saved tags (any folder this app may
 * read, above /home/flipper too); a file's actions, then the picker again
 * in the same folder.  Back goes up a folder and, in the first one, out.
 * Saved starts in the folder of the tag last opened, kept in
 * DIR_RFID/.lastdir (also after the app ends), as in every app with a
 * Saved list. */
#define KEEP	DIR_RFID "/.lastdir"

static void do_saved(void)
{
	char path[PATHMAX], k[PATHMAX], *s;

	mkdir("/home/flipper", 0755);
	mkdir(DIR_RFID, 0755);
	if (gm_dirload(KEEP, path, sizeof path, DIR_RFID) < 0) strcpy(path, DIR_RFID);
	for (;;) {
		if (!ui_pick("SAVED", path, sizeof path, ".rfid", 0)) return;
		do_saved_one(path);
		if ((s = strrchr(path, '/')) != NULL) {
			if (s != path) *s = 0;
			else s[1] = 0;
		}
		if (gm_dirload(KEEP, k, sizeof k, NULL) != 1 || strcmp(k, path) != 0)
			(void) gm_dirsave(KEEP, path);
	}
}

/* Add manually: the protocols from `rfid list` (name and data bytes), then
 * the bytes, then a name. */
#define NPROTO	32
static char pname[NPROTO][PROTOMAX];
static unsigned char psize[NPROTO];

static int proto_item(void *ctx, int i, char *buf)
{
	(void) ctx;
	sprintf(buf, "%-14s %2d B", pname[i], psize[i]);
	return 1;
}

/* One line of `rfid list`: "NAME  MAKER  MODULATION RF/64  BYTES  READ";
 * the maker may have blanks, so the bytes are read after "RF/". */
static int proto_line(char *l, int np)
{
	char *r;
	int k, sz;

	if ((r = strstr(l, "RF/")) == NULL) return np;	/* the head, the tail */
	if (sscanf(r, "RF/%*d %d", &sz) != 1 || sz < 1 || sz > DATAMAX) return np;
	k = (int) strcspn(l, " ");
	if (k == 0 || k >= PROTOMAX) return np;
	memcpy(pname[np], l, (size_t) k);
	pname[np][k] = 0;
	psize[np] = (unsigned char) sz;
	return np + 1;
}

static void do_add(void)
{
	char *av[] = { "rfid", "list", NULL };
	char l[100], b[64];
	struct tag t;
	pid_t pid;
	int rd, np = 0, k = 0, n, i;

	/* about 1.3 KB of output: taken a line at a time, not kept */
	if ((pid = start_rfid(av, &rd)) < 0) { ui_note("cannot run rfid", NULL); return; }
	while ((n = read(rd, b, sizeof b)) > 0)
		for (i = 0; i < n; i++) {
			if (b[i] != '\n') {
				if (k < (int) sizeof l - 1) l[k++] = b[i];
				continue;
			}
			l[k] = 0;
			k = 0;
			if (np < NPROTO) np = proto_line(l, np);
		}
	(void) finish_rfid(pid, rd, 0);
	if (np == 0) { ui_note("rfid list failed", NULL); return; }
	if ((k = ui_list("PROTOCOL", proto_item, NULL, np, 0, 0, NULL)) < 0) return;
	strcpy(t.proto, pname[k]);
	t.n = psize[k];
	memset(t.d, 0, sizeof t.d);
	if (!edit_tag(&t)) return;
	if ((k = save_tag(&t, NULL)) >= 0) ui_note(k ? "saved" : "could not save", NULL);
}

/* ---- the copier's password (issue #448): where `rfid copy` gets it ---- */
static int pw_item(void *ctx, int i, char *buf)
{
	unsigned long w;

	(void) ctx;
	if (!pw_nth(PW_DICT, i, &w)) return 0;
	sprintf(buf, "%08lX", w);
	return 1;
}

static void do_copier(void)
{
	static const char *const modes[] =
		{ "Legacy: none", "Own: new random", "Previous copier", "From dictionary" };
	unsigned long w;
	char hex[12];
	char *av[] = { "rfid", "copier", NULL, NULL, NULL };
	int m, n, k;

	m = menu("COPIER PASSWORD", modes, 4);
	if (m < 0) return;
	av[2] = (char *) pw_mode_name[m];
	if (m == PW_DICT_PICK) {
		if ((n = pw_count(PW_DICT)) == 0) {
			ui_note("dictionary is empty", "BACK to return");
			return;
		}
		k = ui_list("DICTIONARY", pw_item, NULL, n, 0, 0, NULL);
		if (k < 0 || !pw_nth(PW_DICT, k, &w)) return;
		sprintf(hex, "%08lX", w);
		av[3] = hex;
	}
	ui_note(run_rfid(av) == 0 ? "saved" : "not saved", "BACK to return");
}

int main(int argc, char **argv)
{
	static const char *const main_items[] =
		{ "Read", "Saved", "Add manually", "Copier password" };
	int sel;

	if (gui_open() < 0) return 1;
	migrate_old();				/* /home/lfrfid -> the shared folder */
	if (argc > 1 && argv[1][0] == '/') {	/* Archive's Open (#413) */
		do_saved_one(argv[1]);
		gui_led(0, 0, 0);
		return 0;
	}
	for (;;) {
		sel = menu("RFID", main_items, 4);
		if (sel < 0) break;
		if (sel == 0) do_read();
		else if (sel == 1) do_saved();
		else if (sel == 2) do_add();
		else do_copier();
	}
	gui_led(0, 0, 0);
	return 0;
}
