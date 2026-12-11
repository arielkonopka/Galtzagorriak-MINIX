/* bootkbd.h - a BLE (or USB) keyboard's boot report into keys (#642).
 *
 * A boot keyboard report is 8 bytes: the modifiers, a reserved byte and up
 * to 6 key codes (HID usage page 7) held down.  bk_keys() compares it with
 * the keys of the last report and turns each newly pressed one into what
 * the Flipper gets (KBDIOCKEY, <minix/fg.h>):
 *
 *	a character 0..255	for the console's input: letters, digits and
 *				signs through the layout (a stock Bad USB .kl
 *				file read backwards; Shift, AltGr as the file
 *				has them), Ctrl+letter = 1..26, Enter '\r',
 *				Backspace '\b', Tab, Esc; on the console page
 *				(console != 0) the arrows as ESC [ A..D
 *	BK_BTN | a button	outside the console page: the arrows are the
 *				D-pad, Enter OK, Esc and Backspace Back; and
 *				F12 is Back everywhere (to leave the console)
 *
 * Pure: no I/O, host tested (flipper/tests/kbd).  Keys held (repeat) are
 * the keyboard's business: a boot keyboard sends no repeat, so none here.
 */
#ifndef BOOTKBD_H
#define BOOTKBD_H

#define BK_BTN		0x100		/* = KBD_BTN */
#define BK_REPORT	8		/* bytes of a boot report */
#define BK_MAXOUT	24		/* outputs of one report, at most */

/* rep: the report; prev: the 6 key codes of the last one (zeroed at the
 * start), updated; kl: the layout (256 bytes); out: at most max codes.
 * Returns how many were put in out. */
int bk_keys(unsigned char prev[6], const unsigned char *rep,
	    const unsigned char *kl, int console, int *out, int max);

#endif
