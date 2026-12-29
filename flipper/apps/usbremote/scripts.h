/* SPDX-License-Identifier: GPL-3.0-or-later
 * scripts.h - Teklatua's Scripts page (scripts.c), and the settings it
 * shares with the keyboard pages: the layout and the default delay.
 */
#define SC_MAXDELAY	1000		/* the Default delay row, ms */

/* ev: main's event buffer (GM_EVSIZE bytes), for the pickers; reads the
 * settings. */
void sc_init(char *ev);

const char *sc_layout(void);		/* for hid_kl_load: a name or a path */
const char *sc_layout_name(void);	/* for a row */
void sc_layout_us(void);		/* back to the built-in en-US */
/* The .kl picker: 1 chosen, 0 Back, -1 the desktop is gone. */
int sc_layout_pick(void);
int sc_delay(void);
void sc_set_delay(int ms);

int sc_ready(void);			/* the badusb command is installed */
int sc_pick(void);			/* a script: 1, 0 (Back) or -1 */
void sc_confirm(int ble);		/* the window "conf": Run? */
void sc_run_start(void);
void sc_run_window(void);		/* the window "run" */
void sc_run_stop(void);			/* every key up, the child gone */
void sc_go(void);			/* OK at WAIT_FOR_BUTTON_PRESS */
int sc_active(void);			/* a script runs or has news */
int sc_wait(const char *ev);		/* 1: an event is there */
