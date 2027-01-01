/* The Flipper device task: the LCD, buttons, backlight and status LED for
 * user programs.  It takes the place of the PRINTER task (the Flipper has
 * no printer), so FS reaches it as major device 6:
 *
 *	minor 0  /dev/lcd	write: a 1024-byte framebuffer (128x64, ST7567
 *				page layout, see hal.h); read: the current one
 *	minor 1  /dev/buttons	read: button events, 2 bytes each:
 *				  byte 0: BTN_* bit (hal.h)
 *				  byte 1: 1 = pressed, 0 = released
 *				blocks until there is one, unless O_NONBLOCK
 *	minor 2  /dev/backlight	write: one byte, brightness 0..255; three:
 *				and the idle timeout in seconds (LE, 0:
 *				never; default 15; 10 % dimmer each second of
 *				its last 5).  Off when idle, on at
 *				any key or button; kept over resets.
 *				read: the state, 4 bytes (hal.h HAL_BL_*)
 *	minor 3  /dev/led	write: three bytes, red green blue 0..255
 *	minor 4  /dev/vibro	write: one byte, 0 or '0' off, anything else on
 *	minor 5  /dev/speaker	write: notes, 4 bytes each: frequency in Hz and
 *				duration in ms, both 16-bit little endian;
 *				0 Hz is a rest.  Up to 64 notes per write;
 *				the write returns when they have played.
 *				Volume: a note of 0xFFFF Hz sets the volume
 *				of the notes after it to its duration field,
 *				0..100 (above 100: 100), and plays nothing.
 *				It lasts until the next such note or until
 *				the device is closed, which sets 100 again
 *				(the full sound of programs that never set
 *				it).  The duty is 50 % * (vol/100)^3 (hal.h).
 *				A write starting with SPK_PCM carries 8-bit
 *				samples instead (<minix/speaker.h>).
 *	minor 6  /dev/gpio	the eight free header pins (hal.h), 0..7
 *				write: pairs of bytes, pin and operation:
 *				  0 low, 1 high (output), 2 input, 3 input
 *				  with pull-up, 4 with pull-down, 5 off
 *				read: one byte per pin, '0' or '1', from pin 0
 *	minors 24, 25		/dev/spi, /dev/spiprog: 25xx flash chips on header
 *				pins 0-3 (<minix/spi.h>): read, and erase/program;
 *				/dev/gpio refuses those pins while a process holds them
 *	minors 17-19, 26	/dev/hidkbd, hidmouse, hidcons, hidpad:
 *				USB HID reports (hiddev.c, <minix/hid.h>)
 *	minor 7  /dev/ir	infrared, "raw" timings: 32-bit little endian
 *				durations in microseconds, mark first, then
 *				space, mark, ... (an odd count).
 *				read: one frame that starts while the read
 *				waits (it ends after 30 ms without carrier),
 *				up to the buffer; blocks
 *				write: up to 2048 durations (each <= 1 s),
 *				38 kHz with a third on, or a first word with
 *				bit 31 set: bits 0-19 the carrier in Hz
 *				(10000..60000), 20-26 the duty in % (0: 33);
 *				the writer waits until the frame is sent
 *
 * Infrared is interrupt driven (spec R6.6, rule 0.8): marks and spaces are
 * timed by a timer interrupt that switches the carrier; received frames
 * are timed by the pulse engine (R4b.7: timer capture, DMA straight into
 * the reader's buffer, one interrupt at the start and one at the end).
 * Nobody busy-waits.
 *
 * poll() (R4b.6, protocol #131): DEV_SELECT says which ops are ready.
 * /dev/buttons is readable with an event queued for the caller (not while
 * another app owns the buttons, R4b.8), /dev/speaker writable when no tune
 * plays; every other minor is always ready (IR, RFID and Sub-GHz capture
 * only while a read waits: nothing is "readable" before the read).  With
 * SEL_NOTIFY the two remember what FS waits for and send one DEV_SELECTED:
 * the buttons on a new event (not on a queue the owner has not read yet:
 * that would wake FS again and again), the speaker when the tune ends.
 *
 * Access is controlled with the permissions of the device files.  The
 * buttons are sampled, and notes timed, on every clock tick (flipdev_tick,
 * from clock.c).
 */
#include "../kernel.h"
#include <termios.h>
#include <minix/callnr.h>
#include <minix/com.h>
#include "../proc.h"
#include "hal.h"
#include <minix/lat.h>
#include <minix/fg.h>
#include <minix/ir.h>
#include <minix/rtc.h>
#include <minix/usbfiles.h>
#include <minix/rfid.h>
#include <minix/ibutton.h>
#include <minix/hid.h>
#include <minix/subghz.h>
#include <minix/nfc.h>
#include <minix/gpio.h>
#include <minix/speaker.h>
#include <minix/spi.h>
#include <signal.h>
#include "ibemu.c"		/* the Dallas key's 1-Wire slave (R6.7) */
#include "spiop.c"		/* the opcode lists of /dev/spi, /dev/spiprog */

#define LCD_MINOR	0
#define BTN_MINOR	1
#define BL_MINOR	2
#define LED_MINOR	3
#define VIBRO_MINOR	4
#define SPK_MINOR	5
#define GPIO_MINOR	6
#define IR_MINOR	7
#define POWER_MINOR	8	/* the fuel gauge, read only (T15a) */
#define IBUTTON_MINOR	9	/* iButton 1-Wire: read the ROM (R6.7) */
#define ADC_MINOR	10	/* header pins' voltages, one-shot (R6.4) */
#define SUBGHZ_MINOR	11	/* the CC1101, receive only (R8.1 part 1) */
#define ADCS_MINOR	12	/* a header pin sampled into the reader (R6.4) */
#define RTC_MINOR	13	/* the RTC alarm, calibration (R6.2, R7b.1) */
#define SGRAW_MINOR	14	/* its demodulated data, timed (R4b.7);
				 * a write sends a frame (R8.2) */
#define RFID_MINOR	16	/* a 125 kHz tag's signal, timed (R6.5) */
			/* (15 is /dev/lat, include/minix/lat.h) */
#define LAST_MINOR	16	/* (17-19: USB HID, hiddev.c) */
#define SGPKT_MINOR	20	/* Sub-GHz packets, <minix/subghz.h> */
#define BLE_MINOR	23	/* CPU2's BLE stack: HCI packets (T30b, #390) */
#define SPI_MINOR	24	/* SPI flash chips on the header, read (<minix/spi.h>) */
#define SPIPROG_MINOR	25	/* the same, erase and program only */
#define NFC_MINOR	22	/* the ST25R3916 (#390, <minix/nfc.h>; 21: mtpline) */
#define NFC_LISTEN_MS	10	/* a card's read waits this long (#682) */
/* 21: /dev/mtpline (mtpline.c) */
#define NNOTES		64
#define FB_SIZE		(LCD_W * LCD_H / 8)
#define NEVENTS		32		/* button event ring (power of 2) */

#define O_NONBLOCK	04000		/* from <fcntl.h> */

PRIVATE u8_t fbuf[FB_SIZE];
PRIVATE message fm;

/* Button events, filled by flipdev_tick() at interrupt level. */
PRIVATE u8_t ev_key[NEVENTS], ev_down[NEVENTS];
PRIVATE volatile u8_t ev_head, ev_tail;	/* wrap: NEVENTS divides 256 */
PRIVATE u8_t sel_wait;		/* poll(): SEL_RD buttons, SEL_WR speaker */
PRIVATE u8_t sel_head;		/* ev_head when the buttons registered */
PRIVATE u8_t fg_pre;		/* R7b.2: an alert preempts (PRE_*), 0: no */
#define PRE_ON		0x80
#define PRE_FG		0x40	/* the slot below was the foreground app */
#define PRE_SLOT	0x3F	/* the preempted foreground's slot + 1 */
PRIVATE u8_t pre_rd;		/* R7b.2: a reader parked meanwhile, slot + 1 */
PRIVATE volatile u8_t gp_watch;	/* R6.4: header pins watched for edges */
PRIVATE volatile u8_t gp_last;	/*   their levels at the last tick */
PRIVATE volatile u8_t gp_chg;	/*   changed since the last read */
PRIVATE u8_t spi_proc;	/* who holds the SPI pins (header 0-3), slot + 1 */
PRIVATE u8_t spi_open;	/*   which of /dev/spi (1), /dev/spiprog (2) are open */
PRIVATE u8_t spi_mode;	/*   0 or 3 */
PRIVATE u8_t spi_nop;	/*   kept opcode bytes of /dev/spi */
PRIVATE u8_t spi_op[SPI_OPMAX];
PRIVATE u16_t spi_khz;	/*   the clock */
PRIVATE u8_t gp_proc;		/*   who watches, slot + 1 (its close ends it) */
PRIVATE struct ie_state ie;	/* R6.7 part 3: a Dallas key emulated */
#define SEL_GPIO	4	/* sel_wait: a poller waits for an edge */
PRIVATE u8_t nt_st;		/* N.6: the card notice (NT_*) */
#define NT_KIND		3	/* the notice over every frame: */
#define NT_OUT		1	/*   the card is out */
#define NT_OTHER	2	/*   another card, or one that does not answer */
#define NT_NEW		0x40	/* the task draws it, flushes and buzzes */
#define NT_SEEN		0x80	/* the switch said "card in" at the last tick */
#define BL_DIMS		5	/* seconds of dimming, 10 % each */
#define BL_GONE		7	/* bl_want: off */
#define BL_SAVE		8	/* off, and the LCD in power save (T14d) */
#define LCD_SAVE_S	120	/* that long after the light went off */
PRIVATE unsigned last_buttons;	/* the buttons down, and these flags: */
#define SWALLOW		0x80000000u	/* a press woke the light */
#define BTN_EXTI	0x40000000u	/* edges interrupt; else the tick samples */
#define BTN_POLL	0x20000000u	/* one is down: the ms timer samples */
#define FG_LONG		0x02000000u	/* Back held long: SIGTERM due (task) */
#define FG_KILL		0x01000000u	/* SIGTERM sent: SIGKILL in FG_KILL_S */
#define FG_SLOT(b)	((int) ((b) >> 16 & 0xFF) - 1)	/* foreground proc */
#define FG_BITS		0x00FF0000u
#define FG_STAMP(b)	((b) >> 8 & 0xFF)	/* Back down (ticks), or the
						 * SIGTERM (seconds), mod 256 */
#define FG_STAMPS	0x0000FF00u
#define GE_SAVED	0x00000040u	/* R6.10: the LED saved in ge_led (task) */
#define GE_BLINK	0x00000080u	/* the red blink is lit now (task) */
#define GE_CHORD	0x04000000u	/* a gesture chord held since k_input */
#define GE_FIRE		0x08000000u	/* its hold time is reached: task work */
#define GE_OFF		0x10000000u	/* the foreground app turned them off */
#define BTN_ALL		0x3Fu		/* the buttons themselves */
#define BTN_FLAGS	(~BTN_ALL)
#define FG_LONG_T	HZ		/* Back held this long (ticks) */
#define FG_KILL_S	3		/* then SIGKILL after (s) */
#define BTN_MS		8	/* sampling while down, and the debounce */

/* R6.10 button gestures (T16): exactly these buttons held GE_HOLD toggles
 * the backlight's forced mode (1 off, 2 on; BKP15R bits 14-15).  Bits 0-5
 * of an entry are the buttons, 6-7 the action.  Never with Back (long
 * Back is R4b.8's).  The table is const for now; BTNIOCGTAB (root, from
 * /etc/flipper/gestures.conf) comes with a way to check the caller. */
PRIVATE const u8_t ge_tab[] = {
  BTN_LEFT | BTN_UP | 1 << 6,		/* forced off */
  BTN_RIGHT | BTN_DOWN | 2 << 6,	/* forced on */
};
#define GE_N		(sizeof(ge_tab) / sizeof(ge_tab[0]))
#define GE_HOLD		(3 * HZ / 2)	/* 1.5 s, in ticks */
#define GE_RED		64		/* the blink: red at ~25 % */
PRIVATE u8_t ge_led[3];		/* the LED before the blink (3 B) */
PRIVATE u8_t sp_quiet;		/* /dev/speaker: 100 - the volume (0: full);
				 * here it fills ge_led's padding */

/* Notes being played (/dev/speaker), timed by flipdev_tick(); the same
 * memory holds the infrared transmit ring while a frame goes out (one or
 * the other: EBUSY), so it costs no RAM. */
#define IR_TXQ		64		/* transmit ring (power of 2: u8 indices) */
#define PCM_HALF	120		/* samples: 7.7 ms at SPK_PCM_RATE */
PRIVATE union {
  struct { u16_t hz[NNOTES], ticks[NNOTES]; } sp;
  struct {			/* or samples (<minix/speaker.h>) */
	u8_t ring[2 * PCM_HALF];
	phys_bytes src;		/* the writer's samples still to take */
	unsigned left;
	u16_t gain;		/* 0..256, from the volume's cube */
	u8_t half, at;		/* the half being filled, and how far */
	u8_t idle;		/* halves that got nothing, in a row */
  } pcm;
  struct { u16_t txq[IR_TXQ]; } ir;
} sbuf;
#define note_hz		sbuf.sp.hz
#define note_ticks	sbuf.sp.ticks
#define ir_txq		sbuf.ir.txq
#define pcm_ring	sbuf.pcm.ring
#define pcm_src		sbuf.pcm.src
#define pcm_left	sbuf.pcm.left
#define pcm_gain	sbuf.pcm.gain
#define pcm_half	sbuf.pcm.half
#define pcm_at		sbuf.pcm.at
#define pcm_idle	sbuf.pcm.idle
PRIVATE volatile int note_n, note_i;	/* count, current; note_i == note_n:
					 * done */
PRIVATE volatile unsigned note_left;	/* ticks left of the current one;
					 * after the last: of the tail */
#define SP_TAIL		2		/* ticks the last tone goes on, so
					 * that the next write (a long note
					 * in pieces) joins it without a gap */
PRIVATE int sp_waiting, sp_caller, sp_proc, sp_count;
#define SPK_VOL		0xFFFF		/* the volume note's "frequency" */
#define SPK_VOLDEF	0xFFFE		/* the same, and the system default
					 * (K.7 Sound; kept in a backup
					 * register by the HAL) */

/* Samples (SPK_PCM): the ring is played by DMA half by half; while one
 * half sounds the other is filled from the writer's memory, where it is
 * pinned until the last sample is taken. */
#define PCM_SILENCE	128
#define PCM_END		3		/* halves without data, then stop */
PUBLIC u8_t pcm_on;		/* the ring is playing: sbuf.pcm is valid
				 * (bell() in klib.c looks at it) */

/* Infrared (/dev/ir).  Durations in the rings are 16 bits: microseconds
 * below 32768, else bit 15 and units of 64 us (up to 2 s). */
#define IR_TX_MAX	2048		/* durations per write */
#define IR_FREQ_FLAG	0x80000000UL	/* first word: carrier, not a time */
#define IR_HZ		38000
#define IR_DUTY		33
#define IR_GAP_MS	30		/* silence that ends a frame */
#define PU_POLL_MS	10		/* a frame's full buffer, looked for */
#define IR_ENC(us)	((us) < 0x8000 ? (u16_t) ((us) ? (us) : 1) \
				: (u16_t) (0x8000 | ((us) >> 6)))
/* IR_DEC uses v twice: never pass it an expression with side effects */
#define IR_DEC(v)	((v) & 0x8000 ? (u32_t) ((v) & 0x7FFF) << 6 : (u32_t) (v))

PRIVATE volatile u16_t rb;		/* the rainbow (R7b.5, see rb_step) */
PRIVATE volatile u8_t chl_st;		/* the charging light (CHL_*, below) */
PRIVATE volatile u8_t tx_h, tx_t;
PRIVATE volatile u8_t rtc_fired;	/* SIGRTC to INIT is due (R7b.1) */
PRIVATE volatile u8_t ir_rd;		/* a reader waits */
PRIVATE volatile u8_t ir_started, ir_done;	/* its frame began, ended */
PRIVATE u8_t ir_paused;			/* bit 0: a frame went out meanwhile;
					 * bits 1-7: IRIOCSGAP, the silence
					 * that ends a frame, in 2 ms (0:
					 * IR_GAP_MS).  One byte for both: the
					 * kernel's static RAM is at its budget */
#define IR_PAUSED	0x01
#define IR_GAP_OF(b)	(((b) >> 1) * 2)
PRIVATE u8_t pu_input;			/* 0 /dev/ir, 1 /dev/subghzraw, 2 /dev/rfid,
					 * 3 /dev/ibutton (Cyfral, Metakom) */
#define RF_POLL_MS	20		/* (as below) the ms timer's poll of a capture */
PRIVATE phys_bytes ib_q;		/* 3: the caller's struct ib_capt */
PRIVATE u8_t ib_lv, ib_pl;		/* 3: the first level; polls to wait */
PRIVATE u8_t ib_opens;			/* how often /dev/ibutton is open */
PRIVATE u8_t rf_polls;			/* RFID: ms timer polls so far */
PRIVATE u8_t tx_rfid;			/* the frame goes to the RFID antenna
					 * (1) or the CC1101's data pin (2) */
PRIVATE u8_t rf_held;			/* R6.5 p3: the field held up across a
					 * T5577 command and its reply */
PRIVATE u8_t rf_emu;			/* R6.5 p4: the emulating process + 1, 0 none */
PRIVATE u8_t rf_carrier;		/* R9.0.4: the read field, RFID_CARRIER_* */
PRIVATE u8_t rs_on;			/* R9.0.5: the streaming process + 1 */
PRIVATE volatile u8_t rs_done;		/*   halves of its ring filled (mod 256) */
PRIVATE u8_t rs_got;			/*   halves handed to its reads */
PRIVATE u8_t rs_wait;			/*   a read waits (ir_caller/proc/buf) */
#define SEL_RFID	8		/* sel_wait: a poller waits for a half */
PRIVATE phys_bytes er_runs;		/* R9.0.6: the run list (0: none) */
PRIVATE phys_bytes er_ring;		/*   the ring: ARR values, then CCR3 */
PRIVATE u16_t er_nruns, er_n;		/*   runs; words in each half-ring x2 */
PRIVATE u16_t er_i, er_left;		/*   the run playing, segments left */
PRIVATE u8_t rf_settle;			/* ms-timer ticks before a held read
					 * arms its capture (field settling) */
PRIVATE volatile u8_t tx_on, tx_done, tx_err;
PRIVATE short ir_caller, ir_proc, tx_caller, tx_proc;
PRIVATE u16_t ir_count, tx_count;
PRIVATE volatile u16_t tx_seg;		/* segments started (by the timer) */
PRIVATE u16_t tx_total, tx_fetch;	/* durations; next one to fetch */
PRIVATE phys_bytes ir_buf;		/* reader's buffer (pinned) */
PRIVATE vir_bytes tx_vir;		/* first duration */
#define CYC_US		(hal_cpu_hz() / 1000000)	/* cycles per us */
#define RING_N(h, t)	((u8_t) ((h) - (t)))	/* entries in a ring */

/* A process blocked in a read of /dev/buttons. */
PRIVATE int rd_waiting;
PRIVATE int rd_caller, rd_proc, rd_count;
PRIVATE vir_bytes rd_vir;

FORWARD _PROTOTYPE( void reply, (int code, int replyee, int proc, int status) );
FORWARD _PROTOTYPE( int do_rw, (message *m_ptr)			);
FORWARD _PROTOTYPE( int rtc_ioctl, (message *m_ptr)			);
FORWARD _PROTOTYPE( int rtc_int, (int irq)				);
/* R7b.5: colour sequences run by the task from the ms timer: rainbow (the
 * six colours of the pride flag), dual, dualsoft and morph (two colours
 * given).  Each colour is held for its mode's time, then glides into the
 * next in steps of RB_MS.  rb: on, the next step is due, the mode, the
 * colour and the step within its glide. */
#define RB_ON		0x8000
#define RB_DUE		0x4000
#define RB_MODE(r)	((r) >> 12 & 3)
#define RB_COLOUR(r)	((r) >> 8 & 7)
#define RB_STEPOF(r)	((r) & 0x7F)
/* Ikurrina (owner 2026-11-20): the Basque flag's red, green and white,
 * glided like the rainbow, while the boot splash is up.  It is mode 0 with
 * RB_ALT, a bit the sequences leave free (the step needs only 0x7F). */
#define RB_ALT		0x0080
#define RB_MS		40
/* The console-activity mode ("echo console COLOUR >/dev/led", owner
 * 2026-11-18): a short flash in rb_user[0] for USB console traffic.  It
 * uses rb's free bits, not RB_ON, so the sequences' code never sees it:
 * RB_CONS the mode, RB_LIT the flash is on, RB_REST the pause after it
 * (so steady traffic blinks instead of glowing).  0 B RAM. */
#define RB_CONS		0x0800
#define RB_LIT		0x0080
#define RB_REST		0x0040
#define CA_ON_MS	40
#define CA_OFF_MS	60
PRIVATE const struct {
	char name[9];
	u8_t ncol, glide;		/* colours; steps of RB_MS to the next */
	u16_t hold;			/* ms at the colour (0: glide on) */
} rb_mode[4] = {
	{ "rainbow",  6, 5, 960 },	/* 1 s each, 0.2 s glide (owner) */
	{ "dual",     2, 1, 500 },	/* switches every 0.5 s */
	{ "dualsoft", 2, 5, 960 },	/* as rainbow */
	{ "morph",    2, 125, 0 },	/* 5 s there, 5 s back */
};
PRIVATE const u8_t rb_col[6][3] = {	/* PWM, white = 200:128:96 */
	{ 200, 0, 0 }, { 200, 32, 0 }, { 200, 128, 0 },
	{ 0, 128, 0 }, { 0, 0, 96 }, { 120, 0, 96 },
};
PRIVATE const u8_t rb_white[3] = { 200, 128, 96 };	/* white in PWM */
PRIVATE const u8_t rb_iku[3][3] = {	/* red, green, white (PWM) */
	{ 200, 0, 0 }, { 0, 128, 0 }, { 200, 128, 96 },
};
/* (rb, the rainbow's state, is declared next to the IR ring indices:
 * there it fills their padding, 0 B) */
PRIVATE u8_t rb_user[2][3];		/* dual, dualsoft, morph: PWM */
/* The charging LED (the user's wish, 2026-12-07; "echo charge MODE
 * [COLOUR [COLOUR]] >/dev/led", "echo full off|COLOUR >/dev/led", from
 * Settings > Power at boot): while the charger charges, MODE (one colour,
 * morph between two, ikurrina, rainbow); when it is done with power still
 * in, the full colour or dark.  The clock task gives the charger's state
 * (flipdev_charge); a program that lights the LED (an alert) has it until
 * it writes "off", then the charging light comes back.  The settings
 * are kept in backup registers (hal_chl_get, 4 bits a channel); 1 B RAM. */
#define CHL_OFF		0
#define CHL_COLOUR	1
#define CHL_MORPH	2
#define CHL_IKU		3
#define CHL_RAINBOW	4
#define CHL_STATE	0x03		/* chl_st: 0 none, 1 charging, 2 full */
#define CHL_NEW		0x04		/* the state changed: apply */
#define CHL_FREE	0x08		/* no program's light (0 at boot: the
					 * splash's, until rc's "off") */
#define CHL_SEC		0xF0		/* the last read's second, mod 16 */
/* (chl_st is declared next to rb: it fills padding, 0 B) */
FORWARD _PROTOTYPE( void chl_rgb, (u32_t c, u8_t *pwm)			);
FORWARD _PROTOTYPE( void chl_apply, (void)				);
FORWARD _PROTOTYPE( int led_bad, (int free)				);
FORWARD _PROTOTYPE( void rb_start, (int m)				);
FORWARD _PROTOTYPE( void rb_step, (void)				);
FORWARD _PROTOTYPE( void rb_iku_start, (void)			);
extern const unsigned char splash_fb[];	/* hal/common/splash.c */
extern const unsigned char splash_bye_fb[];
FORWARD _PROTOTYPE( void ca_step, (void)				);
FORWARD _PROTOTYPE( int led_text, (phys_bytes user, int count)		);
FORWARD _PROTOTYPE( int deliver, (int proc, vir_bytes vir, int count)	);
FORWARD _PROTOTYPE( void do_hardint, (void)				);
FORWARD _PROTOTYPE( int fg_preempt, (int proc)				);
FORWARD _PROTOTYPE( void fg_release, (void)				);
FORWARD _PROTOTYPE( int do_select, (message *m_ptr)			);
FORWARD _PROTOTYPE( int rs_start, (message *m_ptr, int sg)		);
FORWARD _PROTOTYPE( void rs_stop, (void)				);
FORWARD _PROTOTYPE( int rs_take, (phys_bytes user)			);
FORWARD _PROTOTYPE( int rs_int, (int irq)				);
FORWARD _PROTOTYPE( int er_start, (message *m_ptr)			);
FORWARD _PROTOTYPE( void er_fill, (int half)				);
FORWARD _PROTOTYPE( int ow_run, (message *m_ptr)			);
FORWARD _PROTOTYPE( int ib_emu, (message *m_ptr)			);
FORWARD _PROTOTYPE( void ib_stop, (void)				);
FORWARD _PROTOTYPE( void ib_edge, (void)				);
FORWARD _PROTOTYPE( int ib_play, (message *m_ptr)			);
FORWARD _PROTOTYPE( int ib_capt, (message *m_ptr)			);
FORWARD _PROTOTYPE( void gp_stop, (void)				);
FORWARD _PROTOTYPE( void gp_exti, (void)				);
FORWARD _PROTOTYPE( int gp_ioctl, (message *m_ptr)			);
FORWARD _PROTOTYPE( int spi_ioctl, (message *m_ptr)			);
FORWARD _PROTOTYPE( int spi_rw, (message *m_ptr, phys_bytes user, int count)	);
FORWARD _PROTOTYPE( int spi_open_dev, (message *m_ptr)			);
FORWARD _PROTOTYPE( void spi_release, (void)				);
FORWARD _PROTOTYPE( void nt_over, (void)				);
FORWARD _PROTOTYPE( void nt_box, (char *l1, char *l2)			);
FORWARD _PROTOTYPE( void nt_text, (char *s, int y)			);
FORWARD _PROTOTYPE( void sel_check, (void)				);
FORWARD _PROTOTYPE( void sp_play, (void)				);
FORWARD _PROTOTYPE( void lc_newline, (void)				);
FORWARD _PROTOTYPE( void lc_frame, (void)				);
FORWARD _PROTOTYPE( int ir_tx_int, (int irq)				);
FORWARD _PROTOTYPE( int pcm_write, (message *m_ptr, phys_bytes user,
						int count, unsigned rate) );
