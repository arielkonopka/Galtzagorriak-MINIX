/* SPDX-License-Identifier: GPL-3.0-or-later
 * dirrow - the folder chooser's core (#608), part of libgm (gm.c includes
 * it, so it lives in the shared libc and, with SHLIBC=0, in each app).
 *
 * A folder as a list of rows asked for by index, as the apps' RAM rule
 * wants (no table of names, no malloc, no opendir): row 0 is ".." (not in
 * "/"), then the folders, then the files that match the extension.  The
 * directory is read raw (16-byte V1/V2 or 64-byte V3 entries), so a
 * no-malloc app pays nothing for a DIR.  Each name is stat()ed against the
 * process's own effective uid and gid (not access(), which uses the real
 * gid and is wrong for the setgid apps): a folder it cannot enter and a
 * file it cannot read are left out, so choosing a row never fails.
 * Names starting with "." are left out.  No static data.
 *
 * The host test (flipper/tests/gmdir) includes this file with its own
 * FB_OPEN/FB_READ/FB_CLOSE/FB_STAT/FB_EUID/FB_EGID over fake folders.
 */
#ifndef FB_OPEN
#include <sys/stat.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#define FB_OPEN(p)	open((p), O_RDONLY)
#define FB_READ(fd, b, n) read((fd), (b), (n))
#define FB_CLOSE(fd)	close(fd)
#define FB_STAT(p, st)	stat((p), (st))
#define FB_EUID()	geteuid()
#define FB_EGID()	getegid()
#endif
#include "gm.h"

/* Is the entry usable by us: a folder needs r and x, a file r. */
static int fb_can(const struct stat *st, int dir)
{
	int need = dir ? 5 : 4, sh;

	if (FB_EUID() == 0)
		return 1;
	sh = st->st_uid == FB_EUID() ? 6 : st->st_gid == FB_EGID() ? 3 : 0;
	return (int) ((st->st_mode >> sh) & (mode_t) need) == need;
}

/* The files and folders of dir: pass 0 the folders, 1 the files matching
 * ext (NULL: all).  n < 0: how many there are, else the name of the n-th
 * in name and 1 (0: none; -1: cannot read dir). */
static int fb_pass(const char *dir, const char *ext, int pass, int n, char *name)
{
	char b[128], nm[GM_DIRNAME + 1], path[GM_PATHMAX + 1];
	int fd, i, k, len, esz = 0, nl, count = 0, el = ext ? (int) strlen(ext) : 0;
	int dl = (int) strlen(dir);
	struct stat st;

	if (pass == 1 && ext != NULL && ext[0] == '/' && ext[1] == 0)
		return 0;			/* GM_ONLYDIRS: no files */
	if (dl + 2 > GM_PATHMAX)
		return -1;
	if ((fd = FB_OPEN(dir)) < 0)
		return -1;
	memcpy(path, dir, (size_t) dl);
	if (dl > 0 && path[dl - 1] != '/')
		path[dl++] = '/';
	while ((k = (int) FB_READ(fd, b, sizeof b)) > 0) {
		if (esz == 0)
			esz = k >= 6 && b[4] == '.' && b[5] == 0 ? 64 : 16;
		nl = esz - (esz == 64 ? 4 : 2);
		for (i = 0; i + esz <= k; i += esz) {
			if (b[i] == 0 && b[i + 1] == 0 &&
			    (esz == 16 || (b[i + 2] == 0 && b[i + 3] == 0)))
				continue;		/* inode 0: free */
			memcpy(nm, b + i + esz - nl, (size_t) nl);
			nm[nl] = 0;
			len = (int) strlen(nm);
			if (len == 0 || nm[0] == '.' || dl + len > GM_PATHMAX)
				continue;
			if (pass == 1 && ext != NULL &&
			    (len <= el || strcmp(nm + len - el, ext) != 0))
				continue;
			memcpy(path + dl, nm, (size_t) len + 1);
			if (FB_STAT(path, &st) < 0)
				continue;
			if (pass == 0 ? !S_ISDIR(st.st_mode) :
			    !S_ISREG(st.st_mode))
				continue;
			if (!fb_can(&st, pass == 0))
				continue;
			if (count++ == n) {
				FB_CLOSE(fd);
				strcpy(name, nm);
				return 1;
			}
		}
	}
	FB_CLOSE(fd);
	return n < 0 ? count : 0;
}

