/* ui - list, message and keyboard screens shared by the ported stock apps
 * (infrared, archive; spec Phase 7, R5.6a).  See ui.c. */
#ifndef GUI_UI_H
#define GUI_UI_H

#define UI_ROWS		5		/* list rows under the title */
#define UI_ITEM		32		/* longest item text kept */

/* Item i of a list into buf (size UI_ITEM); 0, or -1 when there is none.
 * Called only for the rows on screen, so a list need not be in memory. */
typedef int (*ui_item_fn)(void *ctx, int i, char *buf);

/* A list of n items, sel first selected.  Returns the item OK was pressed
 * on, -1 on Back; *key (if not NULL) gets the key that ended it: KEY_OK,
 * or KEY_RIGHT when the caller set `right` (an item's actions). */
int ui_list(const char *title, ui_item_fn item, void *ctx, int n, int sel,
	int right, int *key);
/* The same for a fixed array of strings. */
int ui_menu(const char *title, const char *const *items, int n);
void ui_msg(const char *l1, const char *l2);	/* drawn, no wait */
void ui_note(const char *l1, const char *l2);	/* drawn, waits for a key */
/* The file and folder picker for the list apps (#608), over libgm's
 * gm_dirrow: starts in path (a folder; "/" if it is not one this app may
 * enter) and shows ".." (above the start folder too), the folders (name >, as gm_pick)
 * and the files ending in ext (NULL: all); dirs: a first row "Use this
 * folder" and no files.  OK enters or chooses; Back cancels (".." is the
 * way up).  It is drawn exactly as the window apps' picker is (title in
 * capitals, 8 rows, bar, hint line), so every app shows one picker.  1: path (size bytes, at most 127 used) is
 * the choice; 0: cancelled. */
int ui_pick(const char *title, char *path, int size, const char *ext, int dirs);
/* An on-screen keyboard: edits buf (at most max - 1 characters, all safe
 * in a file name).  1 when finished with Ret, 0 on Back. */
int ui_text(const char *title, char *buf, int max);

#endif /* GUI_UI_H */