FORWARD _PROTOTYPE( void pcm_turn, (void)				);
FORWARD _PROTOTYPE( void pcm_stop, (void)				);
FORWARD _PROTOTYPE( void sp_stop, (void)				);
FORWARD _PROTOTYPE( int ir_write, (message *m_ptr, phys_bytes user, int count) );
FORWARD _PROTOTYPE( void bl_apply, (void) );
FORWARD _PROTOTYPE( int bl_want, (u32_t st, clock_t now) );
FORWARD _PROTOTYPE( unsigned btn_sample, (void) );
FORWARD _PROTOTYPE( int btn_int, (int irq) );
FORWARD _PROTOTYPE( int power_read, (phys_bytes user, int count) );
FORWARD _PROTOTYPE( int power_write, (phys_bytes user, int count) );
FORWARD _PROTOTYPE( int ow_read_rom, (phys_bytes user) );
FORWARD _PROTOTYPE( int adc_read, (phys_bytes user, int count) );
FORWARD _PROTOTYPE( int adc_put, (char *line, int n, int v) );
FORWARD _PROTOTYPE( int subghz_write, (phys_bytes user, int count) );
FORWARD _PROTOTYPE( int subghz_read, (phys_bytes user, int count) );
FORWARD _PROTOTYPE( int sg_put, (char *line, int n, int v) );
FORWARD _PROTOTYPE( int sg_tx_check, (u32_t ms, u32_t *hzp, u32_t *limit) );
FORWARD _PROTOTYPE( int sg_raw_write, (message *m_ptr, phys_bytes user,
							int count) );
FORWARD _PROTOTYPE( int sg_pkt_rw, (message *m_ptr, phys_bytes user, int count) );
FORWARD _PROTOTYPE( int sg_ioctl, (message *m_ptr) );
FORWARD _PROTOTYPE( int adcs_config, (phys_bytes user, int count) );
FORWARD _PROTOTYPE( int adcs_read, (message *m_ptr, phys_bytes user, int count) );
FORWARD _PROTOTYPE( void adcs_end, (int ok) );
/* the ADC stream (R6.4 part 2, see adcs_read) */
PRIVATE u32_t as_cfg;		/* rate << 4 | pin; 0: not set */
/* (sg_state, the Sub-GHz receiver: SG_ON listening, SG_READ read lately;
 * here, next to the stream's bytes, it costs no padding) */
PRIVATE u8_t sg_state;
PRIVATE u8_t as_proc;		/* the reader + 1, 0: none */
PRIVATE u8_t as_caller, as_done;
PRIVATE u16_t as_count;
PRIVATE u16_t sg_region;		/* R8.2: SG_REGION('E','U'); 0 none */
PRIVATE u16_t sg_rev;			/* QEMU: a fake frame's reader to
					 * revive, bytes + 1 (issue #302) */
FORWARD _PROTOTYPE( int fg_other, (int proc) );
FORWARD _PROTOTYPE( int fg_ioctl, (message *m_ptr) );
FORWARD _PROTOTYPE( void fg_hold, (unsigned now) );
FORWARD _PROTOTYPE( int ge_match, (unsigned now) );
FORWARD _PROTOTYPE( int ge_blink_on, (clock_t e, clock_t hold_ticks) );
FORWARD _PROTOTYPE( void ge_hold, (void) );
FORWARD _PROTOTYPE( void ge_task, (void) );
FORWARD _PROTOTYPE( int bl_state, (u32_t st) );
FORWARD _PROTOTYPE( void ir_fill, (void)				);
FORWARD _PROTOTYPE( int ir_rx_arm, (void)				);
FORWARD _PROTOTYPE( int ir_ioctl, (message *m_ptr)			);
FORWARD _PROTOTYPE( int rfid_read, (message *m_ptr, phys_bytes user,
							int count)	);
FORWARD _PROTOTYPE( int pulse_read, (message *m_ptr, phys_bytes user,
						int count, int input)	);
FORWARD _PROTOTYPE( void ir_rx_end, (int r)				);
FORWARD _PROTOTYPE( unsigned rf_durations, (unsigned n)			);
FORWARD _PROTOTYPE( unsigned ib_durations, (unsigned n)			);
FORWARD _PROTOTYPE( void rfid_tx_off, (void)				);
FORWARD _PROTOTYPE( void rfid_field_off, (void)				);
FORWARD _PROTOTYPE( int rfid_ioctl, (message *m_ptr)			);
FORWARD _PROTOTYPE( int nfc_ioctl, (message *m_ptr)			);
FORWARD _PROTOTYPE( int nfc_up, (void)					);
#if !LATTRACE
FORWARD _PROTOTYPE( int nfc_rw, (message *m_ptr, phys_bytes user,
							int count)	);
#endif
FORWARD _PROTOTYPE( int rfid_emu_start, (message *m_ptr)			);
FORWARD _PROTOTYPE( void rfid_emu_off, (void)				);
FORWARD _PROTOTYPE( void ir_stop_tx, (void)				);

#include "hiddev.c"		/* USB HID, /dev/hidkbd... (R11.3.1) */
#include "mtpline.c"		/* /dev/mtpline: MTP, USB or QEMU's line (R10.4) */

/* The console on the LCD (launcher: "Console"): what goes out on the
 * console (cons.c) is also drawn into fbuf, which holds the screen anyway,
 * so it costs no buffer: 32 x 10 characters of the 4x6 font, scrolled by
 * shifting the pixel columns.  A one-byte write of 'C' to /dev/lcd turns
 * it on, any other write (an app drawing) off.  The task pushes the
 * screen out at most every LC_TICKS clock ticks. */
/* The console view has a 1-pixel frame with a 1-pixel gap inside (owner
 * 2026-11-18: not an empty screen): text from (LC_X0, LC_Y0), 31 x 10. */
#define LC_X0		2
#define LC_Y0		2
#define LC_COLS		((LCD_W - 2 * LC_X0) / 4)
#define LC_ROWS		((LCD_H - 2 * LC_Y0) / 6)
#define LC_TEXT		(((1ULL << (LC_ROWS * 6)) - 1) << LC_Y0)	/* rows */
#define LC_TICKS	(HZ / 15)
extern const unsigned char font_4x6[95][6];	/* hal/common/font4x6.c */
PRIVATE u8_t lc_on, lc_x, lc_y, lc_esc, lc_wait;
PRIVATE volatile u8_t lc_dirty;

/*===========================================================================*
 *				flipdev_task				     *
 *===========================================================================*/
PUBLIC void flipdev_task()
{
  int r;

  last_buttons = hal_buttons();
  for (r = 0; hal_btn_irq(r) >= 0; r++) {	/* T14b: one handler, 3 lines */
	put_irq_handler(hal_btn_irq(r), btn_int);
	enable_irq(hal_btn_irq(r));
  }
  if (r > 0) {			/* the ms timer samples until all are up */
	lock();
	last_buttons |= BTN_EXTI | BTN_POLL;
	mt_arm(MT_BUTTONS, BTN_MS);
	unlock();
  }
  sp_quiet = 100 - hal_vol_default();	/* K.7: the system's volume */
  {	/* the backlight as it was set before the reset, and on */
	u32_t st = hal_bl_state() & ~(HAL_BL_OFF | HAL_BL_STEPS | HAL_BL_MODES);

	hal_bl_state_set(st);
	hal_backlight(HAL_BL_LEVEL(st));
  }
  rb_iku_start();		/* the splash is up: ikurrina; rc ends it */
  if ((r = hal_ib_play_irq()) >= 0) {	/* #490: Cyfral and Metakom keys */
	put_irq_handler(r, ir_tx_int);	/* the pulse engine's handler again */
	enable_irq(r);
  }
  if ((r = hal_rfid_emu_irq()) >= 0) {	/* R9.0.6, the same way */
	put_irq_handler(r, ir_tx_int);
	enable_irq(r);
  }
  if ((r = hal_rfid_stream_irq()) >= 0) {	/* R9.0.5 */
	put_irq_handler(r, ir_tx_int);	/* the pulse engine's handler: no
					 * new slot (all NR_IRQ_HANDLERS used);
					 * it passes this vector to rs_int */
	enable_irq(r);
  }
  if ((r = hal_pcm_irq()) >= 0) {	/* samples, the same way */
	put_irq_handler(r, ir_tx_int);
	enable_irq(r);
  }
  if ((r = hal_gpio_edge_irq()) >= 0) {	/* R6.4: PA4's EXTI line */
	put_irq_handler(r, btn_int);	/* the buttons' handler: no new
					 * slot (all NR_IRQ_HANDLERS used);
					 * it acks the GPIO lines first */
	enable_irq(r);
  }
  if ((r = hal_rtc_alarm_irq()) >= 0) {	/* R7b.1 */
	put_irq_handler(r, rtc_int);
	enable_irq(r);
  }
  line_init();				/* /dev/mtpline (R10.4) */
  if ((r = hal_ir_tx_irq()) >= 0) {
	hal_ir_tx_stop();			/* whatever ran before us */
	put_irq_handler(r, ir_tx_int);
	enable_irq(r);
  }

  while (TRUE) {
	receive(ANY, &fm);
	if (fm.m_source == HARDWARE) {
		do_hardint();
		continue;
	}
	switch (fm.m_type) {
	case DEV_OPEN:
	case DEV_CLOSE:
		if (IS_HID(fm.DEVICE)) {
			r = hid_open(&fm);
			break;
		}
		if (fm.m_type == DEV_CLOSE && fm.DEVICE == SPK_MINOR
							&& !sp_waiting)
			sp_quiet = 100 - hal_vol_default();	/* the default
							 * again (K.7) */
		if (fm.m_type == DEV_CLOSE && fm.DEVICE == IR_MINOR)
			ir_paused &= IR_PAUSED;	/* the default gap again */
		if (fm.m_type == DEV_CLOSE && fm.DEVICE == GPIO_MINOR
				&& gp_proc == fm.PROC_NR + 1) gp_stop();
		if (fm.DEVICE == SPI_MINOR || fm.DEVICE == SPIPROG_MINOR) {
			if (fm.m_type == DEV_OPEN) {
				r = spi_open_dev(&fm);
				break;
			}
			spi_open &= ~(fm.DEVICE == SPI_MINOR ? 1 : 2);
			if (spi_open == 0 && spi_proc != 0) spi_release();
		}
		if (fm.DEVICE == IBUTTON_MINOR) {	/* IB_ALONE */
			if (fm.m_type == DEV_OPEN) ib_opens++;
			else if (ib_opens > 0) ib_opens--;
		}
		if (fm.m_type == DEV_CLOSE && fm.DEVICE == IBUTTON_MINOR
				&& ie.proc == fm.PROC_NR + 1) ib_stop();
		if (fm.m_type == DEV_CLOSE && fm.DEVICE == NFC_MINOR) {
			pm_busy &= ~PM_NFC;		/* #682 */
			if (hal_nfc_active())
				hal_nfc_stop();	/* the field off (#390) */
		}
		if (fm.m_type == DEV_CLOSE && fm.DEVICE == SGRAW_MINOR
				&& rs_on == fm.PROC_NR + 1) rs_stop();	/* #302 */
		if (fm.m_type == DEV_CLOSE && fm.DEVICE == RFID_MINOR) {
			rf_carrier = RFID_CARRIER_125;	/* R9.0.4 */
			if (rs_on == fm.PROC_NR + 1) rs_stop();	/* R9.0.5 */
		}
		if (fm.m_type == DEV_CLOSE && fm.DEVICE == RFID_MINOR) {
			if (rf_held) rfid_field_off();	/* the holder let go */
			if (rf_emu != 0) rfid_emu_off();
		}
		r = (unsigned) fm.DEVICE <= LAST_MINOR
				|| fm.DEVICE == SGPKT_MINOR
				|| fm.DEVICE == SPI_MINOR
				|| fm.DEVICE == SPIPROG_MINOR
				|| fm.DEVICE == NFC_MINOR ? OK : ENXIO;
		if (fm.DEVICE == BLE_MINOR) {	/* an open starts the stack */
			r = fm.m_type != DEV_OPEN ? OK : hal_ble_open();
			r = r == 0 ? OK : r == -2 ? EAGAIN : ENXIO;
		}
#if LATTRACE
		if (fm.DEVICE == LAT_MINOR) r = OK;
#endif
		if (fm.DEVICE == LINE_MINOR) {
			/* open()'s mode: a reader only asks for the state
			 * (USBIOCGFILES), maybe in the middle of mtpd's frame */
			if (fm.m_type == DEV_OPEN && (fm.COUNT & W_BIT))
				hal_line_open();
			r = OK;
		}
		break;
	case DEV_READ:
	case DEV_WRITE:
		r = do_rw(&fm);
		break;
	case DEV_IOCTL:
		r = IS_HID(fm.DEVICE) ? hid_ioctl(&fm)
		  : fm.DEVICE == RTC_MINOR ? rtc_ioctl(&fm)
		  : fm.DEVICE == LINE_MINOR ? line_ioctl(&fm)
		  : fm.DEVICE == RFID_MINOR ? rfid_ioctl(&fm)
		  : fm.DEVICE == NFC_MINOR ? nfc_ioctl(&fm)
		  : fm.DEVICE == IBUTTON_MINOR ? ow_run(&fm)
		  : fm.DEVICE == IR_MINOR ? ir_ioctl(&fm)
		  : fm.DEVICE == GPIO_MINOR ? gp_ioctl(&fm)
		  : fm.DEVICE == SPI_MINOR || fm.DEVICE == SPIPROG_MINOR
		    ? spi_ioctl(&fm)
		  : fm.DEVICE == SUBGHZ_MINOR || fm.DEVICE == SGRAW_MINOR
		    || fm.DEVICE == SGPKT_MINOR ? sg_ioctl(&fm)
		  : fg_ioctl(&fm);
		break;
	case DEV_SELECT:
		r = do_select(&fm);
		break;
	case CANCEL:
		if (rd_waiting && rd_proc == fm.PROC_NR) rd_waiting = FALSE;
		if (ln_proc == fm.PROC_NR) ln_rd = ln_wr = FALSE;
		if (hid_rdp == fm.PROC_NR + 1) hid_rdp = 0;
		if (pre_rd == fm.PROC_NR + 1) pre_rd = 0;	/* R7b.2 */
		if (rs_wait && ir_proc == fm.PROC_NR) rs_wait = 0;	/* R9.0.5 */
		if (ir_rd && ir_proc == fm.PROC_NR) ir_rx_end(1);
		if (tx_on && tx_proc == fm.PROC_NR) {	/* stop sending */
			ir_stop_tx();
			tx_on = FALSE;
			if (tx_rfid == 2) {		/* Sub-GHz */
				hal_subghz_tx_end();
				hal_ir_target(0);
				proc_addr(tx_proc)->p_physio = FALSE;
				tx_rfid = FALSE;
			} else if (tx_rfid && rf_held) {	/* the whole session */
				rfid_field_off();
				tx_rfid = FALSE;
			} else if (tx_rfid) rfid_tx_off();
		}
		if (rf_emu == fm.PROC_NR + 1) rfid_emu_off();	/* R6.5 p4 */
		if (as_proc == fm.PROC_NR + 1) adcs_end(FALSE);	/* R4b.5 */
		if (sp_waiting && sp_proc == fm.PROC_NR) sp_stop();
		r = EINTR;
		break;
	default:
		r = EINVAL;
	}
	reply(TASK_REPLY, fm.m_source, fm.PROC_NR, r);
	if (sg_rev != 0) {		/* QEMU: a fake frame was read */
		reply(REVIVE, ir_caller, ir_proc, (int) sg_rev - 1);
		sg_rev = 0;
	}
	if (sel_wait) sel_check();	/* e.g. a tune cancelled */
	hid_check();			/* e.g. a persona let go */
  }
}


/*===========================================================================*
 *				flipdev_xit				     *
 *===========================================================================*/
PUBLIC void flipdev_xit(proc_nr)
int proc_nr;			/* the process that has exited */
{
/* Called by the SYSTEM task (do_xit) before MM gives the memory away.
 * What the process owned stops now, not at the device's last close: a
 * child from fork() may still hold the file, and a stream or emulation
 * would go on reading or writing by DMA into memory that is no longer
 * the process's (review of #214).  No replies: FS cancels the exiting
 * process's own waits itself. */
  if (rs_on == proc_nr + 1) {		/* R9.0.5: the stream */
	rs_wait = 0;
	rs_stop();
  }
  if (rf_emu == proc_nr + 1) rfid_emu_off();	/* R6.5 part 4 */
  if (ie.proc == proc_nr + 1) ib_stop();	/* R6.7: a key emulated */
  if (as_proc == proc_nr + 1) adcs_end(FALSE);	/* R4b.5: an ADC stream */
  if (gp_proc == proc_nr + 1) gp_stop();	/* R6.4: a watched pin */
  if (spi_proc == proc_nr + 1) spi_release();	/* the SPI pins, both devices */
  if (ln_proc == proc_nr) ln_rd = ln_wr = FALSE;	/* /dev/mtpline */
}


/*===========================================================================*
 *				gp_stop					     *
 *===========================================================================*/
PRIVATE void gp_stop()
{
/* R6.4: no pin is watched any more (the watcher stopped, closed the
 * device or exited): the tick stops sampling, Stop2 is allowed again. */
  unsigned i;

  lock();
  gp_watch = gp_chg = 0;
  gp_proc = 0;
  unlock();
  for (i = 0; i < HAL_GPIO_PINS; i++)
	if (hal_gpio_edge_pins() & 1 << i) (void) hal_gpio_edge(i, 0);
  pm_busy &= ~PM_GPIO;
}


/*===========================================================================*
 *				gp_exti					     *
 *===========================================================================*/
PRIVATE void gp_exti()
{
/* In an interrupt handler (R6.4): the EXTI pins that changed.  An edge
 * counts even if the pin is back where it was (a short pulse). */
  unsigned m = hal_gpio_edge_ack(), i;

  if ((m &= gp_watch) == 0) return;
  for (i = 0; i < HAL_GPIO_PINS; i++)
	if (m & 1 << i)
		gp_last = (gp_last & ~(1 << i)) | (hal_gpio_read(i) == 1) << i;
  gp_chg |= m;
  if (sel_wait & SEL_GPIO) interrupt(PRINTER);
}



/*===========================================================================*
 *				gp_ioctl				     *
 *===========================================================================*/
PRIVATE __attribute__((noinline)) int gp_ioctl(m_ptr)
message *m_ptr;
{
/* GPIOCDHT (#358, <minix/gpio.h>): one AM2301/DHT read on a header pin.
 * The start pulse and the answer are timed with the cycle counter while
 * interrupts stay enabled (L4 unchanged): an interrupt only stretches the
 * segment it falls in, and the frame's checksum catches a bit it spoils.
 * The task is busy for about 7 ms (1.1 ms pulse, ~5 ms answer).
 * noinline: d (192 B) is on the stack only during this call; inlined into
 * flipdev_task it grew the task's frame for good (100 -> 244 B of the 768)
 * and the deep paths (MTP) ran off the stack: watchdog resets. */
  struct gpio_dht d;
  phys_bytes user;
  u16_t last, t;
  int lvl, v, polite;

  if (m_ptr->TTY_REQUEST != GPIOCDHT) return(ENOTTY);
  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(d));
  if (user == 0) return(EFAULT);
  memset(&d, 0, sizeof(d));		/* all of it goes back to the caller */
  phys_copy(user, vir2phys(&d.pin), (phys_bytes) sizeof(d.pin));
  polite = d.pin & GPIO_DHT_FREE;
  d.pin &= ~GPIO_DHT_FREE;
  if ((unsigned) d.pin >= HAL_GPIO_PINS) return(EINVAL);
  if (gp_watch & 1 << d.pin) return(EBUSY);	/* a watcher's pin */
  if (spi_proc != 0 && d.pin < 4) return(EBUSY);	/* SPI's */
  v = hal_gpio_busy(d.pin);
  if (v == 2) return(EBUSY);			/* an output, or in use */
  if (polite && (v != 0 || as_proc != 0)) return(EBUSY);

  (void) hal_gpio(d.pin, HAL_GPIO_LOW);		/* the start: >= 1 ms low */
  hal_ow_delay(1100);
  (void) hal_gpio(d.pin, HAL_GPIO_IN_UP);	/* let go */
  last = hal_ow_now();
  d.first = lvl = hal_gpio_read(d.pin);
  d.n = 0;
  while (d.n < GPIO_DHT_MAX) {
	t = hal_ow_now();
	v = hal_gpio_read(d.pin);
	if (v != lvl) {
		d.us[d.n++] = (u16_t) (t - last);
		last = t;
		lvl = v;
	} else if ((u16_t) (t - last) > 200) break;	/* idle: the end */
  }
  (void) hal_gpio(d.pin, HAL_GPIO_OFF);		/* the module's pull-up */
  phys_copy(vir2phys(&d), user, (phys_bytes) sizeof(d));
  return(OK);
}


/*===========================================================================*
 *				spi_release				     *
 *===========================================================================*/
PRIVATE void spi_release()
{
/* The holder closed both devices or exited: the four pins go back to analog,
 * high impedance, as /dev/gpio's "off", and the kept opcode is forgotten. */
  unsigned i;

  spi_proc = 0;
  spi_open = 0;
  spi_nop = 0;
  pm_busy &= ~PM_SPI;
  for (i = 0; i < 4; i++) (void) hal_gpio(i, HAL_GPIO_OFF);
}


/*===========================================================================*
 *				spi_open_dev				     *
 *===========================================================================*/
PRIVATE int spi_open_dev(m_ptr)
message *m_ptr;
{
/* open() of /dev/spi or /dev/spiprog (<minix/spi.h>): the first open takes
 * the pins for the process, later ones of the same process share them.  The
 * pins are clocked here, not by SPI1, so no radio can be in the way. */
  if (spi_proc != 0 && spi_proc != m_ptr->PROC_NR + 1) return(EBUSY);
  if (spi_proc == 0) {
	if (gp_watch & 0x0F) return(EBUSY);		/* /dev/gpio watches */
	spi_mode = 0;
	spi_khz = 1000;
	spi_nop = 0;
	(void) hal_gpio(2, HAL_GPIO_HIGH);	/* CS high, then the rest */
	(void) hal_gpio(3, HAL_GPIO_LOW);
	(void) hal_gpio(0, HAL_GPIO_LOW);
	(void) hal_gpio(1, HAL_GPIO_IN);
	spi_proc = m_ptr->PROC_NR + 1;
	pm_busy |= PM_SPI;		/* CS may be low: no Stop2 meanwhile */
  }
  spi_open |= m_ptr->DEVICE == SPI_MINOR ? 1 : 2;
  return(OK);
}


/*===========================================================================*
 *				spi_ioctl				     *
 *===========================================================================*/
PRIVATE int spi_ioctl(m_ptr)
message *m_ptr;
{
/* SPIIOCCONF: the clock and the mode, for both devices. */
  struct spi_conf c;
  phys_bytes user;
  unsigned long khz;

  if (m_ptr->TTY_REQUEST != SPIIOCCONF) return(ENOTTY);
  if (spi_proc != m_ptr->PROC_NR + 1) return(EBUSY);	/* not the holder's */
  user = numap_src(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(c));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&c), (phys_bytes) sizeof(c));
  if (c.mode != 0 && c.mode != 3) return(EINVAL);
  khz = c.hz == 0 ? 1000 : c.hz / 1000;
  if (khz < 1) khz = 1;
  if (khz > SPI_KHZ_MAX) khz = SPI_KHZ_MAX;
  spi_mode = c.mode;
  spi_khz = (u16_t) khz;
  (void) hal_gpio(3, spi_mode & 1);	/* the clock idles high in mode 3 */
  return(OK);
}


/*===========================================================================*
 *				spi_rw					     *
 *===========================================================================*/
PRIVATE __attribute__((noinline)) int spi_rw(m_ptr, user, count)
message *m_ptr;
phys_bytes user;		/* the caller's buffer (numap'ed by do_rw) */
int count;
{
/* /dev/spi: write keeps an opcode (nothing is sent), read is the whole
 * transaction.  /dev/spiprog: a write is the whole transaction.  The
 * opcodes allowed are spiop.c's.  The device task is busy while the bits go
 * out, at most 10 ms (the whole task serves every device), with interrupts
 * on: one only stretches a half period. */
  u8_t b[SPI_OPMAX];
  unsigned long bits;
  int r, n;

  if (spi_proc != m_ptr->PROC_NR + 1) return(EBUSY);	/* a child's copy */
  if (m_ptr->DEVICE == SPI_MINOR && m_ptr->m_type == DEV_WRITE) {
	if (count > SPI_OPMAX) return(EINVAL);
	phys_copy(user, vir2phys(b), (phys_bytes) count);
	n = spiop_rd(b[0]);
	if (n == 0) return(EPERM);
	if (n != count) return(EINVAL);
	memcpy(spi_op, b, (size_t) count);
	spi_nop = (u8_t) count;
	return(count);
  }
  if (m_ptr->DEVICE == SPI_MINOR) {			/* read */
	if (spi_nop == 0) return(EINVAL);		/* no opcode kept */
	if (count > SPI_RDMAX) count = SPI_RDMAX;
	/* what fits in 10 ms at this clock: 10 * khz bits in all */
	bits = 10UL * spi_khz;
	if (bits < 8UL * (spi_nop + 1)) return(EINVAL);	/* even 1 byte */
	if ((unsigned long) count > bits / 8 - spi_nop)
		count = (int) (bits / 8 - spi_nop);
	(void) hal_gpio(2, HAL_GPIO_LOW);
	hal_spi_xfer(spi_op, (u8_t *) 0, spi_nop, spi_khz);
	hal_spi_xfer((u8_t *) 0, (u8_t *) user, (unsigned) count, spi_khz);
	(void) hal_gpio(3, spi_mode & 1);
	(void) hal_gpio(2, HAL_GPIO_HIGH);
	return(count);
  }
  /* /dev/spiprog */
  if (m_ptr->m_type != DEV_WRITE) return(EINVAL);
  if (count > SPI_PROGMAX) return(EINVAL);
  /* only the first bytes are looked at; the data goes out of the caller's
   * memory (the caller waits for this call, nothing changes it) */
  phys_copy(user, vir2phys(b), (phys_bytes) (count < 5 ? count : 5));
  if ((r = spiop_wr(b, count)) != 0) return(r);
  if (8UL * count > 10UL * spi_khz) return(EINVAL);	/* too slow a clock */
  (void) hal_gpio(2, HAL_GPIO_LOW);
  hal_spi_xfer((u8_t *) user, (u8_t *) 0, (unsigned) count, spi_khz);
  (void) hal_gpio(3, spi_mode & 1);
  (void) hal_gpio(2, HAL_GPIO_HIGH);
  return(count);
}


/*===========================================================================*
 *				do_select				     *
 *===========================================================================*/