int gm_dirrow(const char *dir, const char *ext, int n, char *name, int *kind)
{
	int up = !(dir[0] == '/' && dir[1] == 0), d, r;

	if (n < 0) {
		d = fb_pass(dir, ext, 0, -1, name);
		if (d < 0)
			return -1;
		r = fb_pass(dir, ext, 1, -1, name);
		return up + d + (r < 0 ? 0 : r);
	}
	if (up) {
		if (n == 0) {
			strcpy(name, "..");
			*kind = GM_DIR_UP;
			return 1;
		}
		n--;
	}
	d = fb_pass(dir, ext, 0, -1, name);
	if (d < 0)
		return -1;
	if (n < d) {
		*kind = GM_DIR_FOLDER;
		return fb_pass(dir, ext, 0, n, name);
	}
	*kind = GM_DIR_FILE;
	return fb_pass(dir, ext, 1, n - d, name);
}

/* dir without its last name ("/a/b" -> "/a", "/a" -> "/"). */
void gm_dirup(char *dir)
{
	int l = (int) strlen(dir);

	while (l > 1 && dir[l - 1] == '/')
		l--;
	while (l > 1 && dir[l - 1] != '/')
		l--;
	if (l > 1)
		l--;
	dir[l] = 0;
}

/* dir/name in dir (size bytes); -1 if it does not fit. */
int gm_dirjoin(char *dir, int size, const char *name)
{
	int l = (int) strlen(dir), m = (int) strlen(name);

	if (l + 1 + m + 1 > size)
		return -1;
	if (l == 0 || dir[l - 1] != '/')
		dir[l++] = '/';
	memcpy(dir + l, name, (size_t) m + 1);
	return 0;
}

/* A chosen folder kept in a one-line file (the caller picks the file, for
 * example under apps_data): the app's own working folder for its assets.
 * Written whole with one write, only when the user chooses; 0 or -1. */
int gm_dirsave(const char *file, const char *dir)
{
	char b[GM_PATHMAX + 2];
	int fd, l = (int) strlen(dir);

	if (l > GM_PATHMAX)
		return -1;
	memcpy(b, dir, (size_t) l);
	b[l++] = '\n';
	if ((fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0)
		return -1;
	l = write(fd, b, (size_t) l) == l ? 0 : -1;
	close(fd);
	return l;
}

/* The folder kept by gm_dirsave, if it is still a folder this process may
 * enter; else def (may be NULL) is copied.  Returns 1 for the saved one,
 * 0 for def, -1 when neither exists.  size is dir's size. */
int gm_dirload(const char *file, char *dir, int size, const char *def)
{
	char b[GM_PATHMAX + 2];
	struct stat st;
	int fd, n = 0;

	if ((fd = open(file, O_RDONLY)) >= 0) {
		n = (int) read(fd, b, GM_PATHMAX + 1);
		close(fd);
	}
	if (n > 0 && b[n - 1] == '\n')
		n--;
	if (n > 0 && n < size && b[0] == '/') {
		memcpy(dir, b, (size_t) n);
		dir[n] = 0;
		if (FB_STAT(dir, &st) == 0 && S_ISDIR(st.st_mode) &&
		    fb_can(&st, 1))
			return 1;
	}
	if (def == NULL || (int) strlen(def) >= size)
		return -1;
	strcpy(dir, def);
	return 0;
}

/* The longest file name dir takes: 60 on a V3 file system, 14 on V1/V2
 * (told by the first entry "." in the raw directory, as above); -1 when dir
 * cannot be read.  A longer name is cut without an error on a V2. */
int gm_namemax(const char *dir)
{
	char b[8];
	int fd, k;

	if ((fd = FB_OPEN(dir)) < 0)
		return -1;
	k = (int) FB_READ(fd, b, sizeof b);
	FB_CLOSE(fd);
	return k >= 6 && b[4] == '.' && b[5] == 0 ? 60 : 14;
}