PRIVATE int do_select(m_ptr)
message *m_ptr;
{
/* DEV_SELECT (R4b.6): the ops of COUNT ready now; with SEL_NOTIFY remember
 * the buttons' and the speaker's that are not; ops 0: forget them.  One
 * registration per minor for all pollers (FS keeps who they are).
 */
  int ops = m_ptr->COUNT, want = ops & (SEL_RD | SEL_WR), r = want;

  if (IS_HID(m_ptr->DEVICE)) return(hid_select(m_ptr));
  if (m_ptr->DEVICE == LINE_MINOR) return(line_select(m_ptr));
  if (ops == 0) {
	if (m_ptr->DEVICE == BTN_MINOR) sel_wait &= ~SEL_RD;
	if (m_ptr->DEVICE == SPK_MINOR) sel_wait &= ~SEL_WR;
	if (m_ptr->DEVICE == GPIO_MINOR) sel_wait &= ~SEL_GPIO;
	if (m_ptr->DEVICE == RFID_MINOR) sel_wait &= ~SEL_RFID;
	return(0);
  }
  switch (m_ptr->DEVICE) {
  case BTN_MINOR:		/* a write is the QEMU tests' fake: ready */
	if (ev_head == ev_tail || fg_other(m_ptr->PROC_NR)) r &= ~SEL_RD;
	if ((ops & SEL_NOTIFY) && (want & ~r & SEL_RD)) {
		if (!(sel_wait & SEL_RD)) sel_head = (u8_t) ev_head;
		sel_wait |= SEL_RD;
	}
	break;
  case RFID_MINOR:		/* R9.0.5: streaming, a half to read */
	if (rs_on != 0 && rs_done == rs_got) r &= ~SEL_RD;
	if ((ops & SEL_NOTIFY) && (want & ~r & SEL_RD)) sel_wait |= SEL_RFID;
	break;
  case GPIO_MINOR:		/* R6.4: with pins watched, an edge */
	if (gp_watch != 0 && gp_chg == 0) r &= ~SEL_RD;
	if ((ops & SEL_NOTIFY) && (want & ~r & SEL_RD)) sel_wait |= SEL_GPIO;
	break;
  case SPK_MINOR:		/* a read fails at once: ready */
	if (sp_waiting) r &= ~SEL_WR;
	if ((ops & SEL_NOTIFY) && (want & ~r & SEL_WR)) sel_wait |= SEL_WR;
	break;
  default:
#if LATTRACE
	if (m_ptr->DEVICE == LAT_MINOR) break;
#endif
	if ((unsigned) m_ptr->DEVICE > LAST_MINOR) return(ENXIO);
  }
  return(r);
}


/*===========================================================================*
 *				sel_check				     *
 *===========================================================================*/
PRIVATE void sel_check()
{
/* In the task: what FS waits for has happened, tell it once (DEV_SELECTED,
 * DEVICE where a reply has REP_PROC_NR).  The pollers that still wait
 * register again. */
  if ((sel_wait & SEL_RD) && (u8_t) ev_head != sel_head) {
	sel_wait &= ~SEL_RD;
	reply(DEV_SELECTED, FS_PROC_NR, BTN_MINOR, SEL_RD);
  }
  if ((sel_wait & SEL_RFID) && rs_on != 0 && rs_done != rs_got) {
	sel_wait &= ~SEL_RFID;
	reply(DEV_SELECTED, FS_PROC_NR, RFID_MINOR, SEL_RD);
  }
  if ((sel_wait & SEL_GPIO) && gp_chg != 0) {
	sel_wait &= ~SEL_GPIO;
	reply(DEV_SELECTED, FS_PROC_NR, GPIO_MINOR, SEL_RD);
  }
  if ((sel_wait & SEL_WR) && !sp_waiting) {
	sel_wait &= ~SEL_WR;
	reply(DEV_SELECTED, FS_PROC_NR, SPK_MINOR, SEL_WR);
  }
}


/*===========================================================================*
 *				Sub-GHz (R8.1 part 1)			     *
 *===========================================================================*/
/* /dev/subghz, receive only: write a frequency in Hz (the stock bands) to
 * listen there, "0" to stop; a read gives one line,
 *	rssi=-92 freq=433919830		or	off freq=433919830
 * A read also samples the RSSI as fast as it can for SG_PEAK_MS (between
 * samples the other tasks run; user processes wait, so it is short) and
 * reports the peak: a remote's bursts are a few ms long, one sample would
 * mostly miss them.
 *	rssi=-92 peak=-41 freq=433919830
 * It keeps listening between commands (the shell opens and closes the
 * device for each); "0" puts it to sleep, and so does a minute without a
 * read (subghz_minute: ~15 mA in RX).  No transmit path. */
#define SG_ON		1
#define SG_READ		2
#define SG_PEAK_MS	30
#define SG_GAP_MS	100		/* silence that ends a raw frame */

PUBLIC void subghz_minute()
{
/* The clock task, once a minute (pm_minute): a radio left listening with
 * nobody reading goes back to sleep. */
  if (ir_rd && pu_input == 1) return;	/* a raw reader waits */
  if (rs_on) return;			/* #302: a stream is reading it */
  if (sg_state == SG_ON) {
	hal_subghz_off();
	sg_state = 0;
  } else sg_state &= SG_ON;
}

PRIVATE int subghz_write(user, count)
phys_bytes user;
int count;
{
  char t[12];
  u32_t hz = 0;
  int i;

  if (count > (int) sizeof(t)) return(EINVAL);
  phys_copy(user, vir2phys(t), (phys_bytes) count);
  for (i = 0; i < count && t[i] >= '0' && t[i] <= '9'; i++)
	hz = hz * 10 + (t[i] - '0');
  if (i == 0 || i > 10) return(EINVAL);
  /* The CC1101 and the ST25R3916 share SPI1 (#390): while the NFC chip is
   * up the receiver stays off, and nothing else of Sub-GHz works without
   * it. */
  if (hal_nfc_active()) return(hz == 0 ? count : EBUSY);
  if (hz == 0) {
	hal_subghz_off();
	sg_state = 0;
	return(count);
  }
  if (hal_subghz_rx(hz) < 0) return(EINVAL);
  sg_state = SG_ON | SG_READ;
  return(count);
}

PRIVATE int sg_put(line, n, v)		/* a signed number */
char *line;
int n, v;
{
  if (v < 0) {
	line[n++] = '-';
	v = -v;
  }
  return(adc_put(line, n, v));
}

PRIVATE int subghz_read(user, count)
phys_bytes user;
int count;
{
  char line[40];
  const char *k;
  u32_t hz;
  int rssi = HAL_SUBGHZ_OFF, n = 0, peak, r;
  u32_t t0;

  /* not listening: leave the chip alone (CS low wakes it from sleep and
   * nothing would put it back) */
  hz = 0;
  if (sg_state & SG_ON) rssi = hal_subghz_rssi(&hz);
  t0 = hal_cycles();
  sg_state |= SG_READ;
  if (rssi == HAL_SUBGHZ_OFF) {
	for (k = "off"; *k != 0; k++) line[n++] = *k;
  } else {
	peak = rssi;
	while (hal_cycles() - t0 < SG_PEAK_MS * 1000u * CYC_US) {
		task_yield();		/* the others first: no busy wait */
		if ((r = hal_subghz_rssi(&hz)) > peak && r != HAL_SUBGHZ_OFF)
			peak = r;
	}
	for (k = "rssi="; *k != 0; k++) line[n++] = *k;
	n = sg_put(line, n, rssi);
	for (k = " peak="; *k != 0; k++) line[n++] = *k;
	n = sg_put(line, n, peak);
  }
  for (k = " freq="; *k != 0; k++) line[n++] = *k;
  n = adc_put(line, n, (int) hz);
  line[n++] = '\n';
  if (count > n) count = n;
  phys_copy(vir2phys(line), user, (phys_bytes) count);
  return(count);
}


/*===========================================================================*
 *				Sub-GHz transmit (R8.2)			     *
 *===========================================================================*/
/* Every transmit (a frame on /dev/subghzraw, a packet on /dev/subghzpkt)
 * passes here first: the frequency is read back from the chip (not taken
 * from what was asked), it must lie in a band of the region set at boot,
 * and the band's duty cycle over the hour must allow the frame's air time.
 * The table is const (flash).  The region is an ISO 3166 country code
 * (spec section Q, issue #292), mapped to one of two band sets: "EU" (the
 * EU members, NO, GB, AL: the ERC/REC 70-03 Annex 1 rows they all have)
 * and "US" (US, CA), with the duty cycles of ETSI EN 300 220.  Any other
 * code is refused.  The flash record of RQ.2 replaces both tables (T32b).
 * RAM: the region (2 B) and the hour's air time (8 B). */
#define SG_HOUR_S	3600
PRIVATE const struct sg_band {
  char rg[2];
  u16_t duty_pm;		/* per mille of the hour; 1000: no limit */
  u32_t lo, hi;			/* Hz */
} sg_bands[] = {
  { "EU", 100,  433050000, 434790000 },		/* 10 % */
  { "EU",  10,  868000000, 868600000 },		/* 1 % */
  { "EU",   1,  868700000, 869200000 },		/* 0.1 % */
  { "EU", 100,  869400000, 869650000 },		/* 10 % */
  { "EU", 1000, 869700000, 870000000 },
  { "US", 500,  304100000, 321950000 },		/* stock: 50 % */
  { "US", 500,  433050000, 434790000 },
  { "US", 500,  915000000, 928000000 },
};
#define SG_NBANDS	(sizeof(sg_bands) / sizeof(sg_bands[0]))
PRIVATE const char sg_countries[][4] = {	/* code, band set */
  "EUEU", "PLEU", "ESEU", "FREU", "IEEU", "FIEU", "SEEU", "NOEU", "GBEU",
  "ALEU", "USUS", "CAUS",
  "ATEU", "BEEU", "BGEU", "HREU", "CYEU", "CZEU", "DKEU", "EEEU",
  "DEEU", "GREU", "HUEU", "ITEU", "LVEU", "LTEU", "LUEU", "MTEU",
  "NLEU", "PTEU", "ROEU", "SKEU", "SIEU", "BAEU", "MKEU",
};
#define SG_NCOUNTRIES	(sizeof(sg_countries) / sizeof(sg_countries[0]))

PRIVATE int sg_set(rg)
int rg;					/* SG_REGION('P','L') */
{
/* The band set of a country code, SG_REGION('E','U') or ('U','S'); 0 for
 * a code without a table. */
  unsigned i;

  for (i = 0; i < SG_NCOUNTRIES; i++)
	if (SG_REGION(sg_countries[i][0], sg_countries[i][1]) == rg)
		return(SG_REGION(sg_countries[i][2], sg_countries[i][3]));
  return(0);
}
PRIVATE u32_t sg_air_ms, sg_hour;	/* air time since sg_hour (s) */

PRIVATE int sg_tx_check(ms, hzp, limit)
u32_t ms;				/* the frame's air time */
u32_t *hzp;				/* out: the frequency */
u32_t *limit;				/* out: the band's ms per hour */
{
  unsigned i;
  u32_t hz, now = (u32_t) (get_uptime() / HZ);
  int set;

  if (!(sg_state & SG_ON)) return(EIO);	/* not tuned */
  /* Tuned, but the chip not in RX (between the frames of one
   * transmission it may still be calibrating back from TX): set it
   * again before saying "not tuned" (R8.1: read back) */
  if (hal_subghz_rssi(&hz) == HAL_SUBGHZ_OFF
	&& (hal_subghz_rx(hz) < 0 || hal_subghz_rssi(&hz) == HAL_SUBGHZ_OFF))
	return(EIO);
  if ((set = sg_set(sg_region)) == 0) return(EPERM);
  for (i = 0; i < SG_NBANDS; i++) {
	if (SG_REGION(sg_bands[i].rg[0], sg_bands[i].rg[1]) == set
			&& hz >= sg_bands[i].lo && hz <= sg_bands[i].hi) break;
  }
  if (i == SG_NBANDS) return(EPERM);
  if (now - sg_hour >= SG_HOUR_S) {		/* a new hour */
	sg_hour = now;
	sg_air_ms = 0;
  }
  *hzp = hz;
  *limit = (u32_t) sg_bands[i].duty_pm * SG_HOUR_S;
  if (sg_air_ms + ms > *limit) return(EAGAIN);
  return(OK);
}

PRIVATE int sg_raw_write(m_ptr, user, count)
message *m_ptr;
phys_bytes user;
int count;
{
/* One frame: durations in us, carrier first.  Checked a few words at a
 * time on the stack, then sent from the writer's memory. */
  u32_t d[16], us = 0, hz, limit;
  int i, j, k, n, r;

  if (count % 4 != 0 || count > 0x7FFC) return(EINVAL);
  n = count / 4;
  if (hal_subghz_fake_take(HAL_SG_FAKE_RAW)) {
	/* QEMU test hook: a received frame for the waiting reader */
	if (!ir_rd || pu_input != 1) return(EAGAIN);
	n = count > (int) ir_count ? ir_count : count;
	phys_copy(user, ir_buf, (phys_bytes) n);
	hal_pulse_stop();
	lock();
	pm_busy &= ~PM_PULSE;
	unlock();
	proc_addr(ir_proc)->p_physio = FALSE;
	ir_rd = FALSE;
	sg_rev = (u16_t) n + 1;		/* revived after this call's reply */
	return(count);
  }
  for (i = 0; i < n; i += k) {
	k = n - i < 16 ? n - i : 16;
	phys_copy(user + (phys_bytes) i * 4, vir2phys(d), (phys_bytes) k * 4);
	for (j = 0; j < k; j++) {
		if (d[j] == 0 || d[j] > SG_DURATION_MAX) return(EINVAL);
		us += d[j];
	}
  }
  if (ir_rd || tx_on) return(EBUSY);	/* one radio: a reader listens */
  if ((r = sg_tx_check((us + 999) / 1000, &hz, &limit)) != OK) return(r);
  if ((r = hal_subghz_tx(hz, (u32_t) user, (unsigned) n)) < 0)
	return(ENOTSUP);
  sg_air_ms += (us + 999) / 1000;
  if (r == 0) return(count);		/* sent before the return (QEMU) */
  /* The Flipper: the chip is in TX; the IR transmit engine (TIM2, its
   * ring, the writer suspended until the last duration) drives its data
   * pin, as for the RFID antenna (tx_rfid 2: the CC1101). */
  if (n % 2 == 0) n--;			/* a last space: silence anyway */
  if (as_proc != 0 || rs_on || rf_emu != 0 || n < 3) {	/* TIM2, DMA 5 */
	hal_subghz_tx_end();
	sg_air_ms -= (us + 999) / 1000;
	return(EBUSY);
  }
  /* By DMA from the writer's memory (pinned, the writer suspended until
   * the frame is out): the timing needs no task and no interrupt per
   * segment, so short pulses survive a busy system (#469). */
  tx_caller = m_ptr->m_source;
  tx_proc = m_ptr->PROC_NR;
  tx_count = count;
  tx_total = n;
  tx_fetch = n;				/* nothing for ir_fill */
  tx_h = tx_t = 0;
  tx_seg = 0;
  tx_done = tx_err = FALSE;
  tx_on = TRUE;
  tx_rfid = 2;
  hal_ir_target(2);
  proc_addr(tx_proc)->p_physio = TRUE;
  if (hal_subghz_tx_dma((u32_t) user, (unsigned) n) < 0) {
	proc_addr(tx_proc)->p_physio = FALSE;
	tx_on = FALSE;
	tx_rfid = FALSE;
	hal_ir_target(0);
	hal_subghz_tx_end();
	return(EIO);
  }
  return(SUSPEND);
}

PRIVATE int sg_pkt_rw(m_ptr, user, count)
message *m_ptr;
phys_bytes user;
int count;
{
/* /dev/subghzpkt: one packet.  The air time as stock chat's preset sends
 * it (GFSK 9.99 kBd; preamble, sync, length and CRC: 12 bytes more). */
  u8_t p[HAL_SUBGHZ_PKT];
  u32_t hz, limit, ms;
  int r;

  if (m_ptr->m_type == DEV_READ) {
	if (!(sg_state & SG_ON)) return(EIO);
	if (count > HAL_SUBGHZ_PKT) count = HAL_SUBGHZ_PKT;
	sg_state |= SG_READ;
	if ((r = hal_subghz_pkt_rx(p, (unsigned) count)) < 0) return(ENOTSUP);
	if (r == 0) return(EAGAIN);	/* none: poll again later */
	phys_copy(vir2phys(p), user, (phys_bytes) r);
	return(r);
  }
  if (count > HAL_SUBGHZ_PKT) return(EINVAL);
  phys_copy(user, vir2phys(p), (phys_bytes) count);
  if (hal_subghz_fake_take(HAL_SG_FAKE_PKT))	/* QEMU: a received one */
	return(hal_subghz_pkt_fake(p, (unsigned) count) < 0 ? EINVAL : count);
  ms = ((u32_t) count + 12) * 8 * 1000 / 9990 + 1;
  if ((r = sg_tx_check(ms, &hz, &limit)) != OK) return(r);
  if ((r = hal_subghz_pkt_tx(hz, p, (unsigned) count)) < 0)
	return(r == -2 ? EAGAIN : ENOTSUP);	/* -2: the last one still out */
  sg_air_ms += ms;
  return(count);
}

PRIVATE int sg_ioctl(m_ptr)
message *m_ptr;
{
/* <minix/subghz.h>: the region, the hour's air time, the QEMU hooks. */
  phys_bytes user;
  struct sg_air a;
  u32_t hz, limit, st;
  int v, size, r;

  if (m_ptr->TTY_REQUEST == SGIOCSTREAM) {	/* #302: gapless /dev/subghzraw */
	if (m_ptr->DEVICE != SGRAW_MINOR) return(ENOTTY);
	if (!(sg_state & SG_ON)) return(EIO);	/* tune with /dev/subghz first */
	sg_state |= SG_READ;
	return(rs_start(m_ptr, 1));
  }
  switch (m_ptr->TTY_REQUEST) {
  case SGIOCREGION: case SGIOCGREGION: case SGIOCREGNEW:
  case SGIOCFAKE: size = sizeof(int); break;
  case SGIOCLINE: size = sizeof(long); break;
  case SGIOCAIR: size = sizeof(a); break;
  default: return(ENOTTY);
  }
  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, (vir_bytes) size);
  if (user == 0) return(EFAULT);
  switch (m_ptr->TTY_REQUEST) {
  case SGIOCREGION:
	phys_copy(user, vir2phys(&v), (phys_bytes) size);
	if (sg_set(v) == 0) return(EINVAL);	/* no table for it */
	if (sg_region != 0 && sg_region != (u16_t) v) return(EPERM);
	sg_region = (u16_t) v;		/* once: until the next boot */
	return(OK);
  case SGIOCREGNEW:			/* #670: the superuser travels */
	phys_copy(user, vir2phys(&v), (phys_bytes) size);
	if (sg_set(v) == 0) return(EINVAL);
	if (tx_on && tx_rfid == 2) return(EBUSY);	/* a frame on air */
	sg_region = (u16_t) v;		/* sg_air_ms kept: stricter */
	return(OK);
  case SGIOCGREGION:
	v = sg_region;
	break;
  case SGIOCAIR:
	r = sg_tx_check(0, &hz, &limit);
	if (r != OK && r != EAGAIN) return(r);
	a.used_ms = sg_air_ms;
	a.limit_ms = limit;
	phys_copy(vir2phys(&a), user, (phys_bytes) size);
	return(OK);
  case SGIOCFAKE:
	phys_copy(user, vir2phys(&v), (phys_bytes) size);
	if (v != HAL_SG_FAKE_RAW && v != HAL_SG_FAKE_PKT) return(EINVAL);
	if ((m_ptr->DEVICE == SGRAW_MINOR) != (v == HAL_SG_FAKE_RAW))
		return(EINVAL);		/* the file it is for */
	if (hal_subghz_fake(v) < 0) return(ENOTTY);
	return(OK);
  case SGIOCLINE: {
	long h;

	if (hal_subghz_line(&st) < 0) return(ENOTTY);
	h = (long) st;
	phys_copy(vir2phys(&h), user, (phys_bytes) size);
	return(OK);
  }
  }
  phys_copy(vir2phys(&v), user, (phys_bytes) size);
  return(OK);
}


/*===========================================================================*
 *				ADC stream (R6.4 part 2)		     *
 *===========================================================================*/
/* /dev/adcs: write "PIN RATE" (header pin number as gpio(1) counts them,
 * 0..7, left analog; 100..100000 Hz), then a read of n bytes gets n/2
 * 12-bit samples, by DMA straight into the reader's buffer (R4b.5: the
 * process is pinned meanwhile, p_physio, and a signal stops the DMA
 * before its memory can go).  The ms timer looks whether it is done; no
 * interrupt.  TIM2 is shared with the IR pulse engine: one or the other. */

PRIVATE int adcs_config(user, count)
phys_bytes user;
int count;
{
  char t[16];
  u32_t pin = 0, rate = 0;
  int i = 0;

  if (count >= (int) sizeof(t)) return(EINVAL);
  phys_copy(user, vir2phys(t), (phys_bytes) count);
  t[count] = 0;
  while (t[i] >= '0' && t[i] <= '9') pin = pin * 10 + (t[i++] - '0');
  if (t[i++] != ' ') return(EINVAL);
  while (t[i] >= '0' && t[i] <= '9') rate = rate * 10 + (t[i++] - '0');
  if (pin >= HAL_GPIO_PINS || rate < 100 || rate > 100000) return(EINVAL);
  as_cfg = rate << 4 | pin;
  return(count);
}

PRIVATE int adcs_read(m_ptr, user, count)
message *m_ptr;
phys_bytes user;
int count;
{
  unsigned ms;

  if (as_cfg == 0 || count < 2 || count > 8192 || (count & 1)) return(EINVAL);
  if (as_proc != 0 || tx_on || ir_rd || rs_on) return(EBUSY);	/* TIM2 */
  if (hal_adc_stream(as_cfg & 15, as_cfg >> 4, user, (unsigned) count / 2)
							< 0) return(EIO);
  proc_addr(m_ptr->PROC_NR)->p_physio = TRUE;	/* no shadow swap now */
  as_proc = m_ptr->PROC_NR + 1;
  as_caller = m_ptr->m_source;
  as_count = count;
  as_done = FALSE;
  ms = (unsigned) ((u32_t) count / 2 * 1000 / (as_cfg >> 4)) + 2;
  lock();
  pm_busy |= PM_ADC;			/* TIM2, ADC and DMA need the clocks */
  mt_arm(MT_ADC, ms > 999 ? 999 : ms);
  unlock();
  return(SUSPEND);
}

PUBLIC void flipdev_adc_poll()
{
/* The ms timer (interrupt): the stream's DMA is done, or look again. */
  if (as_proc == 0) return;
  if (hal_adc_stream_left() == 0) {
	as_done = TRUE;
	interrupt(PRINTER);
  } else mt_arm(MT_ADC, 10);
}

PRIVATE void adcs_end(ok)
int ok;			/* done (reply), else cancelled */
{
  int proc = as_proc - 1;

  hal_adc_stream_stop();		/* the DMA first, then the memory */
  lock();
  mt_arm(MT_ADC, 0);
  pm_busy &= ~PM_ADC;
  unlock();
  proc_addr(proc)->p_physio = FALSE;
  as_proc = 0;
  if (ok) reply(REVIVE, as_caller, proc, as_count);
}


/*===========================================================================*
 *				adc_read				     *
 *===========================================================================*/
/* /dev/adc (R6.4, part 1): one line with the header pins' voltages in mV,
 *	pa7=1650 pa6=- pa4=- pc3=- pc1=- pc0=> ref=2500
 * "-": the pin is not left analog ("gpio N off", the default), so it is
 * not measured; ">": above the reference (VREF+, 2.5 V from the internal
 * buffer: the range is 0-2.5 V).  PB3 and PB2 have no ADC input.  ~0.5 ms, on demand. */
PRIVATE const char adc_names[HAL_GPIO_PINS][4] =
	{ "pa7", "pa6", "pa4", "", "", "pc3", "pc1", "pc0" };

PRIVATE int adc_put(line, n, v)
char *line;
int n, v;
{
  char d[10];			/* an int's digits (review H8) */
  int j = 0;

  if (v == HAL_ADC_OVER) { line[n++] = '>'; return(n); }
  if (v < 0) { line[n++] = '-'; return(n); }
  do d[j++] = '0' + v % 10; while ((v /= 10) != 0);
  while (j > 0) line[n++] = d[--j];
  return(n);
}

PRIVATE int adc_read(user, count)
phys_bytes user;
int count;
{
  char line[110];
  int mv[HAL_GPIO_PINS], vdda, i, n = 0;
  const char *k;

  if ((vdda = hal_adc_mv(mv)) < 0) return(ENXIO);
  for (i = 0; i < HAL_GPIO_PINS; i++) {
	if (adc_names[i][0] == 0) continue;
	for (k = adc_names[i]; *k != 0; k++) line[n++] = *k;
	line[n++] = '=';
	n = adc_put(line, n, mv[i]);
	line[n++] = ' ';
  }
  for (k = "ref="; *k != 0; k++) line[n++] = *k;
  n = adc_put(line, n, vdda);
  line[n++] = '\n';
  if (count > n) count = n;
  phys_copy(vir2phys(line), user, (phys_bytes) count);
  return(count);
}


/*===========================================================================*
 *				iButton (R6.7)				     *
 *===========================================================================*/
/* 1-Wire master, standard speed.  Interrupts are masked (BASEPRI, lock)
 * only around the timed part of a slot, at most 70 us; between slots the
 * line idles high and anything may run (1-Wire has no upper bound there).
 * The 480 us reset pulse runs unmasked: longer is fine. */
PRIVATE int ow_reset()
{
  int present;

  hal_ow_line(1);
  hal_ow_delay(480);
  lock();
  hal_ow_line(0);
  hal_ow_delay(70);
  present = !hal_ow_read();
  unlock();
  hal_ow_delay(410);
  return(present);
}

PRIVATE int ow_bit(b)
int b;
{
  int r = 0;

  lock();
  hal_ow_line(1);
  hal_ow_delay(b ? 6 : 60);
  hal_ow_line(0);
  if (b) {				/* a 1, or a read slot */
	hal_ow_delay(9);
	r = hal_ow_read();
	hal_ow_delay(55);
  } else {
	hal_ow_delay(10);
  }
  unlock();
  return(r);
}

PRIVATE int ow_read_rom(user)
phys_bytes user;
{
/* Reset, READ ROM (0x33), 8 bytes: family, serial, CRC8 (Dallas). */
  u8_t rom[8], crc = 0;
  int i, j;

  if (!ow_reset()) return(ENODEV);		/* no key on the contacts */
  for (i = 0; i < 8; i++) (void) ow_bit(0x33 >> i & 1);
  for (i = 0; i < 8; i++) {
	rom[i] = 0;
	for (j = 0; j < 8; j++) rom[i] |= (u8_t) (ow_bit(1) << j);
  }
  for (i = 0; i < 7; i++) {
	crc ^= rom[i];
	for (j = 0; j < 8; j++) crc = (crc & 1) ? (crc >> 1) ^ 0x8C : crc >> 1;
  }
  if (crc != rom[7] || rom[0] == 0) return(EIO);	/* a bad touch */
  phys_copy(vir2phys(rom), user, (phys_bytes) 8);
  return(8);
}


/*===========================================================================*
 *				ib_emu					     *
 *===========================================================================*/
PRIVATE int ib_emu(m_ptr)
message *m_ptr;
{
/* IBIOCEMU (R6.7 part 3): be the Dallas key q.rom for a reader on the
 * contact (on 1), or stop (on 0); the caller's close stops it too.  Asked
 * again while on: a new ROM takes over, and q.served says how many times
 * a reader got the whole ROM.  Stop2 waits meanwhile: waking from it
 * takes longer than a 1-Wire slot. */
  struct ib_emu q;
  phys_bytes user;
  int i;

  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(q));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&q), (phys_bytes) sizeof(q));
  if (ie.st != IE_OFF && ie.proc != m_ptr->PROC_NR + 1) return(EBUSY);
  if (ie.st == IE_PLAY) return(EBUSY);	/* our own Cyfral/Metakom key */
  if (!q.on) {
	if (ie.st != IE_OFF) ib_stop();
  } else {
	lock();				/* the edges read rom[] */
	for (i = 0; i < 8; i++) ie.rom[i] = q.rom[i];
	if (ie.st == IE_OFF) {
		ie.st = IE_IDLE;
		ie.low = ie.served = 0;
		ie.proc = m_ptr->PROC_NR + 1;
		pm_busy |= PM_IBUTTON;
		hal_ib_emu(1);
	}
	unlock();
  }
  q.served = ie.served;
  phys_copy(vir2phys(&q), user, (phys_bytes) sizeof(q));
  return(OK);
}

PRIVATE void ib_stop()
{
  lock();
  if (ie.st == IE_PLAY) {		/* R6.7 part 3b: a pulse list */
	(void) hal_ib_play(0, 0, 0);
	proc_addr(ie.proc - 1)->p_physio = FALSE;	/* unpinned */
  } else {
	hal_ib_emu(0);
  }
  ie.st = IE_OFF;
  ie.proc = 0;
  pm_busy &= ~PM_IBUTTON;
  unlock();
  hal_ow_line(0);			/* the contact released */
}


/*===========================================================================*
 *				ib_edge					     *
 *===========================================================================*/
PRIVATE void ib_edge()
{
/* An edge on the contact while a key is emulated (interrupt, from
 * btn_int): ie_step() decides, this drives the line.  The only waits are
 * the 1-Wire times themselves (devguide 3.5: bounded microsecond timing):
 * a 0 bit held until 30 us after the reader's fall, the presence pulse
 * 20 + 120 us.  The edges of our own presence pulse are forgotten; the
 * end of a held 0 is the slot's rising edge and is taken as such. */
  int low = !hal_ow_read(), t;
  unsigned us = 0;

  if (low) ie.fall = hal_ow_now();
  else us = (u16_t) (hal_ow_now() - ie.fall);
  switch (ie_step(&ie, !low, us)) {
  case IE_HOLD0:
	hal_ow_line(1);
	t = IE_HOLD_US - (int) (u16_t) (hal_ow_now() - ie.fall);
	if (t > 0) hal_ow_delay((unsigned) t);
	hal_ow_line(0);
	break;
  case IE_PRESENCE:
	hal_ow_delay(IE_PRES_WAIT_US);
	hal_ow_line(1);
	hal_ow_delay(IE_PRES_US);
	hal_ow_line(0);
	hal_ow_delay(2);		/* the pull-up's rise */
	hal_ib_clear();
	break;
  }
}


/*===========================================================================*
 *				ib_play					     *
 *===========================================================================*/
PRIVATE int ib_play(m_ptr)
message *m_ptr;
{
/* IBIOCPLAY (R6.7 part 3b): be a Cyfral or Metakom key, the pulse list
 * that ikey built (src/lib/ibkey) played round and round by the HAL from
 * the caller's memory, pinned meanwhile (p_physio, as RFIDIOCEMU).  Its
 * state is ie's (st IE_PLAY, proc, served): 0 B more.  The list is checked
 * a few words at a time on the stack.  Asked again by the player: a new
 * list takes over. */
  struct ib_play q;
  phys_bytes user, dur;
  u16_t w[16];
  unsigned i, j, k;

  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(q));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&q), (phys_bytes) sizeof(q));
  if (ie.st != IE_OFF && (ie.st != IE_PLAY
		|| ie.proc != m_ptr->PROC_NR + 1)) return(EBUSY);
  if (q.n == 0) {
	if (ie.st == IE_PLAY) ib_stop();
  } else {
	if (q.n % 2 != 0 || q.n > IB_MAXPLAY) return(EINVAL);
	dur = numap(m_ptr->PROC_NR, (vir_bytes) q.dur, (vir_bytes) q.n * 2);
	if (dur == 0) return(EFAULT);
	for (i = 0; i < q.n; i += k) {
		k = q.n - i < 16 ? q.n - i : 16;
		phys_copy(dur + (phys_bytes) i * 2, vir2phys(w), (phys_bytes) k * 2);
		for (j = 0; j < k; j++) if (w[j] == 0) return(EINVAL);
	}
	if (ie.st == IE_OFF && hal_ib_play_irq() >= 0	/* the Flipper: TIM1 */
	    && (ir_rd || tx_on || rs_on || rf_held || rf_emu != 0
				|| (sg_state & SG_ON))) return(EBUSY);
	lock();
	if (hal_ib_play((u32_t) dur, q.n, q.level != 0) < 0) {
		unlock();
		return(ENXIO);			/* not on this board yet */
	}
	if (ie.st == IE_OFF) {
		ie.st = IE_PLAY;
		ie.served = 0;
		ie.proc = m_ptr->PROC_NR + 1;
		proc_addr(m_ptr->PROC_NR)->p_physio = TRUE;	/* pinned */
		pm_busy |= PM_IBUTTON;
	}
	unlock();
  }
  q.served = ie.served;
  phys_copy(vir2phys(&q), user, (phys_bytes) sizeof(q));
  return(OK);
}


/*===========================================================================*
 *				ib_capt					     *
 *===========================================================================*/
PRIVATE int ib_capt(m_ptr)
message *m_ptr;
{
/* IBIOCCAPT (R6.7 part 3b): the contact's levels as durations, straight
 * into the caller's buffer; ikey decodes them (src/lib/ibkey).  QEMU's
 * HAL returns at once (the loopback of a list being played).  The
 * Flipper's capture is the device side's (ENXIO until then); a capture
 * there that takes its `ms` must not hold this task that long (spec rule
 * 0.8: a key press goes through it), so it gets the same SUSPEND and
 * revive as /dev/rfid's read. */
  struct ib_capt q;
  phys_bytes user, dur;
  int r, level = 1;

  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(q));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&q), (phys_bytes) sizeof(q));
  if (q.n < 16 || q.n > IB_MAXCAPT || q.ms < 1 || q.ms > 1000)
	return(EINVAL);
  if (ie.st != IE_OFF && ie.st != IE_PLAY) return(EBUSY);
  dur = numap(m_ptr->PROC_NR, (vir_bytes) q.dur, (vir_bytes) q.n * 2);
  if (dur == 0) return(EFAULT);
  if (hal_ib_capt_arm(0, 0) > 0) {
	/* The Flipper (issue #490): the comparator's edges are timestamped
	 * by DMA into the caller's buffer, a window of q.ms ms on the ms
	 * timer, as /dev/rfid reads; the caller waits (SUSPEND) and is
	 * revived by ir_rx_end, which makes durations of the timestamps. */
	if (ie.st != IE_OFF) return(EBUSY);
	if (ir_rd || tx_on || rs_on || rf_held || rf_emu != 0 || as_proc != 0
				|| (sg_state & SG_ON)) return(EBUSY);
	ir_caller = m_ptr->m_source;
	ir_proc = m_ptr->PROC_NR;
	ir_buf = dur;
	ir_count = (int) (q.n / 2) * 4;		/* timestamps fill the room */
	ir_started = ir_done = FALSE;
	ir_paused &= ~IR_PAUSED;
	pu_input = 3;
	rf_polls = 0;
	rf_settle = 0;
	ib_q = user;
	ib_pl = (u8_t) ((q.ms + RF_POLL_MS - 1) / RF_POLL_MS);
	proc_addr(ir_proc)->p_physio = TRUE;	/* R4b.5: DMA into it */
	ir_rd = TRUE;
	if ((r = hal_ib_capt_arm(ir_buf, (unsigned) ir_count / 4)) < 0) {
		ir_rd = FALSE;
		proc_addr(ir_proc)->p_physio = FALSE;
		return(ENXIO);
	}
	ib_lv = (u8_t) r;
	lock();
	pm_busy |= PM_PULSE;
	mt_arm(MT_PULSE, RF_POLL_MS);
	unlock();
	return(SUSPEND);
  }
  r = hal_ib_capt((u32_t) dur, q.n, q.ms, &level);
  if (r < 0) return(ENXIO);			/* not on this board yet */
  if (r == 0) return(ENODEV);			/* the line did not move */
  if (ie.st == IE_PLAY) ie.served++;		/* QEMU: our player was read */
  q.got = (unsigned) r;
  q.level = level;
  phys_copy(vir2phys(&q), user, (phys_bytes) sizeof(q));
  return(OK);
}


/*===========================================================================*
 *				ow_run					     *
 *===========================================================================*/
PRIVATE int ow_run(m_ptr)
message *m_ptr;
{
/* IBIOCRUN (R6.7 part 2): 1-Wire master steps for a program (an RW1990
 * blank written by ikey).  The struct is on the task's stack (no static
 * RAM); each bit slot masks interrupts as ow_bit does; pauses are the
 * caller's.  At most IB_MAXOP steps a call (a few ms). */
  struct ib_run q;
  phys_bytes user;
  int i, j, v;

  if (m_ptr->TTY_REQUEST == IBIOCEMU) return(ib_emu(m_ptr));
  if (m_ptr->TTY_REQUEST == IBIOCPLAY) return(ib_play(m_ptr));
  if (m_ptr->TTY_REQUEST == IBIOCCAPT) return(ib_capt(m_ptr));
  if (m_ptr->TTY_REQUEST != IBIOCRUN) return(ENOTTY);
  if (ie.st != IE_OFF) return(EBUSY);	/* the contact is a key now */
  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(q));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&q), (phys_bytes) sizeof(q));
  if (q.nop > IB_MAXOP) return(EINVAL);
  q.nout = 0;
  for (i = 0; i < q.nop; i++) {
	switch (q.op[i]) {
	case IB_ALONE:
		if (ib_opens > 1 || rf_emu != 0 || rf_held || rs_on || tx_on
				|| (ir_rd && pu_input >= 2)) return(EBUSY);
		break;
	case IB_W0:
	case IB_W1:
		(void) ow_bit(q.op[i]);
		break;
	case IB_RESET:
		if (q.nout >= IB_MAXOUT) return(EINVAL);
		q.out[q.nout++] = ow_reset();
		break;
	case IB_WBYTE:
		if (++i >= q.nop) return(EINVAL);
		for (j = 0; j < 8; j++) (void) ow_bit(q.op[i] >> j & 1);
		break;
	case IB_RBYTE:
		if (q.nout >= IB_MAXOUT) return(EINVAL);
		for (v = j = 0; j < 8; j++) v |= ow_bit(1) << j;
		q.out[q.nout++] = (unsigned char) v;
		break;
	default:
		return(EINVAL);
	}
  }
  phys_copy(vir2phys(&q), user, (phys_bytes) sizeof(q));
  return(OK);
}


/*===========================================================================*
 *				power_read				     *
 *===========================================================================*/
/* /dev/power (T15a): the BQ27220's standard values as one text line,
 *	soc=87 mv=3912 ma=-6 avg=-5 sby=-5 temp=243 flags=0x0181 usb=0 chg=0 vbus=0
 * read now, on the task stack (no static RAM): % of charge, mV, mA (signed,
 * < 0 discharging), the gauge's average and standby current, 0.1 C, the
 * raw BatteryStatus, and whether a USB host is there (the bus not
 * suspended; the gauge's DSG flag says nothing below its discharge
 * threshold, tens of mA); then the charger's state (T14c): chg 0 not
 * charging, 1 pre-charge, 2 fast, 3 done; vbus its VBUS_STAT (0 none, 1
 * USB host, ...).  The gauge is never written.  More fields come at the
 * end. */
PRIVATE const u8_t pw_cmd[7] = {
  HAL_GAUGE_SOC, HAL_GAUGE_VOLT, HAL_GAUGE_CURRENT, HAL_GAUGE_AVG,
  HAL_GAUGE_STANDBY, HAL_GAUGE_TEMP, HAL_GAUGE_STATUS
};
PRIVATE const char pw_key[] = "soc=\0 mv=\0 ma=\0 avg=\0 sby=\0 temp=\0 flags=0x";

PRIVATE int power_read(user, count)
phys_bytes user;
int count;
{
  char line[232], d[10];
  const char *k = pw_key;
  u32_t c2[4];
  unsigned long u;
  int i, j, n = 0, v, r6, r4, r3;

  for (i = 0; i < 7; i++) {
	if ((v = hal_gauge_read(pw_cmd[i])) < 0)
		return(v == -2 ? ENXIO : EIO);
	while (*k != 0) line[n++] = *k++;
	k++;
	if (i == 6) {				/* flags, 4 hex digits */
		for (j = 12; j >= 0; j -= 4)
			line[n++] = "0123456789abcdef"[v >> j & 15];
		continue;
	}
	if (i >= 2 && i <= 4) v = (short) v;	/* currents: signed */
	if (i == 5) v -= 2731;			/* 0.1 K -> 0.1 C */
	if (v < 0) { line[n++] = '-'; v = -v; }
	j = 0;
	do d[j++] = '0' + v % 10; while ((v /= 10) != 0);
	while (j > 0) line[n++] = d[--j];
  }
  for (k = " usb=0"; *k != 0; k++) line[n++] = *k;
  if (hal_usb_awake()) line[n - 1] = '1';
  if ((v = hal_charger_read(HAL_CHG_STATUS)) < 0) return(EIO);
  for (k = " chg=0 vbus=0"; *k != 0; k++) line[n++] = *k;
  line[n - 8] += v >> 3 & 3;		/* CHRG_STAT */
  line[n - 1] += v >> 5 & 7;		/* VBUS_STAT */
  /* R6.1: what the charger is set to (end-of-charge mV, charge mA, 5 V) */
  if ((r6 = hal_charger_read(0x06)) < 0 || (r4 = hal_charger_read(0x04)) < 0
			|| (r3 = hal_charger_read(0x03)) < 0) return(EIO);
  for (i = 0; i < 2; i++) {
	for (k = i == 0 ? " vreg=" : " ichg="; *k != 0; k++) line[n++] = *k;
	v = i == 0 ? 3840 + (r6 >> 2) * 16 : (r4 & 0x7F) * 64;
	j = 0;
	do d[j++] = '0' + v % 10; while ((v /= 10) != 0);
	while (j > 0) line[n++] = d[--j];
  }
  for (k = " otg=0"; *k != 0; k++) line[n++] = *k;
  if (r3 & 0x20) line[n - 1] = '1';
  /* R6.8: seconds up and in Stop2 since boot, and the wake-ups from it
   * (a button; anything else): energy runs need no trace build */
  for (i = 0; i < 4; i++) {
	for (k = i == 0 ? " up=" : i == 1 ? " stop2=" : i == 2 ? " wbtn="
						: " wother="; *k != 0; k++)
		line[n++] = *k;
	u = i == 0 ? (unsigned long) get_uptime() / HZ
	  : i == 1 ? pm_stat_secs(&pm_stat)
	  : i == 2 ? pm_stat.btn : pm_stat.other;
	j = 0;
	do d[j++] = '0' + u % 10; while ((u /= 10) != 0);
	while (j > 0) line[n++] = d[--j];
  }
  /* R2b.10: once CPU2 was started, what it reports: cpu2=wait, or the FUS
   * and stack versions (major.minor.sub), the stack type and the ready
   * event's status (0 the stack runs, 1 FUS) */
  if ((v = hal_cpu2_info(c2)) >= 0) {
	if (v == 2) {			/* CPU2 hard-faulted: pc lr sp */
		for (k = " cpu2=fault"; *k != 0; k++) line[n++] = *k;
		for (i = 0; i < 3; i++) {
			line[n++] = i == 0 ? ':' : ',';
			for (j = 28; j >= 0; j -= 4)
				line[n++] = "0123456789abcdef"[c2[i] >> j & 15];
		}
		v = -1;
	}
	if (v >= 0) for (k = v == 0 ? " cpu2=wait" : " cpu2=fus"; *k != 0; k++)
		line[n++] = *k;
	for (i = 0; v == 1 && i < 4; i++) {
		if (i == 1) for (k = ",stack"; *k != 0; k++) line[n++] = *k;
		if (i == 2) for (k = ",type"; *k != 0; k++) line[n++] = *k;
		if (i == 3) for (k = ",status"; *k != 0; k++) line[n++] = *k;
		for (j = i < 2 ? 24 : 0; j >= (i < 2 ? 8 : 0); j -= 8) {
			u = i < 2 ? c2[i] >> j & 0xFF : i == 2 ? c2[2] & 0xFF
								: c2[3];
			r6 = 0;
			do d[r6++] = '0' + u % 10; while ((u /= 10) != 0);
			while (r6 > 0) line[n++] = d[--r6];
			if (i < 2 && j > 8) line[n++] = '.';
		}
	}
	if (v == 1) {			/* the mailbox flags: ipcc=C2C1 (hex) */
		u = hal_cpu2_ipcc();
		for (k = " ipcc="; *k != 0; k++) line[n++] = *k;
		for (j = 20; j >= 0; j -= 4)	/* HSEM held, C2's flags, C1's */
			line[n++] = "0123456789abcdef"[u >> j & 15];
	}
	/* the last system command CPU2 answered: shci=OPCODE:STATUS (hex) */
	if (v == 1 && (i = hal_cpu2_last(c2)) >= 0) {
		for (k = " shci="; *k != 0; k++) line[n++] = *k;
		for (j = 12; j >= 0; j -= 4)
			line[n++] = "0123456789abcdef"[c2[0] >> j & 15];
		line[n++] = ':';
		line[n++] = "0123456789abcdef"[i >> 4 & 15];
		line[n++] = "0123456789abcdef"[i & 15];
		if (c2[1] < 0x100) {		/* e.g. FUS_GetState's error */
			line[n++] = '.';
			line[n++] = "0123456789abcdef"[c2[1] >> 4 & 15];
			line[n++] = "0123456789abcdef"[c2[1] & 15];
		}
	} else if (v == 1) {		/* not an answer: its bytes 8..15 */
		for (k = " raw="; *k != 0; k++) line[n++] = *k;
		for (i = 2; i < 4; i++)
			for (j = 0; j < 32; j += 8) {
				line[n++] = "0123456789abcdef"[c2[i] >> (j + 4) & 15];
				line[n++] = "0123456789abcdef"[c2[i] >> j & 15];
			}
	}
  }
  {	/* the watchdog breadcrumb before this start: wd=STEP (hex) */
	unsigned long c = hal_crumb_last();

	if (c != 0 && n < (int) sizeof(line) - 12) {
		for (k = " wd="; *k != 0; k++) line[n++] = *k;
		for (j = 28; j >= 0; j -= 4)
			line[n++] = "0123456789abcdef"[c >> j & 15];
	}
  }
  line[n++] = '\n';
  if (count > n) count = n;
  phys_copy(vir2phys(line), user, (phys_bytes) count);
  return(count);
}


/*===========================================================================*
 *				power_write				     *
 *===========================================================================*/
/* R6.1: a command line written to /dev/power (writable by root only):
 *	profile full|care	end of charge 4.208 V / 4.0 V (kept)
 *	gentle on|off		charge current 1 A / the stock 2 A (kept)
 *	otg on|off		5 V on the GPIO header
 *	cpu2			start the radio CPU as far as its ready
 *				event (R2b.10); a read shows its versions
 * Text rather than ioctl: FS checks the write permission, the kernel does
 * not know the caller's uid. */
PRIVATE const char *const pw_cmds[] = {
  "profile full", "profile care", "gentle off", "gentle on", "otg off", "otg on"
};

PRIVATE int power_write(user, count)
phys_bytes user;
int count;
{
  char cmd[16];
  int n = count, i;

  if (n > (int) sizeof(cmd) - 1) return(EINVAL);
  phys_copy(user, vir2phys(cmd), (phys_bytes) n);
  while (n > 0 && (cmd[n - 1] == '\n' || cmd[n - 1] == ' ')) n--;
  cmd[n] = 0;
  for (i = 0; i < 6; i++) {
	if (strcmp(cmd, pw_cmds[i]) != 0) continue;
	if (hal_charger_set(HAL_CHG_CARE + i / 2, i & 1) < 0) return(EIO);
	return(count);
  }
  if (strcmp(cmd, "cpu2") == 0)		/* R2b.10: start it, see read */
	return(hal_cpu2_start() < 0 ? ENXIO : count);
  if (strcmp(cmd, "c2sem7") == 0) {	/* R15.1: the first system command,
					 * SHCI_C2_SetFlashActivityControl:
					 * CPU2 honours HSEM 7 around its
					 * radio activity (c2_flash_begin) */
	u8_t one = 1, st = 0xFF;

	i = hal_cpu2_shci(0xFC73, &one, 1, &st, 1);
	return(i == -1 ? ENXIO : i < 1 || st != 0 ? EIO : count);
  }
  /* T30b: ST's firmware upgrade services (FUS), AN5185.  Root only (the
   * device file).  "fus?" FUS_GetState: asked twice of a running stack it
   * makes CPU2 reset the MCU into FUS; in FUS its answer is the state
   * (00 idle, 10-3f busy, ff error) and an error code.  "fusws" starts
   * the stack again (a reset), "fusdel" deletes the installed stack,
   * "fusup ADDR" installs the image written at ADDR (hex): those three
   * only while CPU2 says it runs FUS.  Read the answer in shci=. */
  if (strcmp(cmd, "c2clk0") == 0 || strcmp(cmd, "c2clk1") == 0) {
	hal_cpu2_clk48(cmd[5] == '1');	/* HSEM 5: let CPU2 have the 48 MHz
					 * clock (0), or hold it for USB (1) */
	return(count);
  }
  if (strncmp(cmd, "fus", 3) == 0) {
	u32_t c2[4], op = 0, a = 0;
	u8_t par[4], rsp[2];
	int np = 0;

	if (strcmp(cmd, "fus?") == 0) op = 0xFC52;
	else if (strcmp(cmd, "fusws") == 0) op = 0xFC5A;
	else if (strcmp(cmd, "fusdel") == 0) op = 0xFC55;
	else if (strcmp(cmd, "fusup") == 0) op = 0xFC54;	/* FUS finds it */
	else if (strncmp(cmd, "fusup ", 6) == 0 && cmd[6] != 0) {
		for (i = 6; cmd[i] != 0; i++) {
			int d = cmd[i] >= '0' && cmd[i] <= '9' ? cmd[i] - '0'
			      : cmd[i] >= 'a' && cmd[i] <= 'f' ? cmd[i] - 'a' + 10
			      : cmd[i] >= 'A' && cmd[i] <= 'F' ? cmd[i] - 'A' + 10
			      : -1;
			if (d < 0 || i > 13) return(EINVAL);
			a = a << 4 | (u32_t) d;
		}
		if (a < 0x08048000UL || a >= 0x08100000UL || a % 4096 != 0)
			return(EINVAL);
		par[0] = (u8_t) a; par[1] = (u8_t) (a >> 8);
		par[2] = (u8_t) (a >> 16); par[3] = (u8_t) (a >> 24);
		np = 4;
		op = 0xFC54;
	} else return(EINVAL);
	if (hal_cpu2_info(c2) != 1) return(ENXIO);
	if (op != 0xFC52 && c2[3] != 1) return(EPERM);	/* not in FUS */
	i = hal_cpu2_shci(op, par, np, rsp, 2);
	return(i < 0 ? EIO : count);
  }
  return(EINVAL);
}


/*===========================================================================*
 *				do_rw					     *
 *===========================================================================*/
PRIVATE int do_rw(m_ptr)
message *m_ptr;
{
  phys_bytes user;
  int count = m_ptr->COUNT, r;
  u8_t buf[4];

  if (count <= 0) return(EINVAL);
  user = m_ptr->m_type == DEV_WRITE	/* a source may be constant */
	? numap_src(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, count)
	: numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, count);
  if (user == 0) return(EFAULT);
  if (IS_HID(m_ptr->DEVICE)) return(hid_rw(m_ptr, user, count));
  if (m_ptr->DEVICE == LINE_MINOR) return(line_rw(m_ptr, user, count));

  switch (m_ptr->DEVICE) {
#if LATTRACE
  case LAT_MINOR:			/* the latency trace (arm/lat.c) */
	if (m_ptr->m_type == DEV_READ) return(lat_read(user, count));
	lat_clear();
	return(count);
#endif

  case SPI_MINOR:
  case SPIPROG_MINOR:
	return(spi_rw(m_ptr, user, count));

  case LCD_MINOR:
	if (count > FB_SIZE) count = FB_SIZE;
	/* R4b.8: a frame from behind the foreground app is dropped */
	if (m_ptr->m_type == DEV_WRITE && fg_other(m_ptr->PROC_NR))
		return(count);
	if (m_ptr->m_type == DEV_READ) {
		if (lc_on) return(0);	/* console text is not for apps */
		phys_copy(vir2phys(fbuf), user, (phys_bytes) count);
	} else if (count == 1) {
		phys_copy(user, vir2phys(buf), (phys_bytes) 1);
		if (buf[0] != 'C') return(EINVAL);
		hal_lcd_wait();
		memset(fbuf, 0, sizeof(fbuf));	/* the console from now on */
		lc_x = lc_y = lc_esc = 0;
		lc_on = TRUE;
		lc_frame();
		if (hal_lcd_flush(fbuf) < 0) lc_dirty = TRUE;	/* SD: later */
	} else {
		hal_lcd_wait();	/* the last frame is out (#498) */
		if (lc_on) {	/* a short frame must not leave console text
				 * behind in fbuf for a later read */
			memset(fbuf, 0, sizeof(fbuf));
			lc_on = FALSE;
		}
		phys_copy(user, vir2phys(fbuf), (phys_bytes) count);
		LAT_EVENT(LE_LCD, m_ptr->PROC_NR);
		if (nt_st & NT_KIND) nt_over();		/* N.6 */
		r = hal_lcd_flush_async(fbuf);	/* the pages go from the ms timer */
		if (r < 0) lc_dirty = TRUE;	/* SD: later */
		else if (r > 0) { lock(); mt_arm(MT_LCD, 1); unlock(); }
	}
	return(count);

  case BTN_MINOR:
	if (m_ptr->m_type == DEV_WRITE) {	/* QEMU tests: fake buttons */
		phys_copy(user, vir2phys(buf), (phys_bytes) 1);
		return(count == 1 && hal_buttons_fake(buf[0] & BTN_ALL) == 0
							? 1 : EINVAL);
	}
	if (m_ptr->m_type != DEV_READ) return(EINVAL);
	if (count < 2) return(EINVAL);
	if (fg_other(m_ptr->PROC_NR)) {	/* R4b.8: not yours: wait (until
					 * a signal; the keys are not kept) */
		if (m_ptr->TTY_FLAGS & O_NONBLOCK) return(EAGAIN);
		/* R7b.2: while an alert holds them, one reader is parked:
		 * its read ends empty at the release, so it redraws and
		 * reads again */
		if (fg_pre != 0 && pre_rd == 0) pre_rd = m_ptr->PROC_NR + 1;
		return(SUSPEND);
	}
	/* The empty test and rd_waiting under lock: a press between them
	 * would be queued without a wakeup (btn_sample sees rd_waiting
	 * still FALSE), and the reader would sleep until the next key
	 * (#332, as /dev/mtpline in #330). */
	lock();
	if (ev_head == ev_tail && !(m_ptr->TTY_FLAGS & O_NONBLOCK)) {
		if (rd_waiting) { unlock(); return(EIO); }  /* one reader */
		rd_waiting = TRUE;
		unlock();
		rd_caller = m_ptr->m_source;
		rd_proc = m_ptr->PROC_NR;
		rd_vir = (vir_bytes) m_ptr->ADDRESS;
		rd_count = count;
		return(SUSPEND);
	}
	unlock();
	if (ev_head == ev_tail) return(EAGAIN);
	LAT_EVENT(LE_BREPLY, m_ptr->PROC_NR);
	return(deliver(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, count));

  case VIBRO_MINOR: {
	/* "0" off, "1" on (or a byte 0/1), "N" (2..999): on for N ms, ended
	 * by the ms timer (R6.3), so the writer need not stay awake. */
	char t[4];
	int i, ms = 0, n = count < 4 ? count : 4;

	if (m_ptr->m_type != DEV_WRITE) return(EINVAL);
	if (n < 1) return(0);
	phys_copy(user, vir2phys(t), (phys_bytes) n);
	if (t[0] >= '0' && t[0] <= '9') {
		for (i = 0; i < n && t[i] >= '0' && t[i] <= '9'; i++)
			ms = ms * 10 + t[i] - '0';
		if (i == 4) return(EINVAL);		/* > 999 */
	} else {
		ms = t[0] != 0;
	}
	lock();
	mt_arm(MT_VIBRO, ms > 1 ? (unsigned) ms : 0);
	unlock();
	hal_vibro(ms != 0);
	return(count);
  }

  case SPK_MINOR: {
	u8_t nb[4 * NNOTES];
	int i, n;

	if (m_ptr->m_type != DEV_WRITE || count < 4) return(EINVAL);
	if (sp_waiting) {			/* one tune at a time */
		/* ... but an alert that has the screen (FGIOCPREEMPT) is
		 * heard: whoever plays is cut and gets EIO */
		if (fg_pre == 0 || sp_proc == m_ptr->PROC_NR
				|| FG_SLOT(last_buttons) != m_ptr->PROC_NR)
			return(EIO);
		sp_stop();
		reply(REVIVE, sp_caller, sp_proc, EIO);
	}
	if (tx_on) return(EBUSY);		/* sbuf holds the IR ring */
	phys_copy(user, vir2phys(nb), (phys_bytes) 4);
	if ((nb[0] | nb[1] << 8) == SPK_PCM)
		return(pcm_write(m_ptr, user, count, nb[2] | nb[3] << 8));
	if (count % 4 != 0) return(EINVAL);
	if (pcm_on) pcm_stop();		/* the last samples are cut */
	if (count > (int) sizeof(nb)) count = sizeof(nb);
	phys_copy(user, vir2phys(nb), (phys_bytes) count);
	n = count / 4;
	for (i = 0; i < n; i++) {
		unsigned ms = nb[4*i+2] | nb[4*i+3] << 8;
		note_hz[i] = nb[4*i] | nb[4*i+1] << 8;
		if (note_hz[i] == SPK_VOLDEF) {	/* also the default */
			hal_vol_default_set(ms > 100 ? 100 : (int) ms);
			note_hz[i] = SPK_VOL;
		}
		if (note_hz[i] == SPK_VOL) {	/* the volume, kept as is */
			note_ticks[i] = ms > 100 ? 100 : ms;
			continue;
		}
		note_ticks[i] = (ms * HZ + 999) / 1000;
		if (note_ticks[i] == 0) note_ticks[i] = 1;
	}
	lock();
	note_n = n;
	note_i = 0;
	sp_play();
	unlock();
	if (note_i >= note_n) return(count);	/* only volume notes */
	sp_waiting = TRUE;
	sp_caller = m_ptr->m_source;
	sp_proc = m_ptr->PROC_NR;
	sp_count = count;
	return(SUSPEND);
  }

  case GPIO_MINOR: {
	u8_t gb[2 * HAL_GPIO_PINS];
	int i;

	if (m_ptr->m_type == DEV_READ) {
		/* the levels; then (R6.4) '1' for each pin that changed
		 * since the last read, which clears them */
		unsigned chg;

		if (count > 2 * HAL_GPIO_PINS) count = 2 * HAL_GPIO_PINS;
		lock();		/* #332: an edge the tick records between
				 * the look and the clear is not lost */
		chg = gp_chg;
		if (count > HAL_GPIO_PINS) gp_chg = 0;
		unlock();
		for (i = 0; i < HAL_GPIO_PINS; i++) {
			gb[i] = '0' + hal_gpio_read(i);
			gb[HAL_GPIO_PINS + i] = chg & (1 << i) ? '1' : '0';
		}
		phys_copy(vir2phys(gb), user, (phys_bytes) count);
		return(count);
	}
	if (count % 2 != 0) return(EINVAL);
	if (count > (int) sizeof(gb)) count = sizeof(gb);
	phys_copy(user, vir2phys(gb), (phys_bytes) count);
	for (i = 0; i < count; i += 2) {
		unsigned pin = gb[i], o = gb[i+1];

		if (pin >= HAL_GPIO_PINS) return(i > 0 ? i : EINVAL);
		if (spi_proc != 0 && pin < 4)	/* /dev/spi holds them */
			return(i > 0 ? i : EBUSY);
		if (o == 6 || o == 7) {		/* R6.4: watch edges, stop */
			if (gp_proc != 0 && gp_proc != m_ptr->PROC_NR + 1
			    && gp_watch != 0) return(i > 0 ? i : EBUSY);
			lock();
			if (o == 6) {
				gp_watch |= 1 << pin;
				gp_last = (gp_last & ~(1 << pin))
					| (hal_gpio_read(pin) == 1) << pin;
				gp_proc = m_ptr->PROC_NR + 1;
			} else gp_watch &= ~(1 << pin);
			gp_chg &= ~(1 << pin);
			unlock();
			if (hal_gpio_edge_pins() & 1 << pin)	/* EXTI */
				(void) hal_gpio_edge(pin, o == 6);
			/* only sampled pins keep the CPU out of Stop2 */
			if (gp_watch & ~hal_gpio_edge_pins()) pm_busy |= PM_GPIO;
			else pm_busy &= ~PM_GPIO;
			if (gp_watch == 0) gp_stop();
			continue;
		}
		if (hal_gpio(pin, o) < 0) return(i > 0 ? i : EINVAL);
	}
	return(count);
  }

  case SUBGHZ_MINOR:
	if (m_ptr->m_type == DEV_WRITE) return(subghz_write(user, count));
	if (m_ptr->POSITION != 0) return(0);	/* one line, then EOF */
	return(subghz_read(user, count));

  case ADCS_MINOR:
	if (m_ptr->m_type == DEV_WRITE) return(adcs_config(user, count));
	return(adcs_read(m_ptr, user, count));

  case ADC_MINOR:
	if (m_ptr->m_type != DEV_READ) return(EINVAL);
	if (m_ptr->POSITION != 0) return(0);	/* one line, then EOF */
	if (as_proc != 0) return(EBUSY);	/* the ADC is a stream's: a
						 * reading would stop it */
	return(adc_read(user, count));

  case IBUTTON_MINOR:
	if (m_ptr->m_type != DEV_READ) return(EINVAL);
	if (m_ptr->POSITION != 0) return(0);	/* one ROM, then EOF */
	if (count < 8) return(EINVAL);
	if (ie.st != IE_OFF) return(EBUSY);	/* the contact is a key now */
	return(ow_read_rom(user));

  case BLE_MINOR: {
	/* T30b: HCI packets as on a UART (H4).  A write is one command
	 * (0x01, opcode, length, parameters; ST's ACI commands too), sent
	 * and answered before the write returns; a read gives one event
	 * (0x04, code, length, parameters): the answer first, then what the
	 * stack reports (advertising reports while it scans).  EAGAIN when
	 * none waits: nothing here blocks, and no state is kept in the
	 * kernel's RAM (the buffers are CPU2's shared ones, in SRAM2). */
	u8_t pk[84];
	int n;

	if (m_ptr->m_type == DEV_WRITE) {
		if (count < 4 || count > (int) sizeof(pk)) return(EINVAL);
		phys_copy(user, vir2phys(pk), (phys_bytes) count);
		if (pk[0] == 0xF0 && count == 6) {	/* blehid (#540): the
			 * HID service, the keyboard report, which reports a
			 * host listens to; the HID files' state changes */
			hal_ble_hid(pk[1] | pk[2] << 8, pk[3] | pk[4] << 8,
								pk[5]);
			hid_event(HAL_HID_EV_STATE);
			return(count);
		}
		if (pk[0] != 0x01 || pk[3] != count - 4) return(EINVAL);
		n = hal_cpu2_hci(pk[1] | pk[2] << 8, pk + 4, pk[3], pk, 1);
		return(n == -1 ? ENXIO : n < 1 ? EIO : count);
	}
	if (count < (int) sizeof(pk)) return(EINVAL);
	if ((n = hal_cpu2_evt(pk + 1, sizeof(pk) - 1)) <= 0) return(EAGAIN);
	pk[0] = 0x04;
	phys_copy(vir2phys(pk), user, (phys_bytes) (n + 1));
	return(n + 1);
  }

  case NFC_MINOR:	/* frames as a card; the reader side is NFCIOCXFER
			 * (#390's bring-up report line went, 2026-12-13) */
#if !LATTRACE
	if (hal_nfc_listening()) return(nfc_rw(m_ptr, user, count));
#endif
	return(EINVAL);

  case POWER_MINOR:
	if (m_ptr->m_type == DEV_WRITE) return(power_write(user, count));
	if (m_ptr->POSITION != 0) return(0);	/* one line, then EOF */
	return(power_read(user, count));

  case RFID_MINOR:
	if (m_ptr->m_type == DEV_WRITE) {	/* field on/off times (T5577) */
		if (ir_rd || tx_on || rs_on) return(EBUSY);
		int rr;

		if (rf_held) hal_rfid_pull(1);	/* a command: PA2 high (the
					 * capture left it low) */
		tx_rfid = TRUE;
		rr = ir_write(m_ptr, user, count);
		if (rr != SUSPEND) tx_rfid = FALSE;
		return(rr);
	}
	return(rfid_read(m_ptr, user, count));

  case SGPKT_MINOR:
	return(sg_pkt_rw(m_ptr, user, count));

  case SGRAW_MINOR:
	/* R4b.7 part 2: what the receiver demodulates, as /dev/ir's
	 * durations, high (carrier) first; tune with /dev/subghz first.
	 * A write sends such a frame (R8.2). */
	if (m_ptr->m_type == DEV_WRITE) return(sg_raw_write(m_ptr, user, count));
	if (rs_on) return(rfid_read(m_ptr, user, count));	/* #302: a stream's half */
	if (!(sg_state & SG_ON)) return(EIO);	/* not listening */
	sg_state |= SG_READ;			/* in use: it stays on */
	return(pulse_read(m_ptr, user, count, 1));

  case IR_MINOR:
	if (m_ptr->m_type == DEV_WRITE) return(ir_write(m_ptr, user, count));
	return(pulse_read(m_ptr, user, count, 0));

  case BL_MINOR:
	if (m_ptr->m_type == DEV_READ) {	/* the state, 4 bytes (hal.h) */
		u32_t st;

		bl_apply();		/* a key that just came: on first */
		st = hal_bl_state();
		if (m_ptr->POSITION != 0) return(0);	/* EOF after it */
		if (count < 4) return(EINVAL);
		phys_copy(vir2phys(&st), user, (phys_bytes) 4);
		return(4);
	}
	/* fall through */
  case LED_MINOR:
	if (m_ptr->m_type != DEV_WRITE) return(EINVAL);
	if (m_ptr->DEVICE == LED_MINOR) {
		if (count != 3) return(led_text(user, count));
		lock();				/* a new colour: no rainbow */
		rb = 0;
		mt_arm(MT_LED, 0);
		unlock();
	}
	if (count > 4) count = 4;
	if (count == 4 && m_ptr->DEVICE != BL_MINOR) return(EINVAL);
	phys_copy(user, vir2phys(buf), (phys_bytes) count);
	if (m_ptr->DEVICE == BL_MINOR) {
		/* brightness; 3 bytes: and the idle timeout in seconds
		 * (little endian, 0: never, at most 16383); 4: and the forced
		 * mode (R6.10: 0 auto, 1 off, 2 on).  Kept over resets, the
		 * mode until the next boot. */
		u32_t old = hal_bl_state(), st = old & 0xFFFF;

		if (count >= 3) {
			st = buf[1] | (u32_t) buf[2] << 8;
			if (st > 0x3FFF) st = 0x3FFF;
			st |= old & HAL_BL_MODES;
		} else if (count != 1) return(EINVAL);
		if (count == 4) {
			if (buf[3] > 2) return(EINVAL);
			st = (st & ~HAL_BL_MODES) | (u32_t) buf[3] << 14;
		}
		k_input = get_uptime();		/* the timeout starts now */
		if (bl_state(old) == BL_SAVE) {
			/* The LCD sleeps (T14d, on battery): it must come
			 * back first.  This path lit the light and called
			 * the state "on" over a sleeping LCD: an alarm in
			 * the morning rang on a lit, blank screen (the user,
			 * 2026-11-28).  Keep the "asleep" mark and let
			 * bl_apply wake it and light up (again at the next
			 * tick if the SD card has the bus). */
			hal_bl_state_set((u32_t) buf[0] << 16 | st
				| (old & (HAL_BL_OFF | HAL_BL_STEPS)));
			bl_apply();
		} else {
			hal_bl_state_set((u32_t) buf[0] << 16 | st);	/* on */
			hal_backlight(buf[0]);
		}
	}
	else if (count == 3) {
		lock();			/* dark: the charging light may come */
		if (buf[0] | buf[1] | buf[2]) chl_st &= ~CHL_FREE;
		else chl_st |= CHL_FREE | CHL_NEW;
		unlock();
		if (last_buttons & GE_SAVED) {	/* a gesture blinks: later */
			ge_led[0] = buf[0]; ge_led[1] = buf[1]; ge_led[2] = buf[2];
		} else hal_led(buf[0], buf[1], buf[2]);
		if (!(buf[0] | buf[1] | buf[2])) chl_apply();
	}
	else return(EINVAL);
	return(count);
  }
  return(ENXIO);
}


/*===========================================================================*
 *				rtc_ioctl				     *
 *===========================================================================*/
PRIVATE int rtc_ioctl(m_ptr)
message *m_ptr;
{
/* /dev/rtc (R7b.1, <minix/rtc.h>): the alarm and the calibration. */
  struct rtc_alarm a;
  phys_bytes user;
  unsigned lead, flags;
  unsigned long w;
  int v, size, r = OK;

  switch (m_ptr->TTY_REQUEST) {
  case RTCIOCSALARM: case RTCIOCGALARM: size = sizeof(a); break;
  case RTCIOCSCAL: case RTCIOCGCAL: size = sizeof(int); break;
  case RTCIOCSATEA: case RTCIOCGATEA: size = sizeof(unsigned long); break;
  default: return(ENOTTY);
  }
  if (!hal_rtc_ok()) return(ENXIO);
  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, (vir_bytes) size);
  if (user == 0) return(EFAULT);
  switch (m_ptr->TTY_REQUEST) {
  case RTCIOCSALARM:
	phys_copy(user, vir2phys(&a), (phys_bytes) size);
	if (hal_rtc_alarm((u32_t) a.due, (unsigned) a.lead) < 0) r = EINVAL;
	break;
  case RTCIOCGALARM:
	a.due = hal_rtc_alarm_get(&lead, &flags);
	a.lead = lead;
	a.flags = flags;		/* HAL_RTC_* are RTC_* */
	phys_copy(vir2phys(&a), user, (phys_bytes) size);
	break;
  case RTCIOCSCAL:
	phys_copy(user, vir2phys(&v), (phys_bytes) size);
	if (v < -511 || v > 512) return(EINVAL);
	(void) hal_rtc_cal(1, v);
	break;
  case RTCIOCGCAL:
	v = hal_rtc_cal(0, 0);
	phys_copy(vir2phys(&v), user, (phys_bytes) size);
	break;
  case RTCIOCSATEA:
	phys_copy(user, vir2phys(&w), (phys_bytes) size);
	if (w == RTC_ATEA_STAGE) (void) hal_atea(0x1, 0xF2);	/* PEND on, trial off */
	else if (w == RTC_ATEA_COMMIT) (void) hal_atea(0, 0xF2);	/* ARMED, TRIES off */
	else r = EINVAL;
	break;
  case RTCIOCGATEA:
	w = hal_atea(0, 0);
	phys_copy(vir2phys(&w), user, (phys_bytes) size);
	break;
  }
  return(r);
}


/*===========================================================================*
 *				rb_step					     *
 *===========================================================================*/
PRIVATE void rb_step()
{
/* The sequence's next step (task work: the I2C writes).  The glide is
 * linear in PWM level, which the LP5562 shows on a logarithmic scale. */
  unsigned m, c, n, k, g, i, v[3], iku, nc;
  const u8_t *from, *to;

  lock();
  if (!(rb & RB_ON)) { rb = 0; unlock(); return; }
  m = RB_MODE(rb);
  c = RB_COLOUR(rb);
  k = RB_STEPOF(rb) + 1;
  g = rb_mode[m].glide;
  iku = rb & RB_ALT;
  nc = iku ? 3 : rb_mode[m].ncol;
  if (k > g) {				/* held: glide to the next colour */
	k = 1;
	if (++c == nc) c = 0;
  }
  rb = RB_ON | iku | m << 12 | c << 8 | k;
  mt_arm(MT_LED, k == g && rb_mode[m].hold ? rb_mode[m].hold : RB_MS);
  unlock();
  n = c == 0 ? nc - 1 : c - 1;		/* from the one before */
  from = iku ? rb_iku[n] : m == 0 ? rb_col[n] : rb_user[n];
  to = iku ? rb_iku[c] : m == 0 ? rb_col[c] : rb_user[c];
  for (i = 0; i < 3; i++)
	v[i] = (from[i] * (g - k) + to[i] * k) / g;
  hal_led_pwm(v[0], v[1], v[2]);
}


/*===========================================================================*
 *				rb_iku_start				     *
 *===========================================================================*/
PRIVATE void rb_iku_start()
{
/* The ikurrina sequence (task work): from the last colour, so the first
 * step shows red. */
  hal_led(0, 0, 0);			/* engines off, direct */
  lock();
  rb = RB_ON | RB_ALT | 2 << 8 | rb_mode[0].glide;
  unlock();
  rb_step();
}


/*===========================================================================*
 *				rtc_int					     *
 *===========================================================================*/
PRIVATE int rtc_int(irq)
int irq;
{
/* RTC Alarm A (also out of Stop2): INIT gets SIGRTC from the task. */
  if (hal_rtc_alarm_ack()) {
	rtc_fired = TRUE;
	interrupt(PRINTER);
  }
  return(1);			/* reenable the interrupt */
}


/*===========================================================================*
 *				flipdev_led_tick			     *
 *===========================================================================*/
PUBLIC void flipdev_led_tick()
{
/* The ms timer: the rainbow's next step is due (R7b.5). */
  if (rb & (RB_ON | RB_CONS)) {
	rb |= RB_DUE;
	interrupt(PRINTER);
  }
}


/*===========================================================================*
 *				flipdev_cons_act			     *
 *===========================================================================*/
PUBLIC void flipdev_cons_act()
{
/* The TTY task saw USB console traffic.  In the console-activity mode,
 * a flash is due unless one is on or resting: the ms timer wakes this
 * task for the I2C writes (never the TTY task's own work).  Otherwise
 * one test, nothing more. */
  unsigned bp;

  if ((rb & (RB_CONS | RB_LIT | RB_REST | RB_DUE)) != RB_CONS) return;
  /* lock() does not nest: unlock() would open a locked section of a
   * caller that prints (usb_out from a kernel printf).  There, no flash:
   * one missed flash does not matter (review of #297). */
  __asm volatile ("mrs %0, basepri" : "=r" (bp));
  if (bp != 0) return;
  lock();
  if ((rb & (RB_CONS | RB_LIT | RB_REST | RB_DUE)) == RB_CONS)
	mt_arm(MT_LED, 1);
  unlock();
}


/*===========================================================================*
 *				ca_step					     *
 *===========================================================================*/
PRIVATE void ca_step()
{
/* Console activity, task work: dark -> flash for CA_ON_MS -> dark for
 * CA_OFF_MS -> ready for the next traffic. */
  unsigned v;

  lock();
  v = rb;
  rb &= ~(RB_DUE | RB_LIT | RB_REST);
  if (!(v & RB_CONS)) { unlock(); return; }
  if (!(v & (RB_LIT | RB_REST))) {		/* traffic: on */
	rb |= RB_LIT;
	mt_arm(MT_LED, CA_ON_MS);
  } else if (v & RB_LIT) {			/* the flash ends */
	rb |= RB_REST;
	mt_arm(MT_LED, CA_OFF_MS);
  }					/* rest over: dark, ready */
  unlock();
  if ((v & (RB_LIT | RB_REST)) == 0)
	hal_led_pwm(rb_user[0][0], rb_user[0][1], rb_user[0][2]);
  else if (v & RB_LIT)
	hal_led_pwm(0, 0, 0);
}


/*===========================================================================*
 *				led_text				     *
 *===========================================================================*/
PRIVATE int led_streq(a, b)
const char *a, *b;
{
  while (*a == *b && *a != 0) a++, b++;
  return(*a == *b);
}

PRIVATE int led_colour(s, rgb)
char *s;
unsigned long *rgb;
{
/* A colour name or #rrggbb, as 0xRRGGBB; -1: neither. */
  static const char cname[7][8] = { "blue", "green", "cyan", "red",
				    "magenta", "yellow", "white" };
  int c, i, d;

  *rgb = 0;
  if (*s == '#') {
	for (i = 1; i <= 6; i++) {
		c = s[i] | 0x20;		/* lower case */
		if (c >= '0' && c <= '9') d = c - '0';
		else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
		else return(-1);
		*rgb = *rgb << 4 | d;
	}
	return(s[7] == 0 ? 0 : -1);
  }
  for (c = 0; c < 7 && !led_streq(s, cname[c]); c++) ;
  if (c++ == 7) return(-1);		/* bit 2 red, 1 green, 0 blue */
  *rgb = (c & 4 ? 0xFF0000L : 0) | (c & 2 ? 0xFF00L : 0) | (c & 1 ? 0xFFL : 0);
  return(0);
}

PRIVATE int led_text(user, count)
phys_bytes user;
int count;
{
/* R7b.5: "PATTERN [COLOUR [COLOUR]]" or "off", one line ("echo blink red
 * >/dev/led", "echo morph #ff8000 blue >/dev/led").  Three bytes stay
 * the binary R, G, B.  "charge MODE [COLOUR [COLOUR]]" and "full
 * off|COLOUR" set the charging light (above) and leave the LED's owner. */
  static const char chl_name[5][9] = { "off", "colour", "morph",
				       "ikurrina", "rainbow" };
  char line[48], *wd[5];
  unsigned long rgb[3];
  int n, nw, m, i, j;

  n = count < (int) sizeof(line) - 1 ? count : (int) sizeof(line) - 1;
  phys_copy(user, vir2phys(line), (phys_bytes) n);
  line[n] = 0;
  for (nw = 0, i = 0; nw < 5; nw++) {	/* words */
	while (line[i] == ' ' || line[i] == '\n') line[i++] = 0;
	if (line[i] == 0) break;
	wd[nw] = &line[i];
	while (line[i] != ' ' && line[i] != '\n' && line[i] != 0) i++;
  }
  if (nw == 0 || nw == 5) return(EINVAL);
  if (led_streq(wd[0], "charge") || led_streq(wd[0], "full")) {
	j = led_streq(wd[0], "charge") ? 2 : 1;	/* the first colour word */
	if (nw < 2) return(EINVAL);
	m = 0;
	if (j == 2) {
		for (m = 0; m < 5 && !led_streq(wd[1], chl_name[m]); m++) ;
		if (m == 5 || nw != (m == CHL_COLOUR ? 3 : m == CHL_MORPH ? 4
								: 2))
			return(EINVAL);
	} else if (nw != 2) return(EINVAL);
	else if (led_streq(wd[1], "off")) nw = 1;	/* no colour: dark */
	rgb[0] = rgb[1] = 0;
	for (i = j; i < nw; i++)
		if (led_colour(wd[i], &rgb[i - j]) < 0) return(EINVAL);
	for (i = 0; i < 2; i++)		/* 4 bits a channel: 0xRGB */
		rgb[i] = (rgb[i] >> 12 & 0xF00) | (rgb[i] >> 8 & 0xF0)
			 | (rgb[i] >> 4 & 0xF);
	if (m == CHL_COLOUR) rgb[1] = hal_chl_get(0) & 0xFFF;	/* kept */
	if (j == 2) {
		if (m == CHL_COLOUR || m == CHL_MORPH)
			hal_chl_set(0, (u32_t) m << 24 | rgb[0] << 12 | rgb[1]);
		else hal_chl_set(0, (hal_chl_get(0) & 0xFFFFFF)
							| (u32_t) m << 24);
	} else hal_chl_set(1, rgb[0]);
	lock();
	chl_st |= CHL_NEW;
	unlock();
	chl_apply();
	return(count);
  }
  for (i = 1; i < nw; i++)
	if (nw > 3 || led_colour(wd[i], &rgb[i-1]) < 0) return(EINVAL);
  lock();				/* a new colour: no rainbow */
  rb = 0;
  mt_arm(MT_LED, 0);
  j = chl_st & CHL_FREE;		/* for led_bad */
  if (nw == 1 && led_streq(wd[0], "off")) chl_st |= CHL_FREE | CHL_NEW;
  else chl_st &= ~CHL_FREE;
  unlock();
  if (nw == 1 && led_streq(wd[0], "off")) {
	hal_led(0, 0, 0);
	chl_apply();			/* charging: its light again */
	return(count);
  }
  if (led_streq(wd[0], "console")) {	/* flash on USB console traffic */
	if (nw != 2) return(led_bad(j));
	for (i = 0; i < 3; i++) {
		unsigned long v = rgb[0] >> (16 - 8 * i) & 0xFF;

		rb_user[0][i] = (u8_t) ((v * v * rb_white[i] + 32512) / 65025);
	}
	if ((rb_user[0][0] | rb_user[0][1] | rb_user[0][2]) == 0)
		return(led_bad(j));
	hal_led(0, 0, 0);			/* engines off, direct */
	lock();
	rb = RB_CONS;
	unlock();
	return(count);
  }
  if (nw == 1 && (led_streq(wd[0], "ikurrina") || led_streq(wd[0], "ikurina"))) {
	rb_iku_start();
	return(count);
  }
  for (m = 0; m < 4 && !led_streq(wd[0], rb_mode[m].name); m++) ;
  if (m < 4) {				/* a sequence */
	if (nw != (m == 0 ? 1 : 3)) return(led_bad(j));
	for (j = 0; j < nw - 1; j++)	/* gamma 2 and white balance */
		for (i = 0; i < 3; i++) {
			unsigned long v = rgb[j] >> (16 - 8 * i) & 0xFF;

			rb_user[j][i] = (u8_t) ((v * v * rb_white[i] + 32512)
								/ 65025);
		}
	rb_start(m);
	return(count);
  }
  if (nw != 2 || hal_led_pattern(wd[0], rgb[0]) < 0) return(led_bad(j));
  return(count);
}

PRIVATE int led_bad(free)
int free;
{
/* A line not understood ("echo nonsense >/dev/led") takes no LED: free
 * before, the charging light comes back (it stayed away until the next
 * "off": the cable out, the full light still on; 2026-12-07). */
  if (free) {
	lock();
	chl_st |= CHL_FREE | CHL_NEW;
	unlock();
	chl_apply();
  }
  return(EINVAL);
}


/*===========================================================================*
 *				rb_start				     *
 *===========================================================================*/
PRIVATE void rb_start(m)
int m;
{
/* Sequence m of rb_mode from its first colour (rb_user set for 1-3). */
  hal_led(0, 0, 0);			/* engines off, direct */
  lock();
  rb = RB_ON | m << 12 | (rb_mode[m].ncol - 1) << 8 | rb_mode[m].glide;
  unlock();
  rb_step();				/* the first colour next */
}


/*===========================================================================*
 *				chl_apply				     *
 *===========================================================================*/
PRIVATE void chl_apply()
{
/* The charging light for the state now, unless a program has the LED (task
 * work: from do_hardint, or after a write that changed it). */
  u8_t pwm[2][3];
  u32_t w;
  int s, m;

  lock();
  s = chl_st;
  chl_st &= ~CHL_NEW;
  unlock();
  if ((s & (CHL_NEW | CHL_FREE)) != (CHL_NEW | CHL_FREE)) return;
  lock();
  rb = 0;
  mt_arm(MT_LED, 0);
  unlock();
  s &= CHL_STATE;
  w = hal_chl_get(s == 2 ? 1 : 0);
  m = s == 1 ? (int) (w >> 24 & 7) : CHL_COLOUR;
  chl_rgb(w >> 12, pwm[0]);
  chl_rgb(w, pwm[1]);
  if (s == 0 || (s == 1 && m == CHL_OFF)) hal_led(0, 0, 0);
  else if (m == CHL_RAINBOW) rb_start(0);
  else if (m == CHL_IKU) rb_iku_start();
  else if (m == CHL_MORPH) {
	for (m = 0; m < 6; m++) rb_user[m / 3][m % 3] = pwm[m / 3][m % 3];
	rb_start(3);
  } else if (s == 1) hal_led(pwm[0][0], pwm[0][1], pwm[0][2]);
  else hal_led(pwm[1][0], pwm[1][1], pwm[1][2]);	/* full (0: dark) */
}

PRIVATE void chl_rgb(c, pwm)
u32_t c;
u8_t *pwm;
{
/* 0xRGB (low 12 bits of c) as PWM: each 4 bits times 17, then gamma 2
 * and white balance as the other colours. */
  unsigned long v;
  int i;

  for (i = 0; i < 3; i++) {
	v = (c >> (8 - 4 * i) & 0xF) * 17;
	pwm[i] = (u8_t) ((v * v * rb_white[i] + 32512) / 65025);
  }
}


/*===========================================================================*
 *				flipdev_charge				     *
 *===========================================================================*/
PUBLIC int flipdev_charge_due()
{
/* The clock task, USB awake: read the charger now?  Every 2 s at most. */
  unsigned s = (unsigned) ((unsigned long) get_uptime() / HZ) & 0xF;

  if (((s - (chl_st >> 4)) & 0xF) < 2) return(0);
  lock();
  chl_st = (chl_st & ~CHL_SEC) | s << 4;
  unlock();
  return(1);
}

PUBLIC void flipdev_charge(r)
int r;
{
/* The clock task: the charger's status register (HAL_CHG_STATUS, or < 0).
 * Power good and charging (pre or fast): 1; done: 2; else 0.  A change
 * wakes this task for the light (I2C: task work). */
  int s = r < 0 || !(r & 0x04) ? 0 : (r >> 3 & 3) == 3 ? 2 : (r >> 3 & 3) ? 1 : 0;

  if ((chl_st & CHL_STATE) == s) return;
  lock();
  chl_st = (chl_st & ~CHL_STATE) | s | CHL_NEW;
  unlock();
  interrupt(PRINTER);
}


/*===========================================================================*
 *				deliver					     *
 *===========================================================================*/
PRIVATE int deliver(proc, vir, count)
int proc;
vir_bytes vir;
int count;
{
/* Copy as many whole events as fit; returns the byte count. */
  u8_t buf[2 * NEVENTS];
  phys_bytes user;
  int n = 0;

  while (ev_tail != ev_head && n + 2 <= count && n + 2 <= sizeof(buf)) {
	buf[n++] = ev_key[ev_tail % NEVENTS];
	buf[n++] = ev_down[ev_tail % NEVENTS];
	ev_tail++;
  }
  if ((user = numap(proc, vir, (vir_bytes) n)) == 0) return(EFAULT);
  phys_copy(vir2phys(buf), user, (phys_bytes) n);
  return(n);
}


/*===========================================================================*
 *				bl_apply				     *
 *===========================================================================*/
PRIVATE void bl_apply()
{
/* In the last 5 s of the idle timeout the backlight dims by 10 % a second,
 * then it fades out in 0.5 s (owner, 2026-11-15: 15 s, so from 10 s on;
 * 0 = never), and it comes back at once at any key or button (k_input).
 * The ramps run in the LED driver.  The setting and the state live in an
 * RTC backup register (no RAM). */
  u32_t st = hal_bl_state();
  int want = bl_want(st, get_uptime()), cur = bl_state(st);
  unsigned lv = HAL_BL_LEVEL(st);

  if (want == cur) return;
  if (cur == BL_SAVE) {		/* the LCD back first, as it was: no redraw */
	if (hal_lcd_save(0) < 0) return;	/* the SD card's: next tick */
	hal_bl_state_set(st &= ~HAL_BL_STEPS);
	if ((cur = BL_GONE) == want) return;
  }
  if (want == BL_SAVE) {
	if (cur == BL_GONE) {
		if (hal_lcd_save(1) == 0) hal_bl_state_set(st | HAL_BL_STEPS);
		return;
	}
	want = BL_GONE;			/* the light out first */
  }
  st &= ~(HAL_BL_STEPS | HAL_BL_OFF);
  if (want == BL_GONE) {
	hal_backlight_fade(lv - lv * cur / 10, 0, 500);	/* out, 0.5 s */
	hal_bl_state_set(st | HAL_BL_OFF);
  } else if (want > 0 && cur != BL_GONE) {
	hal_backlight_fade(lv - lv * cur / 10, lv - lv * want / 10, 200);
	hal_bl_state_set(st | (u32_t) want << 24);
  } else if (want == 0) {
	hal_backlight(lv);			/* on at once */
	hal_bl_state_set(st);
  }
}

PRIVATE int bl_want(st, now)	/* 0 on, 1..5 dimmed, BL_GONE off, BL_SAVE */
u32_t st;
clock_t now;
{
/* LCD_SAVE_S after the light went off, on battery only, the LCD sleeps as
 * well (T14d; a few hundred uA). */
  clock_t t = (clock_t) HAL_BL_TIMEOUT(st) * HZ, idle = TDIFF(now, k_input);

  /* R6.10: forced on never times out; forced off stays dark, and on
   * battery the LCD sleeps LCD_SAVE_S after the last key */
  if (HAL_BL_MODE(st) == 2) return(0);
  if (HAL_BL_MODE(st) == 1)
	return(idle >= (clock_t) LCD_SAVE_S * HZ && !hal_usb_awake()
							? BL_SAVE : BL_GONE);
  if (t == 0) return(0);
  if (idle >= t + (clock_t) LCD_SAVE_S * HZ && !hal_usb_awake())
	return(BL_SAVE);
  if (idle >= t) return(BL_GONE);
  if (t > BL_DIMS * HZ && idle >= t - BL_DIMS * HZ)
	return((int) ((idle - (t - BL_DIMS * HZ)) / HZ) + 1);
  return(0);
}

PRIVATE int bl_state(st)	/* what bl_apply last did */
u32_t st;
{
  if (!(st & HAL_BL_OFF)) return((int) HAL_BL_STEP(st));
  return(HAL_BL_STEP(st) == 7 ? BL_SAVE : BL_GONE);
}


/*===========================================================================*
 *				do_hardint				     *
 *===========================================================================*/
PRIVATE void do_hardint()
{
/* New button events: finish a suspended read.  Console text on the LCD:
 * show it. */
  int r;

  if (last_buttons & (GE_FIRE | GE_CHORD | GE_SAVED)) ge_task();
  if (nt_st & NT_NEW) {		/* N.6: a card notice to show */
	lock();				/* the tick shares the byte */
	nt_st &= ~NT_NEW;
	unlock();
	nt_over();
	lc_dirty = TRUE;
	k_input = get_uptime();		/* the light on, as for a key */
	lock();
	mt_arm(MT_VIBRO, 150);		/* and a short buzz */
	unlock();
	hal_vibro(1);
  }
  if (fg_pre != 0) {		/* R7b.2: the alert exited? */
	r = FG_SLOT(last_buttons);
	if (r < 0 || (proc_addr(r)->p_flags & P_SLOT_FREE)) fg_release();
  }
  bl_apply();
  if (chl_st & CHL_NEW) chl_apply();	/* the charger's state changed */
  if (last_buttons & (FG_LONG | FG_KILL)) {	/* R4b.8, here: not in the
						 * interrupt handler */
	unsigned b, sec = (unsigned) ((unsigned long) get_uptime() / HZ);
	int fg;

	lock();
	b = last_buttons;
	fg = FG_SLOT(b);
	if (b & FG_LONG) {
		b = (b & ~(FG_LONG | FG_STAMPS)) | FG_KILL | (sec & 0xFF) << 8;
		if (fg >= 0) cause_sig(fg, SIGTERM);
	} else if (((sec - FG_STAMP(b)) & 0xFF) >= FG_KILL_S) {
		b &= ~FG_KILL;
		if (fg >= 0 && !(proc_addr(fg)->p_flags & P_SLOT_FREE))
			cause_sig(fg, SIGKILL);
	}
	last_buttons = b;
	unlock();
  }
  if (as_proc != 0 && as_done) adcs_end(TRUE);	/* the samples are in */
  if (rtc_fired) {		/* R7b.1: timed runs from INIT */
	rtc_fired = FALSE;
	cause_sig(INIT_PROC_NR, SIGRTC);
  }
  if (rb & RB_DUE) { if (rb & RB_CONS) ca_step(); else rb_step(); }
  if (lc_dirty) {		/* console text, or a frame the SD held up */
	lc_dirty = FALSE;
	if (hal_lcd_flush(fbuf) < 0) lc_dirty = TRUE;
  }
  if (sp_waiting && note_i >= note_n && !(pcm_on && pcm_left != 0)) {	/* over */
	sp_waiting = FALSE;
	proc_addr(sp_proc)->p_physio = FALSE;	/* samples were read */
	reply(REVIVE, sp_caller, sp_proc, sp_count);
  }
  if (ir_rd && ir_done) ir_rx_end(OK);	/* a frame is in */
  if (tx_on) {
	if (tx_done) {				/* the frame is out */
		tx_on = FALSE;
		if (tx_rfid == 2) {		/* Sub-GHz: the chip back to RX */
			hal_subghz_tx_end();
			hal_ir_target(0);
			proc_addr(tx_proc)->p_physio = FALSE;
			tx_rfid = FALSE;
		} else if (tx_rfid && !rf_held) rfid_tx_off();
		else if (tx_rfid) tx_rfid = FALSE;	/* field held: keep it */
		if (ir_rd && (ir_paused & IR_PAUSED)) {	/* the reader's capture again */
			ir_paused &= ~IR_PAUSED;
			if (ir_rx_arm() < 0) ir_rx_end(EIO);
		}
		reply(REVIVE, tx_caller, tx_proc, tx_err ? EIO : tx_count);
	} else
		ir_fill();
  }
  if (rd_waiting && ev_head != ev_tail) {
	rd_waiting = FALSE;
	LAT_EVENT(LE_BREPLY, rd_proc);
	r = deliver(rd_proc, rd_vir, rd_count);
	reply(REVIVE, rd_caller, rd_proc, r);
  }
  line_check();				/* /dev/mtpline */
  if (rs_wait && rs_done != rs_got) {	/* R9.0.5: a half for the read */
	rs_wait = 0;
	r = rs_take(ir_buf);
	reply(REVIVE, ir_caller, ir_proc, r);
  }
  if (sel_wait) sel_check();		/* poll(), R4b.6 */
  hid_check();
}


/*===========================================================================*
 *				sp_play					     *
 *===========================================================================*/
PRIVATE void sp_play()
{
/* Start note note_i, after the volume notes before it (they take no time);
 * quiet at the end.  Called with interrupts off, or from the clock tick.
 */
  while (note_i < note_n && note_hz[note_i] == SPK_VOL)
	sp_quiet = 100 - note_ticks[note_i++];
  if (note_i < note_n) {
	note_left = note_ticks[note_i];
	hal_tone(note_hz[note_i], 100 - sp_quiet);
  } else
	note_left = SP_TAIL;		/* quiet after the tail (the tick) */
}


/*===========================================================================*
 *				pcm_fill				     *
 *===========================================================================*/
PRIVATE void pcm_fill()
{
/* Take the writer's samples into the free half, at the volume.  Called with
 * interrupts off, or from an interrupt.
 */
  u8_t *p = pcm_ring + pcm_half * PCM_HALF + pcm_at;
  unsigned n = PCM_HALF - pcm_at, i;

  if (n > pcm_left) n = pcm_left;
  if (n == 0) return;
  phys_copy(pcm_src, vir2phys(p), (phys_bytes) n);
  for (i = 0; i < n; i++)
	p[i] = PCM_SILENCE + ((((int) p[i] - PCM_SILENCE) * pcm_gain) >> 8);
  pcm_src += n;
  pcm_left -= n;
  pcm_at += n;
}


/*===========================================================================*
 *				pcm_turn				     *
 *===========================================================================*/
PRIVATE void pcm_turn()
{
/* A half of the ring has been played (the DMA's interrupt; the clock tick
 * on a board without one): refill it, or stop when nothing has come.
 */
  unsigned done = hal_pcm_pos(sizeof(pcm_ring)) < PCM_HALF;	/* the half not playing */

  if (done == pcm_half) return;
  pcm_idle = pcm_at == 0 ? pcm_idle + 1 : 0;
  if (pcm_idle >= PCM_END) {
	pcm_stop();
	return;
  }
  pcm_half = done;
  pcm_at = 0;
  memset(pcm_ring + done * PCM_HALF, PCM_SILENCE, PCM_HALF);
  pcm_fill();
  if (sp_waiting && pcm_left == 0) interrupt(PRINTER);	/* go on */
}


/*===========================================================================*
 *				pcm_stop				     *
 *===========================================================================*/
PRIVATE void pcm_stop()
{
  hal_pcm_stop();
  pcm_on = FALSE;
}


/*===========================================================================*
 *				sp_stop					     *
 *===========================================================================*/
PRIVATE void sp_stop()
{
/* The waiting writer's sound ends now; the caller answers the writer. */
  sp_waiting = FALSE;
  if (pcm_on) {
	pcm_stop();
	proc_addr(sp_proc)->p_physio = FALSE;
  }
  note_i = note_n;
  note_left = 0;
  hal_tone(0, 0);
}


/*===========================================================================*
 *				pcm_write				     *
 *===========================================================================*/
PRIVATE int pcm_write(m_ptr, user, count, rate)
message *m_ptr;
phys_bytes user;
int count;
unsigned rate;
{
/* A write of samples: it goes on where a playing ring is, or starts one
 * (then at this write's rate).  It returns when the ring has taken them all.
 */
  unsigned v = 100 - sp_quiet;
  int wait;

  if (rate < SPK_PCM_MIN || rate > SPK_PCM_MAX) return(EINVAL);
  if (count == 4) return(count);	/* no samples: a tune's tail stays */
  lock();
  if (!pcm_on) {
	note_i = note_n;		/* a tune's tail is cut */
	note_left = 0;
  }
  pcm_src = user + 4;
  pcm_left = count - 4;
  pcm_gain = v * v * v / 100 * 256 / 10000;
  if (pcm_on) {
	pcm_fill();
  } else if (pcm_left != 0) {
	memset(pcm_ring, PCM_SILENCE, sizeof(pcm_ring));
	pcm_half = 0;
	pcm_at = 0;
	pcm_fill();
	pcm_half = 1;
	pcm_at = 0;
	pcm_fill();
	pcm_idle = 0;
	pcm_on = TRUE;
	hal_pcm_start((u32_t) vir2phys(pcm_ring), sizeof(pcm_ring), rate);
  }
  wait = pcm_left != 0;
  if (wait) {
	sp_waiting = TRUE;
	sp_caller = m_ptr->m_source;
	sp_proc = m_ptr->PROC_NR;
	sp_count = count;
	proc_addr(sp_proc)->p_physio = TRUE;	/* no shadow swap */
  }
  unlock();
  return(wait ? SUSPEND : count);
}


/*===========================================================================*
 *				flipdev_tick				     *
 *===========================================================================*/
PUBLIC void flipdev_tick()
{
/* Called by the clock interrupt handler: the LCD console, the speaker,
 * the end of an IR frame, the backlight; the buttons when they have no
 * interrupt (QEMU).
 */
  u32_t st = hal_bl_state();

  if (lc_dirty && ++lc_wait >= LC_TICKS) {
	lc_wait = 0;
	interrupt(PRINTER);
  }
  if (pcm_on && hal_pcm_irq() < 0) pcm_turn();	/* QEMU */
  if (note_i < note_n) {
	if (--note_left == 0) {			/* the next note, or the tail */
		note_i++;
		sp_play();
		if (note_i >= note_n) interrupt(PRINTER);
	}
  } else if (note_left != 0 && --note_left == 0)
	hal_tone(0, 0);				/* the tail is over: quiet */
  if (gp_watch) {		/* R6.4: the watched header pins' edges */
	unsigned i, now = 0;

	unsigned w = gp_watch & ~hal_gpio_edge_pins();	/* not EXTI */

	for (i = 0; i < HAL_GPIO_PINS; i++)
		if ((w & 1 << i) && hal_gpio_read(i) == 1) now |= 1 << i;
	if ((now ^ gp_last) & w) {
		gp_chg |= (now ^ gp_last) & w;
		gp_last = (gp_last & ~w) | now;
		if (sel_wait & SEL_GPIO) interrupt(PRINTER);
	}
  }
  /* N.6: the card-detect switch, one GPIO read (its EXTI line is Up's) */
  if (hal_disk_present()) {
	if (!(nt_st & NT_SEEN)) {		/* in again */
		nt_st |= NT_SEEN;
		if ((nt_st & NT_KIND) == NT_OUT) nt_st &= ~NT_KIND;
	}
  } else if (nt_st & NT_SEEN) {		/* just pulled out */
	nt_st = (nt_st & ~(NT_SEEN | NT_KIND)) | NT_OUT | NT_NEW;
	interrupt(PRINTER);
  }
  /* the backlight's idle timeout: the task does the I2C (bl_apply) */
  if (bl_want(st, uptime_irq()) != bl_state(st)) interrupt(PRINTER);
  if (!(last_buttons & BTN_EXTI)) {
	fg_hold(btn_sample());
	ge_hold();
  }
  if (FG_SLOT(last_buttons) >= 0
	&& (proc_addr(FG_SLOT(last_buttons))->p_flags & P_SLOT_FREE)) {
	/* The foreground app has exited: clear it now, before its slot is
	 * used again and the next process there seems to hold the screen
	 * (#192).  An alert's exit (R7b.2) is a release: the task's job. */
	if (fg_pre != 0) interrupt(PRINTER);
	else last_buttons &= ~(FG_BITS | FG_LONG | FG_KILL | GE_OFF);
  } else if (fg_pre != 0 && FG_SLOT(last_buttons) < 0)
	interrupt(PRINTER);
  if ((last_buttons & FG_KILL) && ((unsigned) ((unsigned long) uptime_irq() / HZ)
		- FG_STAMP(last_buttons) & 0xFF) >= FG_KILL_S)
	interrupt(PRINTER);
}


/*===========================================================================*
 *				flipdev_idle				     *
 *===========================================================================*/
PUBLIC clock_t flipdev_idle(now)
clock_t now;
{
/* Tickless idle (T14b): the ticks until flipdev_tick has work, 0 if it
 * has some on every tick (a tune, an IR reader or frame, the LCD console
 * waiting for the bus). */
  u32_t st = hal_bl_state();
  clock_t t = (clock_t) HAL_BL_TIMEOUT(st) * HZ, idle = TDIFF(now, k_input), d;

  if (lc_dirty || note_i < note_n || note_left || pcm_on || tx_on) return(0);
  if (last_buttons & FG_KILL) return(HZ);	/* SIGKILL due soon */
  if (bl_want(st, now) != bl_state(st)) return(0);	/* bl_apply due */
  if (HAL_BL_MODE(st) == 2) return(LONG_MAX);		/* forced on */
  if (HAL_BL_MODE(st) == 1) {				/* forced off */
	if (bl_state(st) == BL_SAVE || hal_usb_awake()) return(LONG_MAX);
	return((clock_t) LCD_SAVE_S * HZ - idle);	/* > 0: see above */
  }
  if (t == 0 || bl_state(st) == BL_SAVE) return(LONG_MAX);
  if (st & HAL_BL_OFF) {		/* the LCD's power save is next */
	t += (clock_t) LCD_SAVE_S * HZ;
	if (hal_usb_awake()) return(LONG_MAX);
	return(idle >= t ? 0 : t - idle);
  }
  if (idle >= t) return(0);
  if (t <= BL_DIMS * HZ) return(t - idle);
  d = t - BL_DIMS * HZ;			/* the dimming starts */
  return(idle < d ? d - idle : HZ - (idle - d) % HZ);
}


/*===========================================================================*
 *				foreground (R4b.8)			     *
 *===========================================================================*/
/* The foreground app's slot is kept in last_buttons (no RAM).  fg_other:
 * a foreground app is set, alive, and proc is not it. */
PRIVATE int fg_other(proc)
int proc;
{
  int fg = FG_SLOT(last_buttons);

  return(fg >= 0 && fg != proc && !(proc_addr(fg)->p_flags & P_SLOT_FREE));
}

PRIVATE int fg_ioctl(m_ptr)
message *m_ptr;
{
  phys_bytes user;
  int pid, fg, n;
  struct proc *rp;

  if (m_ptr->DEVICE != LCD_MINOR && m_ptr->DEVICE != BTN_MINOR) return(ENOTTY);
  if (m_ptr->TTY_REQUEST == BTNIOCGEST) {
	/* R6.10: the foreground app (only) turns gestures off or on */
	int on;

	if (FG_SLOT(last_buttons) != m_ptr->PROC_NR) return(EPERM);
	user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, sizeof(int));
	if (user == 0) return(EFAULT);
	phys_copy(user, vir2phys(&on), (phys_bytes) sizeof(int));
	lock();
	last_buttons = on ? last_buttons & ~GE_OFF
				: (last_buttons & ~GE_CHORD) | GE_OFF;
	unlock();
	return(OK);
  }
#if !LATTRACE	/* the latency build has no room for it (blekbd says ENOTTY) */
  if (m_ptr->TTY_REQUEST == KBDIOCKEY) {	/* #642: root's keyboard */
	int k;

	if (m_ptr->DEVICE != BTN_MINOR) return(ENOTTY);
	user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, sizeof(int));
	if (user == 0) return(EFAULT);
	phys_copy(user, vir2phys(&k), (phys_bytes) sizeof(int));
	if (!(k & KBD_BTN)) {
		if (k < 0 || k > 0xFF) return(EINVAL);
		return(cons_inject(k) == 0 ? OK : EAGAIN);
	}
	k &= BTN_ALL;
	if (k == 0 || (k & (k - 1)) != 0) return(EINVAL);	/* one button */
	lock();
	n = (u8_t) (ev_head - ev_tail) <= NEVENTS - 2;
	if (n) {
		ev_key[ev_head % NEVENTS] = (u8_t) k;
		ev_down[ev_head % NEVENTS] = 1;
		ev_head++;
		ev_key[ev_head % NEVENTS] = (u8_t) k;
		ev_down[ev_head % NEVENTS] = 0;
		ev_head++;
	}
	unlock();
	if (!n) return(EAGAIN);
	k_input = get_uptime();		/* the backlight, as for a button */
	if (rd_waiting || (sel_wait & SEL_RD)) interrupt(PRINTER);
	return(OK);
  }
#endif
  if (m_ptr->TTY_REQUEST == FGIOCPREEMPT) return(fg_preempt(m_ptr->PROC_NR));
  if (m_ptr->TTY_REQUEST == FGIOCRELEASE) {
	if (fg_pre == 0 || FG_SLOT(last_buttons) != m_ptr->PROC_NR)
		return(EPERM);
	fg_release();
	return(OK);
  }
  if (m_ptr->TTY_REQUEST != FGIOCSET) return(ENOTTY);
  if (fg_other(m_ptr->PROC_NR)) return(EPERM);
  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, sizeof(int));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&pid), (phys_bytes) sizeof(int));
  fg = -1;
  if (pid != 0) {
	for (n = 0; n < NR_PROCS; n++) {
		rp = proc_addr(n);
		if (!(rp->p_flags & P_SLOT_FREE) && rp->p_pid == pid) break;
	}
	if (n == NR_PROCS) return(ESRCH);
	/* never a server or init: holding Back would kill the system */
	if (n <= INIT_PROC_NR) return(EPERM);
	fg = n;
  }
  lock();
  last_buttons = (last_buttons & ~(FG_BITS | FG_LONG | FG_KILL | GE_OFF))
					| (unsigned) (fg + 1) << 16;
  unlock();
  return(OK);
}


/*===========================================================================*
 *				fg_preempt				     *
 *===========================================================================*/
PRIVATE int fg_preempt(proc)
int proc;
{
/* R7b.2 FGIOCPREEMPT: an alert takes the screen and the buttons from
 * whoever has them, until FGIOCRELEASE or its exit.  The preempted app
 * keeps running (its frames are dropped, its button reads wait).  A
 * reader waiting on the buttons now (the launcher, or the app) gets an
 * empty read: it reads again and is parked (pre_rd) until the release.
 * Another alert meanwhile: EBUSY (it waits its turn).  Who may: whoever
 * can open /dev/lcd or /dev/buttons (group gui, by the device modes).
 */
  int fg = FG_SLOT(last_buttons);

  if (proc <= INIT_PROC_NR) return(EPERM);
  if (fg_pre != 0) {
	if (fg == proc) return(OK);
	if (fg >= 0 && !(proc_addr(fg)->p_flags & P_SLOT_FREE)) return(EBUSY);
	fg_release();			/* the last one has gone */
	fg = FG_SLOT(last_buttons);
  }
  fg_pre = PRE_ON;
  if (fg >= 0 && fg != proc && !(proc_addr(fg)->p_flags & P_SLOT_FREE))
	fg_pre |= PRE_FG | (fg + 1);
  if (rd_waiting && rd_proc != proc) {	/* an empty read: read again */
	rd_waiting = FALSE;
	reply(REVIVE, rd_caller, rd_proc, 0);
  }
  lock();
  last_buttons = (last_buttons & ~(FG_BITS | FG_LONG | FG_KILL | GE_OFF))
					| (unsigned) (proc + 1) << 16;
  unlock();
  return(OK);
}


/*===========================================================================*
 *				fg_release				     *
 *===========================================================================*/
PRIVATE void fg_release()
{
/* R7b.2: the alert is done (FGIOCRELEASE, or it exited): the preempted
 * foreground app gets the screen and the buttons back, the parked reader
 * an empty read (redraw, read again).  The alert puts the old picture
 * back itself before it releases.  Whoever waits in poll() also gets one
 * empty event (key 0, up) so it wakes and draws again: the frames it sent
 * meanwhile were dropped (#503) and the picture put back is from before the
 * alert.  Also with no foreground to return to: the desktop (its clock) is
 * never the foreground. */
  int prev = fg_pre & PRE_FG ? (fg_pre & PRE_SLOT) - 1 : -1, p;

  if (prev >= 0 && (proc_addr(prev)->p_flags & P_SLOT_FREE)) prev = -1;
  fg_pre = 0;
  lock();
  last_buttons = (last_buttons & ~(FG_BITS | FG_LONG | FG_KILL | GE_OFF))
					| (unsigned) (prev + 1) << 16;
  unlock();
  lock();
  if ((u8_t) (ev_head - ev_tail) < NEVENTS) {
	ev_key[ev_head % NEVENTS] = 0;
	ev_down[ev_head % NEVENTS] = 0;
	ev_head++;
  }
  unlock();
  if (rd_waiting || (sel_wait & SEL_RD)) interrupt(PRINTER);
  if (pre_rd != 0) {
	p = pre_rd - 1;
	pre_rd = 0;
	reply(REVIVE, FS_PROC_NR, p, 0);
  }
}

/*===========================================================================*
 *				gestures (R6.10)			     *
 *===========================================================================*/
PRIVATE int ge_match(now)
unsigned now;
{
/* The action of the gesture these buttons make exactly, or 0. */
  unsigned i;

  for (i = 0; i < GE_N; i++)
	if ((now & BTN_ALL) == (ge_tab[i] & BTN_ALL)) return(ge_tab[i] >> 6);
  return(0);
}

/* The power-off gesture (issue #398): Back and Right pressed together, Back
 * let go within FG_LONG_T (so R4b.8's long Back never starts), then Right
 * held alone for GE_POWER_HOLD from that release.  It has no flag of its own:
 * a chord is on and the only button down is Right (no table chord is
 * that).  The action is init's: SIGPWR, the orderly power off of N.5. */
#define GE_POWER_HOLD	(3 * HZ)	/* 3 s, in ticks */

PRIVATE int ge_power(now, was)
unsigned now, was;		/* buttons down now / before this edge */
{
/* At a button edge (interrupt; k_input is this edge): does it start the
 * power-off hold?  Back just went up, Right is still down. */
  if ((now & BTN_ALL) != BTN_RIGHT || (was & BTN_ALL) != (BTN_BACK | BTN_RIGHT))
	return(0);
  return((((unsigned) k_input - FG_STAMP(was)) & 0xFF) < FG_LONG_T);
}

PRIVATE clock_t ge_hold_len(b)
unsigned b;
{
  return((b & BTN_ALL) == BTN_RIGHT ? GE_POWER_HOLD : GE_HOLD);
}

PRIVATE int ge_blink_on(e, hold_ticks)
clock_t e;			/* ticks into the hold */
clock_t hold_ticks;		/* the gesture's hold time, ticks */
{
/* The red blink: half-periods max(30, 200 - 170 * t / hold) ms, the first
 * one lit; so faster and faster up to the threshold. */
  long ms = (long) e * 1000 / HZ, hold = (long) hold_ticks * 1000 / HZ, t = 0, h;
  int k = 0;

  while (t <= ms) {
	h = 200 - 170 * t / hold;
	t += h < 30 ? 30 : h;
	k++;
  }
  return(k & 1);
}

PRIVATE void ge_hold()
{
/* At the button samples (8 ms, interrupt): the hold time reached, or the
 * blink must flip.  The I2C is the task's (ge_task). */
  unsigned b = last_buttons;
  clock_t e;

  if (!(b & GE_CHORD)) return;
  e = TDIFF(uptime_irq(), k_input);
  if (e >= ge_hold_len(b)) {
	last_buttons = (b & ~GE_CHORD) | GE_FIRE;	/* once per chord */
	interrupt(PRINTER);
  } else if (ge_blink_on(e, ge_hold_len(b)) != ((b & GE_BLINK) != 0))
	interrupt(PRINTER);
}

PRIVATE void ge_task()
{
/* The task's part: toggle the mode and buzz, blink the LED, put the LED
 * back. */
  unsigned b = last_buttons;
  u32_t st;
  int a, on;

  if (b & GE_FIRE) {
	lock();
	last_buttons &= ~GE_FIRE;
	unlock();
	if ((b & BTN_ALL) == BTN_RIGHT) {	/* the power-off hold (#398) */
		lock();
		mt_arm(MT_VIBRO, 150);		/* a longer buzz */
		unlock();
		hal_vibro(1);
		/* at once: the goodbye screen and the ikurrina LED, so that one sees
		 * the kernel is alive while init ends the programs (owner) */
		hal_lcd_flush(splash_bye_fb);
		lock();
		chl_st &= ~CHL_FREE;		/* the goodbye light stays */
		unlock();
		rb_iku_start();
		cause_sig(INIT_PROC_NR, SIGPWR);	/* init: the orderly halt */
	} else if ((a = ge_match(b)) != 0) {
		st = hal_bl_state();
		a = HAL_BL_MODE(st) == (u32_t) a ? 0 : a;	/* again: auto */
		hal_bl_state_set((st & ~HAL_BL_MODES) | (u32_t) a << 14);
		k_input = get_uptime();	/* forced-off's LCD save: from now */
		lock();
		mt_arm(MT_VIBRO, 30);		/* a 30 ms buzz (R6.3) */
		unlock();
		hal_vibro(1);
	}
	b = last_buttons;
  } else if (b & GE_CHORD) {
	on = ge_blink_on(TDIFF(get_uptime(), k_input), ge_hold_len(b));
	if (on == ((b & GE_BLINK) != 0)) return;
	if (!(b & GE_SAVED)) hal_led_get(ge_led);
	hal_led(on ? GE_RED : 0, 0, 0);
	lock();
	last_buttons = (last_buttons & ~GE_BLINK) | GE_SAVED
						| (on ? GE_BLINK : 0);
	unlock();
	return;
  }
  if (b & GE_SAVED) {			/* over: the LED as it was */
	hal_led(ge_led[0], ge_led[1], ge_led[2]);
	lock();
	last_buttons &= ~(GE_SAVED | GE_BLINK);
	unlock();
  }
}

PRIVATE void fg_hold(now)
unsigned now;
{
/* In the button sampling (interrupt): Back held FG_LONG_T with a
 * foreground app: the task sends SIGTERM (cause_sig is task work). */
  unsigned b = last_buttons;

  if (!(now & BTN_BACK) || FG_SLOT(b) < 0 || (b & (FG_LONG | FG_KILL)))
	return;
  if ((((unsigned) uptime_irq() - FG_STAMP(b)) & 0xFF) < FG_LONG_T) return;
  last_buttons = b | FG_LONG;
  interrupt(PRINTER);
}


/*===========================================================================*
 *				flipdev_vibro_off			     *
 *===========================================================================*/
PUBLIC void flipdev_lcd_tick()
{
/* The ms timer: the next page of the frame that goes out by DMA (#498). */
  if (hal_lcd_pump()) mt_arm(MT_LCD, 1);
}

PUBLIC void flipdev_vibro_off()
{
/* The ms timer: a timed buzz is over (R6.3). */
  hal_vibro(0);
}


/*===========================================================================*
 *				btn_int					     *
 *===========================================================================*/
PRIVATE int btn_int(irq)
int irq;
{
/* An edge on a button (T14b): take it now, then turn the edges off; the
 * ms timer samples while any is down, which also debounces.
 */
  gp_exti();			/* R6.4: PA7 shares EXTI9_5 with a button */
  if (ie.st != IE_OFF && ie.st != IE_PLAY && hal_ib_edge()) {
					/* R6.7: iButton line 14 */
	ib_edge();
	if (!hal_btn_pending()) return 1;	/* no button's edge too */
  }
  hal_btn_arm(0);
  last_buttons |= BTN_POLL;
  (void) btn_sample();
  mt_arm(MT_BUTTONS, BTN_MS);
  return 1;
}


/*===========================================================================*
 *				flipdev_btn				     *
 *===========================================================================*/
PUBLIC void flipdev_btn()
{
/* The ms timer, BTN_MS after an edge or the last sample: all up in two
 * samples in a row, and the edges interrupt again.
 */
  unsigned was = last_buttons & ~BTN_FLAGS, now;

  if ((now = btn_sample()) != 0 || was != 0) {
	fg_hold(now);
	ge_hold();
	mt_arm(MT_BUTTONS, BTN_MS);
	return;
  }
  last_buttons &= ~BTN_POLL;
  hal_btn_arm(1);
  if (hal_buttons() != 0) (void) btn_int(0);	/* pressed just now */
}


/*===========================================================================*
 *				btn_sample				     *
 *===========================================================================*/
PRIVATE unsigned btn_sample()
{
/* In an interrupt handler: sample the buttons, queue the changes, wake the
 * task if somebody is waiting.  Returns the buttons down.
 */
  unsigned now = hal_buttons(), b;
  unsigned flags = last_buttons & BTN_FLAGS;
  unsigned changed = (now ^ last_buttons) & ~BTN_FLAGS;

  if (changed == 0) return(now);
  k_input = uptime_irq();		/* no background flash work now */
  if ((changed & now & BTN_BACK) && !(flags & FG_KILL))	/* R4b.8 */
	flags = (flags & ~FG_STAMPS) | ((unsigned) k_input & 0xFF) << 8;
  /* R6.10: a gesture chord starts (exactly its buttons) or ends; the
   * hold counts from k_input, the change just now */
  if (!(flags & GE_OFF) && (ge_match(now) || ge_power(now, last_buttons)))
	flags |= GE_CHORD;
  else if (flags & GE_CHORD) {
	flags &= ~GE_CHORD;		/* cancelled: the LED back (task) */
	interrupt(PRINTER);
  }
  /* With the backlight off, a press only turns it on (owner): neither it
   * nor anything else reaches the apps until every button is up again.
   * Not in forced-off (R6.10: keys work in the dark), except the press
   * that wakes a blank LCD. */
  if (hal_bl_state() & (HAL_BL_OFF | HAL_BL_STEPS))
	interrupt(PRINTER);		/* the light back on, at once */
  if ((hal_bl_state() & HAL_BL_OFF) && (now & changed)
		&& (HAL_BL_MODE(hal_bl_state()) != 1
			|| bl_state(hal_bl_state()) == BL_SAVE))
	flags |= SWALLOW;
  if (flags & SWALLOW) {
	if (now == 0) flags &= ~SWALLOW;
	last_buttons = now | flags;
	return(now);
  }
  for (b = 1; b <= BTN_BACK; b <<= 1) {
	if (!(changed & b)) continue;
	if ((u8_t) (ev_head - ev_tail) < NEVENTS) {
		ev_key[ev_head % NEVENTS] = b;
		ev_down[ev_head % NEVENTS] = (now & b) != 0;
		if (now & b) LAT_EVENT(LE_BTN, b);
		ev_head++;
	}
  }
  last_buttons = now | flags;
  if (rd_waiting || (sel_wait & SEL_RD)) interrupt(PRINTER);
  return(now);
}


/*===========================================================================*
 *				reply					     *
 *===========================================================================*/
PRIVATE void reply(code, replyee, proc, status)
int code, replyee, proc, status;
{
  message m;

  m.m_type = code;
  m.REP_PROC_NR = proc;
  m.REP_STATUS = status;
  send(replyee, &m);
}


/*===========================================================================*
 *				flipdev_notice				     *
 *===========================================================================*/
PRIVATE void nt_text(s, y)
char *s;
int y;
{
  const unsigned char *g;
  int n = 0, x, row, col, px;

  while (s[n] != 0) n++;
  if (n > (LCD_W - 16) / 4) n = (LCD_W - 16) / 4;
  x = (LCD_W - n * 4) / 2;
  for (; n > 0; n--, s++, x += 4) {
	if (*s < ' ' || *s > '~') continue;
	g = font_4x6[*s - ' '];
	for (row = 0; row < 6; row++)
		for (col = 0, px = x; col < 4; col++, px++)
			if (g[row] & (0x80 >> col))
				fbuf[((y + row) >> 3) * LCD_W + px]
					|= 1 << ((y + row) & 7);
  }
}

PRIVATE void nt_box(l1, l2)
char *l1, *l2;
{
/* A framed box with two lines in the middle of the screen, into fbuf. */
  int x, y, edge;

  for (y = 17; y <= 46; y++)
	for (x = 4; x < LCD_W - 4; x++) {
		edge = y == 17 || y == 46 || x == 4 || x == LCD_W - 5;
		if (edge) fbuf[(y >> 3) * LCD_W + x] |= 1 << (y & 7);
		else fbuf[(y >> 3) * LCD_W + x] &= ~(1 << (y & 7));
	}
  nt_text(l1, 23);
  nt_text(l2, 34);
}

PUBLIC void flipdev_off_notice()
{
/* wreboot, before the power off: on USB the Flipper stays powered until the
 * cable goes, so the screen says so, over the boot screen (owner,
 * 2026-11-20): one sees the kernel is alive; Back held 1 s starts it again. */
  int r, i;

  if ((r = hal_charger_read(HAL_CHG_STATUS)) < 0 || (r >> 5) == 0) return;
  for (i = 0; i < FB_SIZE; i++) fbuf[i] = splash_bye_fb[i];
  nt_box("You can now unplug", "the USB cable");
  hal_lcd_flush(fbuf);
}


PRIVATE void nt_over()
{
/* N.6: while the card is out (or another one is in) the notice stays over
 * every frame, whoever draws it. */
  if ((nt_st & NT_KIND) == NT_OUT) nt_box("SD card removed", "Put it back");
  if ((nt_st & NT_KIND) == NT_OTHER)
	nt_box("Card not usable", "Put the original back");
}

PUBLIC void flipdev_notice(kind)
int kind;
{
/* From the disk task (N.6): NT_OTHER, another card or one that does not
 * answer: the notice stays until the card goes; 0, the card is back: the
 * notice goes, and "carrying on" shows until the app's next frame. */
  lock();			/* the tick changes NT_SEEN in the same byte */
  nt_st = (nt_st & ~NT_KIND) | (kind == NT_OTHER ? NT_OTHER | NT_NEW : 0);
  unlock();
  if (kind != NT_OTHER) {
	nt_box("SD card is back", "Carrying on");
	lc_dirty = TRUE;
  }
  k_input = get_uptime();		/* the light on, as for a key */
  interrupt(PRINTER);
}


/*===========================================================================*
 *				lcd_cons_putc				     *
 *===========================================================================*/
PUBLIC void lcd_cons_putc(c)
int c;
{
/* A console character, for the LCD if the console is shown there.  Escape
 * sequences (ESC [ ... letter) are skipped. */
  const unsigned char *g;
  int px, py, row, col;

  if (!lc_on) return;
  if (lc_esc) {
	if (lc_esc == 1) lc_esc = (c == '[') ? 2 : 0;
	else if (c >= 0x40 && c <= 0x7E) lc_esc = 0;
	return;
  }
  switch (c) {
  case 033:	lc_esc = 1; return;
  case '\r':	lc_x = 0; return;
  case '\n':	lc_newline(); break;
  case '\b':	if (lc_x > 0) lc_x--; return;
  case '\t':	c = ' '; /* one space: the screen is narrow */ /* FALLTHROUGH */
  default:
	if (c < ' ' || c > '~') return;
	if (lc_x >= LC_COLS) {
		lc_x = 0;
		lc_newline();
	}
	g = font_4x6[c - ' '];
	for (row = 0; row < 6; row++) {
		py = LC_Y0 + lc_y * 6 + row;
		for (col = 0; col < 4; col++) {
			px = LC_X0 + lc_x * 4 + col;
			if (g[row] & (0x80 >> col))
				fbuf[(py >> 3) * LCD_W + px] |= 1 << (py & 7);
			else
				fbuf[(py >> 3) * LCD_W + px] &= ~(1 << (py & 7));
		}
	}
	lc_x++;
  }
  lc_dirty = TRUE;
}


PRIVATE void lc_frame()
{
/* The console view's frame, and a line saying what it is, on the LCD only
 * (the USB host does not see it). */
  static const char hint[] = "USB console: waiting for text";
  const char *s;
  int i;

  for (i = 0; i < LCD_W; i++) {
	fbuf[i] |= 1;				/* top: y 0 */
	fbuf[(LCD_H / 8 - 1) * LCD_W + i] |= 0x80;	/* bottom: y 63 */
  }
  for (i = 0; i < LCD_H / 8; i++) {
	fbuf[i * LCD_W] = 0xFF;			/* left: x 0 */
	fbuf[i * LCD_W + LCD_W - 1] = 0xFF;	/* right */
  }
  for (s = hint; *s != 0; s++) lcd_cons_putc(*s);
  lcd_cons_putc('\r');
  lcd_cons_putc('\n');
}


PRIVATE void lc_newline()
{
/* Next line; at the bottom, move the text up by one row inside the frame
 * (the frame's pixels stay where they are). */
  unsigned long long colbits;
  int x, p;

  lc_x = 0;
  if (lc_y < LC_ROWS - 1) {
	lc_y++;
	return;
  }
  for (x = LC_X0; x < LC_X0 + LC_COLS * 4; x++) {
	colbits = 0;
	for (p = LCD_H / 8 - 1; p >= 0; p--)
		colbits = colbits << 8 | fbuf[p * LCD_W + x];
	colbits = (colbits & ~LC_TEXT) | ((colbits & LC_TEXT) >> 6 & LC_TEXT);
	for (p = 0; p < LCD_H / 8; p++) {
		fbuf[p * LCD_W + x] = colbits;
		colbits >>= 8;
	}
  }
}


/*===========================================================================*
 *				ir_rx_arm, ir_rx_end			     *
 *===========================================================================*/
PRIVATE int pulse_read(m_ptr, user, count, input)
message *m_ptr;
phys_bytes user;
int count, input;
{
/* /dev/ir and /dev/subghzraw: one frame that starts while the read waits,
 * timed by the pulse engine (R4b.7) straight into the reader's buffer;
 * it ends after a silence, or when the buffer is full. */
  if (count < 4) return(EINVAL);
  if (m_ptr->TTY_FLAGS & O_NONBLOCK) return(EAGAIN);  /* no frame kept */
  if (ir_rd || rs_on) return(EBUSY);	/* one reader at a time (TIM2) */
  if (as_proc != 0) return(EBUSY);	/* TIM2: an ADC stream's */
  if (input != 0 && tx_on) return(EBUSY);
  ir_caller = m_ptr->m_source;
  ir_proc = m_ptr->PROC_NR;
  ir_buf = user;				/* count bytes, checked */
  ir_count = count > 0x7FFC ? 0x7FFC : count & ~3;
  ir_started = ir_done = FALSE;
  ir_paused &= ~IR_PAUSED;
  pu_input = input;
  proc_addr(ir_proc)->p_physio = TRUE;	/* R4b.5: DMA into it */
  ir_rd = TRUE;			/* first: TIM2's interrupt is the
				 * transmitter's otherwise, and stops it */
  if (tx_on) ir_paused |= IR_PAUSED;	/* armed when it is out */
  else if (ir_rx_arm() < 0) {
	ir_rd = FALSE;
	proc_addr(ir_proc)->p_physio = FALSE;
	return(ENXIO);
  }
  return(SUSPEND);
}

PRIVATE int ir_ioctl(m_ptr)
message *m_ptr;
{
/* IRIOCSGAP (<minix/ir.h>): the silence that ends a received frame. */
  phys_bytes user;
  int ms;

  if (m_ptr->TTY_REQUEST != IRIOCSGAP) return(ENOTTY);
  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, sizeof(int));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&ms), (phys_bytes) sizeof(int));
  if (ms != 0 && (ms < 10 || ms > 250)) return(EINVAL);
  ir_paused = (ir_paused & IR_PAUSED) | (u8_t) (ms / 2 << 1);
  return(OK);
}

PRIVATE int ir_rx_arm()
{
/* The pulse engine (R4b.7) captures the reader's frame straight into its
 * buffer: the durations between edges, in us, by DMA. */
  if (hal_pulse_rx(pu_input, ir_buf, (unsigned) ir_count / 4,
		(pu_input ? SG_GAP_MS : IR_GAP_OF(ir_paused) != 0 ? IR_GAP_OF(ir_paused)
						: IR_GAP_MS) * 1000) < 0)
	return(-1);
  lock();
  pm_busy |= PM_PULSE;			/* TIM2 and DMA need the clocks */
  unlock();
  return(0);
}

PRIVATE void ir_rx_end(r)
int r;			/* OK: the frame is in; 1: cancelled (no reply);
			 * else an error for the reader */
{
  unsigned n = ir_count / 4, left = hal_pulse_left();

  /* Security review 2026-11-19, H3: a read cancelled before its capture
   * was armed (a held RFID read still settling) sees the counter of an
   * older transfer: never more than the buffer, and a cancelled read's
   * memory is not touched at all. */
  n = left > n ? 0 : n - left;
  if (pu_input == 3) {			/* iButton: durations, 16 bit */
	hal_ib_capt_stop();
	if (r == OK) {
		n = ib_durations(rf_durations(n));
		if (n == 0) r = ENODEV;		/* the line did not move */
	}
  } else if (pu_input == 2) {		/* RFID: timestamps, made durations */
	if (rf_held) hal_rfid_capture_stop();	/* the field stays up */
	else hal_rfid_stop();		/* the DMA first, then the memory */
	if (r == OK) n = rf_durations(n);
  } else hal_pulse_stop();
  lock();
  mt_arm(MT_PULSE, 0);			/* no poll after the frame */
  if (!rf_held) pm_busy &= ~PM_PULSE;	/* a held field still needs them */
  unlock();
  proc_addr(ir_proc)->p_physio = FALSE;
  ir_rd = FALSE;
  if (r != 1) reply(REVIVE, ir_caller, ir_proc, r != OK ? r
				: pu_input == 3 ? OK : (int) n * 4);
}


/*===========================================================================*
 *				rfid_read				     *
 *===========================================================================*/
/* /dev/rfid (R6.5): a read turns the 125 kHz field on and gets the times
 * between the changes of the tag's signal (the antenna's comparator), as
 * /dev/ir's durations, for RF_MS or until the buffer is full; then the
 * field goes off.  The level of the first one is not known (the decoder
 * tries both). */
#define RF_MS		500
#define RF_POLL_MS	20
/* A held read follows a T5577 command, whose field gaps leave the antenna's
 * envelope detector unsettled; the field stays up and the capture is armed
 * only after it recovers (stock T5577_READ_SETTLE_MS).  No busy wait: the
 * ms timer counts the delay out (R0.8b). */
#define RF_SETTLE_MS	450

PRIVATE int rfid_read(m_ptr, user, count)
message *m_ptr;
phys_bytes user;
int count;
{
  if (rs_on) {				/* R9.0.5: a stream's half */
	int r;

	if (rs_on != m_ptr->PROC_NR + 1) return(EBUSY);
	if (count < 4) return(EINVAL);
	/* The empty test and rs_wait under lock: a half that rs_int
	 * finished between them would not wake the reader (#332); it
	 * would wait for the next half and then get EOVERFLOW. */
	lock();
	if (rs_done == rs_got && !(m_ptr->TTY_FLAGS & O_NONBLOCK)) {
		if (rs_wait) { unlock(); return(EIO); }
		rs_wait = 1;
		unlock();
		ir_caller = m_ptr->m_source;
		ir_proc = m_ptr->PROC_NR;
		ir_buf = user;
		return(SUSPEND);
	}
	unlock();
	return(rs_take(user));		/* a half, EOVERFLOW or EAGAIN */
  }
  if (count < 8) return(EINVAL);
  if (ir_rd || tx_on || as_proc != 0) return(EBUSY);	/* TIM1, TIM2 */
  ir_caller = m_ptr->m_source;
  ir_proc = m_ptr->PROC_NR;
  ir_buf = user;
  ir_count = count > 0x7FFC ? 0x7FFC : count & ~3;
  ir_started = ir_done = FALSE;
  ir_paused &= ~IR_PAUSED;
  pu_input = 2;
  rf_polls = 0;
  rf_settle = rf_held ? (RF_SETTLE_MS / RF_POLL_MS) : 0;
  if (rf_held) hal_rfid_pull(0);	/* the read path: PA2 low before the
					 * settle, so the envelope settles low */
  proc_addr(ir_proc)->p_physio = TRUE;	/* R4b.5: DMA into it */
  ir_rd = TRUE;
  if (!rf_held && hal_rfid_read(ir_buf, (unsigned) ir_count / 4,
						rf_carrier) < 0) {
	ir_rd = FALSE;
	proc_addr(ir_proc)->p_physio = FALSE;
	return(ENXIO);
  }
  lock();
  pm_busy |= PM_PULSE;
  mt_arm(MT_PULSE, RF_POLL_MS);
  unlock();
  return(SUSPEND);
}

PUBLIC void flipdev_pulse_poll()
{
/* The ms timer (interrupt): a held read's field is settling, or the read's
 * buffer is full, or its time is up, or look again. */
  if (!ir_rd || ir_done) return;
  if (pu_input != 2 && pu_input != 3) {	/* /dev/ir, /dev/subghzraw */
	if (hal_pulse_left() == 0) {	/* the buffer is full: no gap */
		ir_done = TRUE;
		interrupt(PRINTER);
	} else mt_arm(MT_PULSE, PU_POLL_MS);
	return;
  }
  if (rf_settle) {			/* field up, capture not yet armed */
	if (--rf_settle == 0
	    && hal_rfid_capture(ir_buf, (unsigned) ir_count / 4) < 0) {
		ir_done = TRUE;
		interrupt(PRINTER);
		return;
	}
	mt_arm(MT_PULSE, RF_POLL_MS);
	return;
  }
  if (hal_pulse_left() == 0 || ++rf_polls >= (pu_input == 3 ? ib_pl
					: RF_MS / RF_POLL_MS)) {
	ir_done = TRUE;
	interrupt(PRINTER);
  } else mt_arm(MT_PULSE, RF_POLL_MS);
}

PRIVATE void rfid_tx_off()
{
/* A T5577 write is over: the field off, the transmitter the IR LED's. */
  hal_rfid_stop();
  hal_ir_target(0);
  tx_rfid = FALSE;
}

/*===========================================================================*
 *				rfid_field_off				     *
 *===========================================================================*/
PRIVATE void rfid_field_off()
{
/* R6.5 part 3: drop a field held up by RFIDIOCFIELD (ioctl, close or a
 * cancel).  Any capture in flight is ended first. */
  if (ir_rd && pu_input == 2) ir_rx_end(1);	/* cancel the capture */
  hal_rfid_field(0);
  rf_held = FALSE;
  lock();
  pm_busy &= ~PM_PULSE;			/* Stop2 again, also after a close */
  unlock();
}

/*===========================================================================*
 *				nfc_ioctl				     *
 *===========================================================================*/
PRIVATE __attribute__((noinline)) int nfc_ioctl(m_ptr)
message *m_ptr;
{
/* /dev/nfc (#390, R13.1, <minix/nfc.h>): the ST25R3916 as an NFC-A poller,
 * or as a card (#682, R13.2).  No state here: the chip's own
 * (hal_nfc_active, hal_nfc_listening).  The frames go between the chip's
 * FIFO and the caller's buffers, nothing is copied in between.  Exclusive
 * with the 125 kHz RFID and the IR/pulse engine in use, and with the
 * Sub-GHz radio (SPI1; hal_nfc_start says so).  noinline: io and ls stay
 * off the device task's frame. */
  struct nfc_xfer_io io;
  struct nfc_listen ls;
  phys_bytes user, tx = 0, rx = 0;
  unsigned rb;
  int v, r;

  switch (m_ptr->TTY_REQUEST) {
  case NFCIOCFEAT:
  case NFCIOCPOLL:
#if LATTRACE			/* no listener in the latency build */
	if (m_ptr->TTY_REQUEST == NFCIOCFEAT) v = NFC_TECH_A;
#else
	if (m_ptr->TTY_REQUEST == NFCIOCFEAT) v = NFC_TECH_A | NFC_CAN_LISTEN;
#endif
	else {
		if (!hal_nfc_active()) return(EIO);
		if (hal_nfc_listening()) return(EBUSY);
		v = hal_nfc_reqa((u32_t *) 0, 0) >= 0 ? NFC_TECH_A : 0;
	}
	user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(v));
	if (user == 0) return(EFAULT);
	phys_copy(vir2phys(&v), user, (phys_bytes) sizeof(v));
	return(OK);
  case NFCIOCFIELD:
	user = numap_src(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(v));
	if (user == 0) return(EFAULT);
	phys_copy(user, vir2phys(&v), (phys_bytes) sizeof(v));
	if (v != 0 && !(v & NFC_TECH_A)) return(ENOTTY);
	pm_busy &= ~PM_NFC;		/* listening ends here (#682) */
	if (v == 0) {
		if (hal_nfc_active()) hal_nfc_stop();
		return(OK);
	}
	if (hal_nfc_listening()) hal_nfc_stop();	/* a card before */
	if (hal_nfc_active()) return(OK);
	if ((r = nfc_up()) != OK) return(r);
	hal_nfc_mode_a();
	hal_nfc_field(1);
	return(OK);
  case NFCIOCLISTEN:			/* #682: a card; read/write carry
					 * the frames after SELECT */
#if LATTRACE	/* no room for the listener in the latency build (NFCIOCFEAT
		 * does not report NFC_CAN_LISTEN there either) */
	return(ENOTTY);
#else
	user = numap_src(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(ls));
	if (user == 0) return(EFAULT);
	phys_copy(user, vir2phys(&ls), (phys_bytes) sizeof(ls));
	if (hal_nfc_active()) hal_nfc_stop();	/* a poller, or another card */
	pm_busy &= ~PM_NFC;
	if (ls.uid_len == 0) return(OK);
	if (ls.tech != NFC_TECH_A) return(ENOTTY);
	if (ls.uid_len != 4 && ls.uid_len != 7) return(EINVAL);
	if ((r = nfc_up()) != OK) return(r);
	hal_nfc_listen(ls.uid, ls.uid_len, ls.atqa, ls.sak);
	return(OK);
#endif
  case NFCIOCXFER:
	if (!hal_nfc_active()) return(EIO);
	user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(io));
	if (user == 0) return(EFAULT);
	phys_copy(user, vir2phys(&io), (phys_bytes) sizeof(io));
	if (io.tx_bits == 0 || io.tx_bits > 512 * 8 || io.rx_bits > 512 * 8)
		return(EINVAL);
	tx = numap_src(m_ptr->PROC_NR, (vir_bytes) io.tx,
					(vir_bytes) ((io.tx_bits + 7) / 8));
	if (tx == 0) return(EFAULT);
#if !LATTRACE
	if (hal_nfc_listening()) {	/* a card's answer: send only */
		r = hal_nfc_ltx((u8_t *) tx, io.tx_bits,
					(io.flags & NFC_XF_CRC_TX) != 0);
		if (r != -3 && r != -4)	/* it went as far as TRANSMIT: */
			pm_busy &= ~PM_NFC;	/* the receiver is on again */
		if (r < 0) return(EIO);
		io.rx_bits = 0;
		phys_copy(vir2phys(&io), user, (phys_bytes) sizeof(io));
		return(OK);
	}
#endif
	if (!(io.flags & NFC_XF_NO_RX)) {
		if (io.rx_bits < 8) return(EINVAL);
		rx = numap(m_ptr->PROC_NR, (vir_bytes) io.rx,
					(vir_bytes) ((io.rx_bits + 7) / 8));
		if (rx == 0) return(EFAULT);
	}
	r = hal_nfc_xfer((u8_t *) tx, io.tx_bits, (u8_t *) rx, io.rx_bits,
						&rb, io.fwt, io.flags);
	if (r < 0) return(r == -1 ? ETIMEDOUT : r == -3 ? EOVERFLOW
						: r == -4 ? ENOTTY : EIO);
	io.rx_bits = rb;
	phys_copy(vir2phys(&io), user, (phys_bytes) sizeof(io));
	return(OK);
  }
  return(ENOTTY);		/* transparent: a later step */
}

/*===========================================================================*
 *				nfc_up					     *
 *===========================================================================*/
PRIVATE int nfc_up()
{
/* The ST25R3916 on, for a poller or a card: OK, EBUSY or EIO. */
  int r;

  if (ir_rd || tx_on || rs_on || rf_held || rf_emu != 0) return(EBUSY);
  if (sg_state & SG_ON) return(EBUSY);	/* SPI1 is the CC1101's */
  if ((r = hal_nfc_start((unsigned *) 0)) < 0)
	return(r == -3 ? EBUSY : EIO);
  return(OK);
}

#if !LATTRACE
/*===========================================================================*
 *				nfc_rw					     *
 *===========================================================================*/
PRIVATE int nfc_rw(m_ptr, user, count)
message *m_ptr;
phys_bytes user;
int count;
{
/* /dev/nfc as a card (#682, <minix/nfc.h>): a read is the reader's next
 * frame, its CRC checked and removed; polled (a later step wakes on the
 * chip's IRQ line), so it waits NFC_LISTEN_MS at most and then says
 * EAGAIN.  0: the reader went (its field off, a HLTA, a new poll); the
 * chip answers the next anticollision by itself.  A write is the answer,
 * the CRC added (NFCIOCXFER sends one without, or a part byte). */
  int r, open;

  if (m_ptr->m_type == DEV_WRITE) {
	r = hal_nfc_ltx((u8_t *) user, (unsigned) count * 8, 1);
	if (r != -3 && r != -4)		/* it went as far as TRANSMIT */
		pm_busy &= ~PM_NFC;	/* (refused: the next read unmasks) */
	return(r == 0 ? count : EIO);
  }
  open = (pm_busy & PM_NFC) != 0;	/* the last frame had no answer */
  pm_busy &= ~PM_NFC;
  r = hal_nfc_lrx((u8_t *) user, (unsigned) count, NFC_LISTEN_MS, open);
  if (r > 0) pm_busy |= PM_NFC;		/* until write() answers it */
  return(r >= 0 ? r : EAGAIN);
}
#endif /* !LATTRACE */


/*===========================================================================*
 *				rfid_ioctl				     *
 *===========================================================================*/
PRIVATE int rfid_ioctl(m_ptr)
message *m_ptr;
{
/* /dev/rfid (R6.5, <minix/rfid.h>): hold the 125 kHz field up across a
 * T5577 command and its reply, or drop it. */
  phys_bytes user;
  int on;

  if (m_ptr->TTY_REQUEST == RFIDIOCEMU) return(rfid_emu_start(m_ptr));
  if (m_ptr->TTY_REQUEST == RFIDIOCSTREAM) return(rs_start(m_ptr, 0));
  if (m_ptr->TTY_REQUEST == RFIDIOCEMURUN) return(er_start(m_ptr));
  if (m_ptr->TTY_REQUEST == RFIDIOCCARRIER) {	/* R9.0.4 */
	user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(on));
	if (user == 0) return(EFAULT);
	phys_copy(user, vir2phys(&on), (phys_bytes) sizeof(on));
	if (on < RFID_CARRIER_125 || on > RFID_CARRIER_134) return(EINVAL);
	rf_carrier = on;		/* for the next read */
	return(OK);
  }
  if (m_ptr->TTY_REQUEST != RFIDIOCFIELD) return(ENOTTY);
  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, (vir_bytes) sizeof(on));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&on), (phys_bytes) sizeof(on));
  if (on) {
	if (rf_held) return(OK);		/* already ours */
	if (ir_rd || tx_on || as_proc != 0 || rf_emu != 0 || rs_on)
		return(EBUSY);			/* TIM1, TIM2 */
	hal_rfid_field(1);
	rf_held = TRUE;
	lock();
	pm_busy |= PM_PULSE;			/* the carrier needs the clocks */
	unlock();
  } else if (rf_held) {
	if (tx_on || (ir_rd && pu_input == 2)) return(EBUSY);	/* in flight */
	rfid_field_off();
  }
  return(OK);
}

/*===========================================================================*
 *				er_start				     *
 *===========================================================================*/
PRIVATE int er_start(m_ptr)
message *m_ptr;
{
/* RFIDIOCEMURUN (R9.0.6): emulate a long frame from a run list.  The DMA
 * plays the ring at the reader's clock as RFIDIOCEMU does; each half is
 * refilled from the runs in the interrupt after it has been played. */
  struct rfid_emu_runs q;
  struct rfid_emu_run *ru;
  phys_bytes user, runs, ring;
  unsigned k;

  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(q));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&q), (phys_bytes) sizeof(q));
  if (q.nruns < 1 || q.nruns > 512 || q.ring_n < 16 || q.ring_n > 512
						|| (q.ring_n & 1))
	return(EINVAL);
  if (rf_emu != 0) return(EBUSY);		/* one tag at a time */
  if (ir_rd || tx_on || as_proc != 0 || rf_held || rs_on) return(EBUSY);
  runs = numap(m_ptr->PROC_NR, (vir_bytes) q.runs,
		(vir_bytes) q.nruns * sizeof(struct rfid_emu_run));
  ring = numap(m_ptr->PROC_NR, (vir_bytes) q.ring, (vir_bytes) q.ring_n * 8);
  if (runs == 0 || ring == 0) return(EFAULT);
  ru = (struct rfid_emu_run *) runs;	/* privileged, flat map */
  for (k = 0; k < q.nruns; k++)
	if (ru[k].count == 0 || ru[k].period_m1 == 0
				|| ru[k].pulse > ru[k].period_m1 + 1)
		return(EINVAL);
  proc_addr(m_ptr->PROC_NR)->p_physio = TRUE;	/* the DMA and we read it */
  er_runs = runs;
  er_ring = ring;
  er_nruns = q.nruns;
  er_n = q.ring_n;
  er_i = 0;
  er_left = ru[0].count;
  er_fill(0);
  er_fill(1);
  if (hal_rfid_emulate(ring, ring + (phys_bytes) q.ring_n * 4,
				q.ring_n | HAL_RFID_REFILL) < 0) {
	er_runs = 0;
	proc_addr(m_ptr->PROC_NR)->p_physio = FALSE;
	return(ENXIO);
  }
  rf_emu = m_ptr->PROC_NR + 1;
  lock();
  pm_busy |= PM_PULSE;			/* the timer and DMA need the clocks */
  unlock();
  return(OK);
}


/*===========================================================================*
 *				er_fill					     *
 *===========================================================================*/
PRIVATE void er_fill(half)
int half;
{
/* One half of the emulation ring from the runs (in the DMA interrupt, or
 * before the start): er_n / 2 pairs, so its time is bounded and small. */
  struct rfid_emu_run *ru = (struct rfid_emu_run *) er_runs;
  u32_t *dur = (u32_t *) er_ring, *pul = dur + er_n;
  unsigned i = half ? er_n / 2 : 0, end = i + er_n / 2;

  for (; i < end; i++) {
	if (er_left == 0) {
		if (++er_i >= er_nruns) er_i = 0;
		er_left = ru[er_i].count;
	}
	dur[i] = ru[er_i].period_m1;
	pul[i] = ru[er_i].pulse;
	er_left--;
  }
}


/*===========================================================================*
 *				rs_start				     *
 *===========================================================================*/
PRIVATE int rs_start(m_ptr, sg)
message *m_ptr;
int sg;			/* 1: /dev/subghzraw's (#302), else the 125 kHz field's */
{
/* RFIDIOCSTREAM (R9.0.5): the field on, the comparator's edges into the
 * caller's ring by circular DMA, an interrupt at each half (rs_int counts
 * them).  No CPU work per edge.  words 0 stops it. */
  struct rfid_stream st;
  phys_bytes user, ring;
  int lvl;

  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(st));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&st), (phys_bytes) sizeof(st));
  if (st.words == 0) {				/* stop */
	if (rs_on == m_ptr->PROC_NR + 1) rs_stop();
	return(OK);
  }
  if (st.words < 64 || st.words > 65534 || (st.words & 1)) return(EINVAL);
  if (rs_on != 0 || ir_rd || tx_on || as_proc != 0 || rf_held || rf_emu != 0)
	return(EBUSY);				/* TIM1, TIM2, the DMA */
  ring = numap(m_ptr->PROC_NR, (vir_bytes) st.ring, (vir_bytes) st.words * 4);
  if (ring == 0) return(EFAULT);
  proc_addr(m_ptr->PROC_NR)->p_physio = TRUE;	/* the DMA writes it */
  rs_done = rs_got = rs_wait = 0;
  if ((lvl = sg ? hal_subghz_stream(ring, st.words)
	: hal_rfid_read(ring, st.words, rf_carrier | HAL_RFID_STREAM)) < 0) {
	proc_addr(m_ptr->PROC_NR)->p_physio = FALSE;
	return(ENXIO);
  }
  st.level = lvl;			/* (the RAW files need the polarity) */
  phys_copy(vir2phys(&st), user, (phys_bytes) sizeof(st));
  rs_on = m_ptr->PROC_NR + 1;
  lock();
  pm_busy |= PM_PULSE;			/* the timers and the DMA need clocks */
  unlock();
  return(OK);
}


/*===========================================================================*
 *				rs_stop					     *
 *===========================================================================*/
PRIVATE void rs_stop()
{
/* The stream ends (words 0, close, exit): the DMA first, then the memory
 * is the process's own again. */
  hal_rfid_stop();
  proc_addr(rs_on - 1)->p_physio = FALSE;
  if (rs_wait) {			/* (its own read; not reachable now) */
	rs_wait = 0;
	reply(REVIVE, ir_caller, ir_proc, EINTR);
  }
  rs_on = 0;
  lock();
  pm_busy &= ~PM_PULSE;
  unlock();
}


/*===========================================================================*
 *				rs_take					     *
 *===========================================================================*/
PRIVATE int rs_take(user)
phys_bytes user;
{
/* The next full half for a read: 4 bytes, its number, or EAGAIN (none
 * yet), or EOVERFLOW once if the reader is more than a half behind. */
  u8_t d = (u8_t) (rs_done - rs_got);
  u32_t h;

  if (d == 0) return(EAGAIN);
  if (d > 1) {
	rs_got = rs_done;		/* skip what was overwritten */
	return(EOVERFLOW);
  }
  h = rs_got & 1;
  rs_got++;
  phys_copy(vir2phys(&h), user, (phys_bytes) 4);
  return(4);
}


/*===========================================================================*
 *				rs_int					     *
 *===========================================================================*/
PRIVATE int rs_int(irq)
int irq;
{
/* The stream's DMA: a half (or both, if late) of the ring is full. */
  unsigned k = hal_rfid_stream_ack();

  if (rs_on == 0) return(1);
  rs_done += (k & 1) + (k >> 1 & 1);
  if (rs_wait || (sel_wait & SEL_RFID)) interrupt(PRINTER);
  return(1);
}


/*===========================================================================*
 *				rfid_emu_start				     *
 *===========================================================================*/
PRIVATE int rfid_emu_start(m_ptr)
message *m_ptr;
{
/* RFIDIOCEMU (R6.5 part 4): load the antenna in step with a reader's own
 * carrier, from the caller's pattern, until it asks to stop (n = 0), closes
 * or is cancelled.  Nothing runs on the CPU meanwhile: the reader's field
 * clocks the timer and the DMA walks the pattern (hal_rfid_emulate).  The
 * two buffers stay the caller's, pinned while this runs (R4b.5). */
  struct rfid_emu e;
  phys_bytes user, dur, pulse;

  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS,
						(vir_bytes) sizeof(e));
  if (user == 0) return(EFAULT);
  phys_copy(user, vir2phys(&e), (phys_bytes) sizeof(e));
  if (e.n == 0) {				/* stop */
	if (rf_emu == m_ptr->PROC_NR + 1) rfid_emu_off();
	return(OK);
  }
  if (e.n > 512) return(EINVAL);
  if (rf_emu != 0) return(EBUSY);		/* one tag at a time */
  if (ir_rd || tx_on || as_proc != 0 || rf_held || rs_on)
	return(EBUSY);				/* TIM2 */
  dur = numap(m_ptr->PROC_NR, (vir_bytes) e.dur, (vir_bytes) (e.n * 4));
  pulse = numap(m_ptr->PROC_NR, (vir_bytes) e.pulse, (vir_bytes) (e.n * 4));
  if (dur == 0 || pulse == 0) return(EFAULT);
  proc_addr(m_ptr->PROC_NR)->p_physio = TRUE;	/* the DMA reads them */
  if (hal_rfid_emulate(dur, pulse, e.n) < 0) {
	proc_addr(m_ptr->PROC_NR)->p_physio = FALSE;
	return(ENXIO);
  }
  rf_emu = m_ptr->PROC_NR + 1;
  lock();
  pm_busy |= PM_PULSE;			/* the timer and DMA need the clocks */
  unlock();
  return(OK);
}

/*===========================================================================*
 *				rfid_emu_off				     *
 *===========================================================================*/
PRIVATE void rfid_emu_off()
{
/* Stop emulating and let the pattern's memory go (and Stop2 in again). */
  int pr;

  er_runs = 0;				/* R9.0.6: no more refills */

  if (rf_emu == 0) return;
  hal_rfid_emulate_stop();
  pr = rf_emu - 1;
  rf_emu = 0;
  proc_addr(pr)->p_physio = FALSE;
  lock();
  pm_busy &= ~PM_PULSE;
  unlock();
}

PRIVATE unsigned rf_durations(n)
unsigned n;			/* timestamps in the reader's buffer */
{
/* Durations between them, in place: n - 1 of them. */
  u32_t t[16], prev = 0;
  unsigned i, k, j;

  if (n < 2) return(0);
  phys_copy(ir_buf, vir2phys(&prev), (phys_bytes) 4);
  for (i = 1; i < n; i += k) {
	k = n - i < 16 ? n - i : 16;
	phys_copy(ir_buf + i * 4, vir2phys(t), (phys_bytes) k * 4);
	for (j = 0; j < k; j++) {
		u32_t cur = t[j];

		t[j] = cur - prev;
		prev = cur;
	}
	phys_copy(vir2phys(t), ir_buf + (i - 1) * 4, (phys_bytes) k * 4);
  }
  return(n - 1);
}


/*===========================================================================*
 *				ib_durations				     *
 *===========================================================================*/
PRIVATE unsigned ib_durations(n)
unsigned n;			/* 32-bit durations in the reader's buffer */
{
/* IBIOCCAPT on the Flipper: the durations rf_durations made, as 16-bit
 * (65535 at most), in place (each is written before the next is read), and
 * the caller's struct told how many there are and the first level. */
  u32_t t[16];
  u16_t w[16];
  struct ib_capt q;
  unsigned i, k, j;

  for (i = 0; i < n; i += k) {
	k = n - i < 16 ? n - i : 16;
	phys_copy(ir_buf + (phys_bytes) i * 4, vir2phys(t), (phys_bytes) k * 4);
	for (j = 0; j < k; j++) w[j] = t[j] > 65535UL ? 65535 : (u16_t) t[j];
	phys_copy(vir2phys(w), ir_buf + (phys_bytes) i * 2, (phys_bytes) k * 2);
  }
  if (n > 0) {
	phys_copy(ib_q, vir2phys(&q), (phys_bytes) sizeof(q));
	q.got = n;
	q.level = ib_lv;
	phys_copy(vir2phys(&q), ib_q, (phys_bytes) sizeof(q));
  }
  return(n);
}


/*===========================================================================*
 *				ir_write				     *
 *===========================================================================*/
PRIVATE int ir_write(m_ptr, user, count)
message *m_ptr;
phys_bytes user;
int count;
{
/* Check the frame, fill the transmit ring and start the pulse engine; the
 * writer waits (SUSPEND) and is revived when the last space is over. */
  u32_t d[16], hz = IR_HZ, duty = IR_DUTY, first_us, next_us;
  int i, j, k, n, first = 0;

  if (hal_ir_tx_irq() < 0) return(ENXIO);
  if (count % 4 != 0 || count == 0) return(EINVAL);
  if (tx_on) return(EIO);			/* one frame at a time */
  if (ir_rd && (ir_started || pu_input != 0))
	return(EBUSY);				/* TIM2 takes a frame in */
  if (as_proc != 0 || rs_on) return(EBUSY);	/* TIM2: a stream's */
  if (sp_waiting) return(EBUSY);		/* sbuf: the speaker's */
  if (pcm_on) pcm_stop();
  n = count / 4;
  if (n > IR_TX_MAX + 1) return(EINVAL);
  for (i = 0; i < n; i += 16) {			/* check everything first */
	k = n - i < 16 ? n - i : 16;
	phys_copy(user + i * 4, vir2phys(d), (phys_bytes) k * 4);
	for (j = 0; j < k; j++) {
		if (i + j == 0 && (d[0] & IR_FREQ_FLAG)) {
			if (tx_rfid) return(EINVAL);	/* 125 kHz, fixed */
			hz = d[0] & 0xFFFFF;
			duty = (d[0] >> 20) & 0x7F;
			if (duty == 0) duty = IR_DUTY;
			if (hz < 10000 || hz > 60000 || duty > 90)
				return(EINVAL);
			first = 1;
		} else if (d[j] == 0 || d[j] > 1000000)
			return(EINVAL);		/* 0, or over a second */
	}
  }
  if ((n - first) % 2 == 0 || n - first > IR_TX_MAX) return(EINVAL);

  tx_caller = m_ptr->m_source;
  tx_proc = m_ptr->PROC_NR;
  tx_vir = (vir_bytes) m_ptr->ADDRESS + first * 4;
  tx_count = count;
  tx_total = n - first;
  tx_fetch = 0;
  tx_h = tx_t = 0;
  tx_done = tx_err = FALSE;
  tx_on = TRUE;
  ir_fill();
  if (tx_h == tx_t) {
	tx_on = FALSE;
	return(EFAULT);
  }
  if (tx_rfid) {				/* R6.5: the 125 kHz field */
	hz = 125000;
	duty = 50;
  }
  hal_ir_target(tx_rfid);
  if (tx_rfid != 2) hal_ir_freq(hz, duty);	/* 2: the CC1101 modulates */
  first_us = IR_DEC(ir_txq[tx_t % IR_TXQ]);
  tx_t++;
  next_us = first_us;
  if (tx_total > 1) {
	next_us = IR_DEC(ir_txq[tx_t % IR_TXQ]);
	tx_t++;
  }
  if (ir_rd && !(ir_paused & IR_PAUSED)) {	/* the reader waits: TIM2 is ours */
	hal_pulse_stop();
	ir_paused |= IR_PAUSED;
  }
  tx_seg = 1;
  hal_ir_carrier(1);				/* the first mark */
  hal_ir_tx_start(first_us, next_us);
  return(SUSPEND);
}


/*===========================================================================*
 *				ir_fill					     *
 *===========================================================================*/
PRIVATE void ir_fill()
{
/* Top up the transmit ring from the writer (its image may have moved:
 * numap every time). */
  phys_bytes user;
  u32_t d;

  while (tx_fetch < tx_total && RING_N(tx_h, tx_t) < IR_TXQ) {
	if ((user = numap(tx_proc, tx_vir + tx_fetch * 4, (vir_bytes) 4)) == 0)
		break;
	phys_copy(user, vir2phys(&d), (phys_bytes) 4);
	ir_txq[tx_h % IR_TXQ] = IR_ENC(d);
	tx_h++;
	tx_fetch++;
  }
}


/*===========================================================================*
 *				ir_tx_int				     *
 *===========================================================================*/
PRIVATE int ir_tx_int(irq)
int irq;
{
/* TIM2: a mark or space is over, the next one (already loaded) starts
 * now; or, receiving, the pulse engine's capture (R4b.7).  Also the RFID
 * stream's DMA vector (R9.0.5): one handler, one slot. */
  int update;

  if (irq == hal_ib_play_irq()) {	/* Cyfral, Metakom: the next level */
	hal_ib_play_step();
	return(1);
  }
  if (irq == hal_rfid_stream_irq()) return(rs_int(irq));
  if (irq == hal_pcm_irq()) {
	if (pcm_on) pcm_turn();
	return(1);
  }
  if (irq == hal_rfid_emu_irq() && tx_on && tx_rfid == 2) {
	/* Sub-GHz by DMA: the last duration is in; its end is the next
	 * update interrupt, which the code below takes as the frame's end */
	if (hal_subghz_tx_last()) tx_seg = tx_total;
	return(1);
  }
  if (irq == hal_rfid_emu_irq()) {	/* R9.0.6: a half played: refill */
	unsigned k = hal_rfid_emu_ack();

	if (er_runs != 0) {
		if (k & 1) er_fill(0);
		if (k & 2) er_fill(1);
	}
	return(1);
  }

  if (ir_rd && !tx_on) {
	int f = hal_pulse_ack();

	if (f & HAL_PULSE_START) {
		ir_started = TRUE;
		/* a frame with no silence (a receiver's noise, a long
		 * transmission) fills the buffer: the poll ends it */
		mt_arm(MT_PULSE, PU_POLL_MS);
	}
	if ((f & HAL_PULSE_GAP) && ir_started) {
		ir_done = TRUE;
		interrupt(PRINTER);
	}
	return 1;
  }
  update = hal_ir_tx_ack();

  if (!tx_on || tx_done) {			/* nothing to send: off */
	hal_ir_tx_stop();
	return 1;
  }
  if (!update) return 1;			/* not the timer's update */
  if (tx_seg >= tx_total) {			/* the last one ended */
	if (rf_held) {			/* keep the field up for the reply */
		hal_ir_tx_stop();	/* the tx timer only, not the carrier */
		hal_ir_carrier(1);	/* the 125 kHz field, continuous */
	} else
		ir_stop_tx();
	tx_done = TRUE;
	interrupt(PRINTER);
	return 1;
  }
  hal_ir_carrier((tx_seg & 1) == 0);		/* even: mark */
  tx_seg++;
  if (tx_seg < tx_total) {			/* load the one after */
	if (tx_t == tx_h) {			/* the task was too slow */
		ir_stop_tx();
		tx_err = tx_done = TRUE;
		interrupt(PRINTER);
		return 1;
	}
	hal_ir_tx_next(IR_DEC(ir_txq[tx_t % IR_TXQ]));
	tx_t++;
	/* a quarter gone: refill, so that the task may come up to 48
	 * durations late (an SD piece, other tasks: R0.8b) */
	if (RING_N(tx_h, tx_t) == IR_TXQ * 3 / 4 && tx_fetch < tx_total)
		interrupt(PRINTER);
  }
  return 1;
}


/*===========================================================================*
 *				ir_busy					     *
 *===========================================================================*/
PUBLIC int ir_busy()
{
/* A frame is going out: no background flash work now (system.c). */
  return tx_on;
}


/*===========================================================================*
 *				ir_stop_tx				     *
 *===========================================================================*/
PRIVATE void ir_stop_tx()
{
  hal_ir_tx_stop();
  hal_ir_carrier(0);
}
