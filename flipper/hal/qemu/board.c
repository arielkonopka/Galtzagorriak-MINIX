/* QEMU "mps2-an386" board: Cortex-M4, CMSDK UART0, no LCD or buttons.
 *
 * The LCD is emulated by dumping the framebuffer as ASCII art to the UART
 * when hal_lcd_flush() is called, so display code can be tested headless.
 * There are no buttons; test code may set them (hal_buttons_fake). */
#include <stdint.h>
#include <string.h>
#include "hal.h"

#define CPU_HZ		25000000u	/* MPS2 FPGA system clock */

#define UART0_BASE	0x40004000u
#define UART_DATA	(*(volatile uint32_t *) (UART0_BASE + 0x00))
#define UART_STATE	(*(volatile uint32_t *) (UART0_BASE + 0x04))
#define UART_CTRL	(*(volatile uint32_t *) (UART0_BASE + 0x08))
#define UART_INT	(*(volatile uint32_t *) (UART0_BASE + 0x0C))
#define UART_BAUDDIV	(*(volatile uint32_t *) (UART0_BASE + 0x10))
#define CTRL_RXINT	0x8
#define INT_RX		0x2
#define UART0_RX_IRQ	0		/* mps2-an385/386 interrupt map */
#define STATE_TXFULL	0x1
#define STATE_RXFULL	0x2

#define SYST_CSR	(*(volatile uint32_t *) 0xE000E010)
#define SYST_RVR	(*(volatile uint32_t *) 0xE000E014)
#define SYST_CVR	(*(volatile uint32_t *) 0xE000E018)
#define SYST_SHPR3	(*(volatile uint32_t *) 0xE000ED20)	/* SysTick: 31:24 */

volatile uint32_t hal_ms;
void (*hal_tick_hook)(void);
unsigned qemu_fake_buttons;

const char *hal_board_name(void) { return "QEMU mps2-an386 (Cortex-M4)"; }
uint32_t hal_cpu_hz(void) { return CPU_HZ; }

__attribute__((weak)) void SysTick_Handler(void)
{
	hal_ms++;
	if (hal_tick_hook) hal_tick_hook();
}

static void mt_init(void);
void hal_flash_seed(void);

void hal_init(void)
{
	UART_BAUDDIV = CPU_HZ / 115200;
	UART_CTRL = 0x3;		/* TX and RX enable */
	mt_init();
	hal_flash_seed();		/* test runs: the base set in flash */

	/* Lowest priority first, like CMSIS SysTick_Config() on the Flipper:
	 * the kernel's cstart() runs this with only BASEPRI masking, and a
	 * tick at priority 0 before it stops SysTick again entered the kernel
	 * with proc_ptr == NULL (zeroed the vectors, lockup).  QEMU's SysTick
	 * runs on host time, so a busy host hit that window (powercut in CI). */
	SYST_SHPR3 = (SYST_SHPR3 & 0x00FFFFFFu) | 0xFF000000u;
	SYST_RVR = CPU_HZ / 1000 - 1;
	SYST_CVR = 0;
	SYST_CSR = 0x7;			/* CPU clock, interrupt, enable */
}

void hal_delay_ms(uint32_t ms)
{
	uint32_t start = hal_ms;

	while (hal_ms - start < ms)
		__asm volatile ("wfi");
}

void hal_uart_putc(int c)
{
	while (UART_STATE & STATE_TXFULL) ;
	UART_DATA = (uint8_t) c;
}

int hal_uart_getc(void)
{
	UART_INT = INT_RX;		/* acknowledge the receive interrupt */
	if (!(UART_STATE & STATE_RXFULL)) return -1;
	return UART_DATA & 0xFF;
}

int hal_uart_irq(void)
{
	return UART0_RX_IRQ;
}

void hal_uart_rx_irq(int on)
{
	if (on) {
		UART_CTRL |= CTRL_RXINT;
	} else {
		UART_CTRL &= ~CTRL_RXINT;
		UART_INT = INT_RX;	/* the CMSDK UART keeps a raised
					 * interrupt until it is cleared */
	}
}

/* The MTP test line (spec R10.4, T29a): CMSDK UART1 at 0x40005000, RX
 * interrupt 2 (mps2-an385/386 map), QEMU's second -serial.  QEMU holds
 * one received byte in the UART and gives the next only after it is
 * read, so nothing is lost while the kernel's ring is full. */
#define LINE_BASE	0x40005000u
#define LINE(o)		(*(volatile uint32_t *) (LINE_BASE + (o)))
#define LINE_RX_IRQ	2

void hal_line_init(void)
{
	LINE(0x10) = CPU_HZ / 115200;
	LINE(0x08) = 0x3 | CTRL_RXINT;	/* TX, RX, the RX interrupt */
}

int hal_line_irq(void)
{
	return LINE_RX_IRQ;
}

int hal_line_getc(void)
{
	LINE(0x0C) = INT_RX;
	if (!(LINE(0x04) & STATE_RXFULL)) return -1;
	return LINE(0x00) & 0xFF;
}

int hal_line_write(const uint8_t *p, unsigned n)
{
	unsigned i;

	for (i = 0; i < n; i++) {
		while (LINE(0x04) & STATE_TXFULL) ;
		LINE(0x00) = p[i];
	}
	return (int) n;
}

int hal_line_room(void) { return 1; }
void hal_line_open(void) { }

void hal_line_rx_irq(int on)
{
	if (on) {
		LINE(0x08) |= CTRL_RXINT;
	} else {
		LINE(0x08) &= ~CTRL_RXINT;
		LINE(0x0C) = INT_RX;
	}
}

void hal_charge_mode(void) { }

int hal_nfc_start(unsigned *mv) { (void) mv; return -1; }
void hal_nfc_mode_a(void) { }
void hal_nfc_field(int on) { (void) on; }
int hal_nfc_reqa(uint32_t *seen, int wupa) { (void) seen; (void) wupa; return -1; }
void hal_nfc_stop(void) { }
int hal_nfc_active(void) { return 0; }
void hal_nfc_listen(const uint8_t *uid, unsigned uid_len,
	const uint8_t *atqa, unsigned sak)
{
	(void) uid; (void) uid_len; (void) atqa; (void) sak;
}
int hal_nfc_listening(void) { return 0; }
int hal_nfc_lrx(uint8_t *rx, unsigned room, unsigned ms, int unmask)
{
	(void) rx; (void) room; (void) ms; (void) unmask; return -1;
}
int hal_nfc_ltx(const uint8_t *tx, unsigned bits, int crc)
{
	(void) tx; (void) bits; (void) crc; return -2;
}
int hal_nfc_xfer(const uint8_t *tx, unsigned tx_bits, uint8_t *rx,
	unsigned rx_room, unsigned *rx_bits, unsigned fwt, unsigned flags)
{
	(void) tx; (void) tx_bits; (void) rx; (void) rx_room; (void) fwt; (void) flags;
	*rx_bits = 0;
	return -4;
}

void hal_lcd_init(void)
{
}

static int fb_get(const uint8_t *fb, int x, int y)
{
	return (fb[(y >> 3) * LCD_W + x] >> (y & 7)) & 1;
}

/* Render the 128x64 framebuffer at full resolution, 128x32 characters,
 * using UTF-8 half blocks (upper pixel, lower pixel per character cell). */
int hal_lcd_save(int on) { (void) on; return 0; }
int hal_lcd_pump(void) { return 0; }
void hal_lcd_wait(void) { }


int hal_lcd_flush(const uint8_t *fb);
int hal_lcd_flush_async(const uint8_t *fb) { return hal_lcd_flush(fb) < 0 ? -1 : 0; }

int hal_lcd_flush(const uint8_t *fb)
{
	static const char *const cell[4] = { " ", "▀", "▄", "█" };
	const char *s;
	int x, y;

	kprintf("\n+");
	for (x = 0; x < LCD_W; x++) kputc('-');
	kprintf("+\n");
	for (y = 0; y < LCD_H; y += 2) {
		kputc('|');
		for (x = 0; x < LCD_W; x++)
			for (s = cell[fb_get(fb, x, y) | fb_get(fb, x, y + 1) << 1];
			     *s != 0; s++)
				kputc(*s);
		kprintf("|\n");
	}
	kputc('+');
	for (x = 0; x < LCD_W; x++) kputc('-');
	kprintf("+\n");
	return 0;
}

int hal_gauge_read(unsigned cmd) { (void) cmd; return -2; }
int hal_charger_read(unsigned reg) { (void) reg; return -2; }
int hal_charger_set(int what, int on) { (void) what; (void) on; return -1; }
static uint32_t chl_bkp[2];		/* the charging light (no charger) */
uint32_t hal_chl_get(int i) { return chl_bkp[i != 0]; }
void hal_chl_set(int i, uint32_t v) { chl_bkp[i != 0] = v & 0x0FFFFFFFu; }
static int vol_def = 100;			/* QEMU: no backup register */
int hal_vol_default(void) { return vol_def; }
static uint32_t atea_word = 0xE0000000u;
uint32_t hal_atea(uint32_t set, uint32_t clr) { atea_word = (atea_word | set) & ~clr; return atea_word; }
void hal_vol_default_set(int v) { vol_def = v < 0 ? 0 : v > 100 ? 100 : v; }

void hal_ow_line(int low) { (void) low; }
int hal_ow_read(void) { return 1; }	/* nobody pulls it down */
void hal_ow_delay(unsigned us) { (void) us; }
uint16_t hal_ow_now(void)		/* 10 us on at each look: a wait ends */
{
	static uint16_t t;

	return t += 10;
}
void hal_ib_emu(int on) { (void) on; }		/* no reader in QEMU */
int hal_ib_edge(void) { return 0; }
void hal_ib_clear(void) { }

/* R6.7 part 3b: no contact in QEMU, so a capture sees what is being
 * played (a loopback, as if another Flipper emulated the key), from a
 * point that moves on each time, with the reader's jitter of +-2 us on
 * every level.  RAM: 12 B, QEMU only. */
static uint32_t ib_src;
static uint16_t ib_n, ib_at;
static uint8_t ib_level;

int hal_ib_play(uint32_t src, unsigned n, int level)
{
	ib_src = src;
	ib_n = (uint16_t) n;
	ib_level = (uint8_t) (level != 0);
	return 0;
}

int hal_ib_capt(uint32_t dst, unsigned n, unsigned ms, int *level)
{
	const uint16_t *s = (const uint16_t *) ib_src;
	uint16_t *d = (uint16_t *) dst;
	unsigned i, k;
	int v;

	(void) ms;
	if (ib_n == 0) return 0;		/* nobody plays: no key */
	ib_at = (uint16_t) ((ib_at + 7) % ib_n);
	*level = (ib_level ^ ib_at) & 1;
	for (i = 0; i < n; i++) {
		k = (ib_at + i) % ib_n;
		v = (int) s[k] + (int) ((i * 5u + k) % 5u) - 2;
		d[i] = (uint16_t) (v < 1 ? 1 : v > 65535 ? 65535 : v);
	}
	return (int) n;
}
int hal_ib_capt_arm(uint32_t dst, unsigned nwords)
{
	(void) dst; (void) nwords;
	return -1;			/* QEMU: hal_ib_capt does it at once */
}
void hal_ib_capt_stop(void) { }
int hal_ib_play_irq(void) { return -1; }
void hal_ib_play_step(void) { }
int hal_btn_pending(void) { return 1; }

/* Sub-GHz, the QEMU backend (issue #302): a radio that tunes the stock
 * bands, hears nothing by itself (RSSI -110 dBm), and prints what it
 * sends: a frame as console lines
 *	sg> tx 433920000 12
 *	sg> 381 -296 671 -350 ...		(16 values a line, RAW_Data's form)
 * and a packet as "sg> pkt 433920000 68 69".  sg_hash is the FNV-1a hash
 * of the frame's text as one line without the "sg> " prefixes and line
 * ends ("tx 433920000 12 381 -296 ..."), which m2test checks; a test
 * arms sg_fake so that the next frame or packet is a received one
 * instead (the pattern of hid< and HIDIOCFAKE).  RAM: 4 + 4 + 1 B, and
 * the fake packet of at most 8 bytes (QEMU only, not in the Flipper's
 * budget). */
static uint32_t sg_hz;
static uint32_t sg_hash;
static uint8_t sg_fake;
#define SG_FAKE_PKT_MAX	8		/* a test's packet: user RAM is
					 * short in QEMU's M2 run as well */
static uint8_t sg_pkt[SG_FAKE_PKT_MAX], sg_pkt_n;

long hal_subghz_rx(uint32_t hz)
{
	if (!((hz >= 299999755u && hz <= 348000335u)
	    || (hz >= 386999938u && hz <= 464000000u)
	    || (hz >= 778999847u && hz <= 928000000u))) return -1;
	sg_hz = hz;
	return (long) hz;
}

int hal_subghz_rssi(uint32_t *hz)
{
	*hz = sg_hz;
	return sg_hz != 0 ? -110 : HAL_SUBGHZ_OFF;
}

void hal_subghz_off(void) { sg_hz = 0; }

static void sg_kputs(const char *s)	/* not hashed */
{
	while (*s) kputc(*s++);
}

static void sg_put(int c)
{
	sg_hash = (sg_hash ^ (uint8_t) c) * 16777619u;	/* FNV-1a */
	kputc(c);
}

static void sg_puts(const char *s)
{
	while (*s) sg_put(*s++);
}

static void sg_num(long v)
{
	char b[12];
	int i = 0;
	unsigned long u;

	if (v < 0) sg_put('-');
	u = v < 0 ? (unsigned long) -v : (unsigned long) v;
	do b[i++] = (char) ('0' + u % 10); while ((u /= 10) != 0);
	while (i > 0) sg_put(b[--i]);
}

static void sg_head(const char *what, uint32_t hz)
{
	sg_kputs("sg> ");
	sg_hash = 2166136261u;
	sg_puts(what);
	sg_put(' ');
	sg_num((long) hz);
}

int hal_subghz_tx(uint32_t hz, uint32_t src, unsigned n)
{
	const uint32_t *d = (const uint32_t *) src;
	unsigned i;

	sg_head("tx", hz);
	sg_put(' ');
	sg_num((long) n);
	for (i = 0; i < n; i++) {
		if (i % 16 == 0) sg_kputs("\nsg>");
		sg_put(' ');
		sg_num(i & 1 ? -(long) d[i] : (long) d[i]);
	}
	kputc('\n');
	return 0;
}

void hal_subghz_tx_end(void) { }
int hal_subghz_tx_dma(uint32_t src, unsigned n) { (void) src; (void) n; return -1; }
int hal_subghz_tx_last(void) { return 0; }

int hal_subghz_pkt_tx(uint32_t hz, const uint8_t *p, unsigned n)
{
	static const char hex[] = "0123456789abcdef";

	sg_head("pkt", hz);
	while (n-- > 0) {
		sg_put(' ');
		sg_put(hex[*p >> 4]);
		sg_put(hex[*p++ & 15]);
	}
	kputc('\n');
	return 0;
}

int hal_subghz_pkt_rx(uint8_t *p, unsigned max)
{
	unsigned n = sg_pkt_n;

	if (n > max) n = max;
	for (sg_pkt_n = 0; sg_pkt_n < n; sg_pkt_n++) p[sg_pkt_n] = sg_pkt[sg_pkt_n];
	sg_pkt_n = 0;
	return (int) n;
}

int hal_subghz_fake(int what)
{
	sg_fake = (uint8_t) what;
	return 0;
}

int hal_subghz_fake_take(int what)
{
	if (sg_fake != what) return 0;
	sg_fake = 0;
	return 1;
}

int hal_subghz_pkt_fake(const uint8_t *p, unsigned n)
{
	if (n > SG_FAKE_PKT_MAX) return -1;
	for (sg_pkt_n = 0; sg_pkt_n < n; sg_pkt_n++) sg_pkt[sg_pkt_n] = p[sg_pkt_n];
	return 0;
}

int hal_subghz_line(uint32_t *hash)
{
	*hash = sg_hash;
	return 0;
}

/* With no button interrupt the kernel samples the buttons once a clock
 * tick (flipdev_tick, 1/HZ s).  A fake press (/dev/buttons write) and its
 * release can both come within one tick, the time of one short command
 * in the tests: then no sample saw the press and the key was lost (#260,
 * more often with a warm text cache).  So a press stays down until a
 * sample has seen it; the release shows at the next sample. */
static unsigned fake_unseen;		/* pressed, not sampled yet */

unsigned hal_buttons(void)		/* the clock interrupt: a sample */
{
	unsigned b = qemu_fake_buttons | fake_unseen;

	fake_unseen = 0;
	return b;
}

int hal_buttons_fake(unsigned mask)	/* the device task */
{
	uint32_t pm;

	__asm volatile ("mrs %0, primask\n\tcpsid i" : "=r" (pm) :: "memory");
	fake_unseen |= mask & ~qemu_fake_buttons;
	qemu_fake_buttons = mask;
	__asm volatile ("msr primask, %0" :: "r" (pm) : "memory");
	return 0;
}

/* ARM semihosting call (requires -semihosting-config enable=on). */
static uint32_t semihost(uint32_t op, void *arg)
{
	register uint32_t r0 __asm("r0") = op;
	register uint32_t r1 __asm("r1") = (uint32_t) arg;

	__asm volatile ("bkpt 0xAB" : "+r" (r0) : "r" (r1) : "memory");
	return r0;
}

#define SYS_OPEN	0x01
#define SYS_CLOSE	0x02
#define SYS_WRITE	0x05
#define SYS_READ	0x06
#define SYS_SEEK	0x0A
#define SYS_FLEN	0x0C
#define SYS_EXIT_EXTENDED 0x20
#define SYS_TIME	0x11
#define OPEN_RW_BINARY	3		/* fopen mode "r+b" (7 would be "w+b": truncates!) */

/* SYS_EXIT_EXTENDED: QEMU exits with the given status. */
void hal_halt(int status)
{
	uint32_t block[2] = { 0x20026, (uint32_t) status };	/* ADP_Stopped_ApplicationExit */

	semihost(SYS_EXIT_EXTENDED, block);
	for (;;) __asm volatile ("wfi");
}

/* No watchdog, speaker or DFU in QEMU: "reboot -d" just stops it. */
void hal_wdt_start(void) { }
void hal_wdt_kick(void) { }
void hal_tone(unsigned hz, unsigned vol) { (void) hz; (void) vol; }
/* No speaker: each clock tick plays half the ring (hal.h) into nothing. */
static unsigned pcm_half, pcm_at;
int hal_pcm_irq(void) { return -1; }
void hal_pcm_start(uint32_t ring, unsigned n, unsigned rate)
{
	(void) ring; (void) rate;
	pcm_half = n / 2;
	pcm_at = 0;
}
unsigned hal_pcm_pos(unsigned n) { (void) n; return pcm_at ^= pcm_half; }
void hal_pcm_stop(void) { }
void hal_vibro(int on) { (void) on; }
/* GPIO: remembered levels only, so programs can be tried in QEMU. */
static unsigned char gpio_level[HAL_GPIO_PINS];
static unsigned char gpio_mode[HAL_GPIO_PINS];	/* as hal_gpio_busy() says */
static void fc_cs(int on);
int hal_gpio(unsigned pin, unsigned op)
{
	if (pin >= HAL_GPIO_PINS || op > HAL_GPIO_OFF) return -1;
	if (op <= HAL_GPIO_HIGH) gpio_level[pin] = op;
	gpio_mode[pin] = op <= HAL_GPIO_HIGH ? 2 : op == HAL_GPIO_OFF ? 0 : 1;
	if (pin == 2) fc_cs(op == HAL_GPIO_LOW);	/* the fake chip's CS */
	return 0;
}
/* R6.4: no EXTI on the QEMU board: watched pins are sampled. */
unsigned hal_gpio_edge_pins(void) { return 0; }
int hal_gpio_edge_irq(void) { return -1; }
int hal_gpio_edge(unsigned pin, int on) { (void) pin; (void) on; return -1; }
unsigned hal_gpio_edge_ack(void) { return 0; }
int hal_gpio_busy(unsigned pin)
{
	return pin < HAL_GPIO_PINS ? gpio_mode[pin] : 0;
}
int hal_gpio_read(unsigned pin)
{
	return pin < HAL_GPIO_PINS ? gpio_level[pin] : -1;
}
/* /dev/spi: no pins in QEMU; a fake 25xx SPI NOR flash chip (32 MB, JEDEC
 * id EF 40 19, so addresses above 16 MB need the 4-byte mode) sits on the bus so the driver and its tests run
 * without hardware.  It behaves as a real one does where the drivers can
 * tell: write enable is needed and is cleared when CS goes high, a
 * program only clears bits (new = old AND data) and wraps inside its 256 B
 * page, an erase sets a 4 KB / 32 KB / 64 KB block to 0xFF, a program or
 * erase keeps the chip busy (status bit 0) for a number of status reads
 * (3 / 20 / 100) and everything but the status read is ignored meanwhile,
 * 3- and 4-byte addressing (B7 / E9, or the 4-byte opcodes 13 12 21 DC).
 * The chip is a state machine fed one byte at a time; the data stays in
 * .bss of the QEMU image only: the chip is sparse, 256 B pages that were
 * written have a slot (8 of them: this RAM is taken from the programs), all
 * others read 0xFF; a program into a 9th page is dropped. At power on
 * it holds "lo" at 0x100 and "hi" at 0x01000100, so the addressing can
 * be checked through /dev/spi alone. */
#define FC_SIZE		0x2000000u	/* 32 MB */
#define FC_PAGE		256u
#define FC_SLOTS	8
#define FC_NONE		0xFFFFFFFFu
static uint8_t fc_mem[FC_SLOTS][FC_PAGE];
static uint32_t fc_pg[FC_SLOTS];	/* page number held, or FC_NONE */
static struct {
	uint8_t init, cs, wel, a4, cmd, alen, busy_kind;
	uint32_t n, addr, busy;
} fc;

static void fc_preload(void);

static void fc_start(void)
{
	unsigned i;

	if (fc.init) return;
	for (i = 0; i < FC_SLOTS; i++) fc_pg[i] = FC_NONE;
	fc.init = 1;
	fc_preload();
}

static uint8_t *fc_ptr(uint32_t a, int make);

static void fc_preload(void)
{
	uint8_t *p;

	if ((p = fc_ptr(0x100, 1)) != NULL) { p[0] = 'l'; p[1] = 'o'; }
	if ((p = fc_ptr(0x01000100, 1)) != NULL) { p[0] = 'h'; p[1] = 'i'; }
}

static uint8_t *fc_ptr(uint32_t a, int make)	/* NULL: reads 0xFF */
{
	unsigned i, free_ = FC_SLOTS, k;

	for (i = 0; i < FC_SLOTS; i++) {
		if (fc_pg[i] == a / FC_PAGE) return &fc_mem[i][a % FC_PAGE];
		if (fc_pg[i] == FC_NONE && free_ == FC_SLOTS) free_ = i;
	}
	if (!make || free_ == FC_SLOTS) return NULL;
	fc_pg[free_] = a / FC_PAGE;
	for (k = 0; k < FC_PAGE; k++) fc_mem[free_][k] = 0xFF;
	return &fc_mem[free_][a % FC_PAGE];
}

static void fc_erase(uint32_t a, uint32_t sz)	/* sz: a multiple of a page */
{
	unsigned i;

	for (i = 0; i < FC_SLOTS; i++)
		if (fc_pg[i] != FC_NONE && fc_pg[i] >= a / FC_PAGE
		    && fc_pg[i] < (a + sz) / FC_PAGE) fc_pg[i] = FC_NONE;
}

/* Address bytes the opcode takes (0: none; 3 or 4), data/dummy follows. */
static unsigned fc_alen(uint8_t c)
{
	switch (c) {
	case 0x03: case 0x0B: case 0x02: case 0x20: case 0x52: case 0xD8:
		return fc.a4 ? 4 : 3;
	case 0x5A:
		return 3;			/* SFDP: always three */
	case 0x13: case 0x0C: case 0x12: case 0x21: case 0xDC:
		return 4;
	}
	return 0;
}

static uint8_t fc_byte(uint8_t in)
{
	uint8_t out = 0;
	uint32_t n = fc.n++;

	if (n == 0) {
		fc.cmd = in;
		fc.alen = (uint8_t) fc_alen(in);
		fc.addr = 0;
		fc.busy_kind = 0;
		if (in == 0x06 && fc.busy == 0) fc.wel = 1;
		else if (in == 0x04 && fc.busy == 0) fc.wel = 0;
		else if (in == 0xB7 && fc.busy == 0) fc.a4 = 1;
		else if (in == 0xE9 && fc.busy == 0) fc.a4 = 0;
		else if ((in == 0xC7 || in == 0x60) && fc.wel && fc.busy == 0) {
			fc_erase(0, FC_SIZE);
			fc.busy_kind = 3;
		}
		return 0;
	}
	if (fc.cmd == 0x05) {			/* RDSR */
		out = (uint8_t) ((fc.busy > 0 ? 1 : 0) | (fc.wel ? 2 : 0));
		if (fc.busy > 0) fc.busy--;
		return out;
	}
	if (fc.cmd == 0x35 || fc.cmd == 0x15) return 0;	/* status 2, 3 */
	if (fc.busy > 0) return 0;		/* busy: all else ignored */
	if (fc.cmd == 0x9F) {			/* RDID */
		static const uint8_t id[3] = { 0xEF, 0x40, 0x19 };

		return n <= 3 ? id[n - 1] : 0;
	}
	if (n <= fc.alen) {			/* the address, MSB first */
		fc.addr = fc.addr << 8 | in;
		if (n == fc.alen) {
			if (!fc.a4 && fc.alen == 3) fc.addr &= 0xFFFFFFu;
			fc.addr &= FC_SIZE - 1;
			if (fc.wel && (fc.cmd == 0x20 || fc.cmd == 0x21
			    || fc.cmd == 0x52 || fc.cmd == 0xD8
			    || fc.cmd == 0xDC)) {
				uint32_t sz = (fc.cmd == 0x20 || fc.cmd == 0x21)
					? 4096 : fc.cmd == 0x52 ? 32768 : 65536;

				fc_erase(fc.addr & ~(sz - 1), sz);
				fc.busy_kind = 2;
			}
		}
		return 0;
	}
	switch (fc.cmd) {
	case 0x5A: {				/* the SFDP header, one dummy */
		static const uint8_t sfdp[8] = { 'S', 'F', 'D', 'P', 6, 1, 0, 0xFF };

		if (n == (uint32_t) fc.alen + 1) return 0;
		out = fc.addr < sizeof sfdp ? sfdp[fc.addr] : 0xFF;
		fc.addr = (fc.addr + 1) & 0xFFFFFFu;
		return out;
	}
	case 0x0B: case 0x0C:			/* one dummy byte, then data */
		if (n == (uint32_t) fc.alen + 1) return 0;
		/* fall through */
	case 0x03: case 0x13:
		{
			uint8_t *q = fc_ptr(fc.addr, 0);

			out = q != NULL ? *q : 0xFF;
		}
		fc.addr = (fc.addr + 1) & (FC_SIZE - 1);
		return out;
	case 0x02: case 0x12:
		if (!fc.wel) return 0;
		{
			uint8_t *q = fc_ptr(fc.addr, 1);

			if (q != NULL) *q &= in;
		}
		/* a page wraps to its own start */
		fc.addr = (fc.addr & ~(FC_PAGE - 1))
					| ((fc.addr + 1) & (FC_PAGE - 1));
		fc.busy_kind = 1;
		return 0;
	}
	return 0;
}

static void fc_end(void)			/* CS went high */
{
	if (fc.busy_kind != 0) {
		fc.busy = fc.busy_kind == 1 ? 3 : fc.busy_kind == 2 ? 20 : 100;
		fc.wel = 0;
	}
	fc.busy_kind = 0;
	fc.n = 0;
}

static void fc_cs(int on)
{
	if (on == fc.cs) return;
	if (on) {
		fc_start();
		fc.n = 0;
	} else
		fc_end();
	fc.cs = (uint8_t) on;
}

void hal_spi_xfer(const uint8_t *tx, uint8_t *rx, unsigned n, unsigned khz)
{
	unsigned i;
	uint8_t o;

	(void) khz;
	for (i = 0; i < n; i++) {
		o = fc.cs ? fc_byte(tx != NULL ? tx[i] : 0) : 0;
		if (rx != NULL) rx[i] = o;
	}
}

/* QEMU has no RNG: a xorshift seeded from the tick count.  Not random. */
int hal_random(uint32_t *w)
{
	static uint32_t x;

	if (x == 0) x = hal_ms * 2654435761u | 1;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	*w = x;
	return 0;
}
void hal_dfu_request(void) { hal_halt(0); }
void hal_power_off(void) { hal_halt(0); }
void hal_dev_mode(int on) { (void) on; }
int hal_dev(void) { return 0; }
uint32_t hal_crumb_last(void) { return 0; }
int hal_reset_bits(void) { return 0x08; }	/* BORRSTF: power on */
const char *hal_reset_cause(void) { return "power on"; }

/* The "SD card" is a disk image file on the host, see QEMU_DISK. */
#ifndef QEMU_DISK
#define QEMU_DISK "disk.img"
#endif
static int disk_fd = -1;
static int disk_fake;		/* N.6 test hook: 0 in, 1 out, 2 another card */
static uint32_t disk_wsect;	/* sectors written (hook 3: ACK7.2, AC12.14) */
static uint32_t disk_sectors;
/* R12.39 tests (tools/bigcard.py): a card bigger than the image.  If the
 * MBR holds "GZ-HOLE!" at 0x1A8, the u32 at 0x1B0 is a sector and the u32
 * at 0x1B4 a count: the card gets a hole of that many sectors there (reads
 * give zeros, writes fail), and the image's sectors from there on follow
 * the hole.  So a partition past 4 GiB fits a semihosted image, whose
 * positions are 32-bit. */
static uint32_t hole_at, hole_len;

static int disk_map(uint32_t *sector, unsigned count)
{
	if (*sector >= disk_sectors || count > disk_sectors - *sector)
		return -1;
	if (*sector + count <= hole_at) return 0;
	if (*sector >= hole_at + hole_len) {
		*sector -= hole_len;
		return 0;
	}
	return *sector >= hole_at && *sector + count <= hole_at + hole_len
		? 1 : -1;			/* in the hole, or across its edge */
}

int hal_disk_init(void)
{
	static const char name[] = QEMU_DISK;
	uint32_t open_args[3] = { (uint32_t) name, OPEN_RW_BINARY,
				  sizeof name - 1 };
	uint32_t fd, len;

	if (disk_fake == 1) return -1;		/* N.6 test: no card */
	if (disk_fd >= 0) return 0;
	fd = semihost(SYS_OPEN, open_args);
	if (fd == (uint32_t) -1) return -1;
	len = semihost(SYS_FLEN, &fd);
	if (len == (uint32_t) -1) return -1;
	disk_fd = (int) fd;
	disk_sectors = len / HAL_SECTOR_SIZE;
	{	/* #584 tests: a file next to the card, the key storage lost */
		extern int hal_aes_withheld;
		static const char nk[] = QEMU_DISK ".nokek",
				  ok[] = QEMU_DISK ".otherkek";
		uint32_t a[3] = { (uint32_t) nk, 0, sizeof nk - 1 },
			 b[3] = { (uint32_t) ok, 0, sizeof ok - 1 }, f;

		if ((f = semihost(SYS_OPEN, a)) != (uint32_t) -1) {
			hal_aes_withheld = 1;
			(void) semihost(SYS_CLOSE, &f);
		}
		if ((f = semihost(SYS_OPEN, b)) != (uint32_t) -1) {
			hal_aes_withheld = 2;
			(void) semihost(SYS_CLOSE, &f);
		}
	}
	{
		uint8_t m[16];
		uint32_t sk[2] = { fd, 0x1A8 }, rd[3] = { fd, (uint32_t) m, 16 };

		if (semihost(SYS_SEEK, sk) == 0 && semihost(SYS_READ, rd) == 0
		    && memcmp(m, "GZ-HOLE!", 8) == 0) {
			memcpy(&hole_at, m + 8, 4);
			memcpy(&hole_len, m + 12, 4);
			if (hole_at > disk_sectors
			    || hole_len > 0xFFFFFFFFu - disk_sectors)
				hole_at = hole_len = 0;
			else
				disk_sectors += hole_len;
		}
	}
	return 0;
}

uint32_t hal_disk_sectors(void)
{
	return disk_sectors;
}

/* Spec N.6 in QEMU: the image is "pulled out" or "another card" by the
 * test hook (kernel: DIOCFAKECARD on /dev/hd0); while it is out every
 * transfer fails, as on the Flipper. */
int hal_disk_present(void)
{
	return disk_fake != 1;
}

int hal_disk_id(uint32_t *id)
{
	*id = disk_fake == 2 ? 0x0DD5D00Du : 0x5D0C0A2Du;
	return disk_fake == 1 ? -1 : 0;
}

int hal_disk_fake(int state)
{
	extern int hal_aes_withheld;

	if (state == 3) return (int) (disk_wsect & 0x7FFFFFFFu);	/* K.7 */
	if (state >= 4 && state <= 6) {	/* #584: the key storage lost, */
		hal_aes_withheld = state == 4 ? 1 : state == 6 ? 2 : 0;
		return 0;			/* back, another Flipper's */
	}
	if (state < 0 || state > 2) return -1;
	disk_fake = state;
	return 0;
}

static int disk_seek(uint32_t sector, unsigned count)
{
	uint32_t args[2];
	int h;

	if (disk_fd < 0 || (h = disk_map(&sector, count)) < 0) return -1;
	if (h) return 1;				/* in the hole */
	args[0] = disk_fd;
	args[1] = sector * HAL_SECTOR_SIZE;	/* image must stay < 4 GB */
	return semihost(SYS_SEEK, args) == 0 ? 0 : -1;
}

int hal_disk_read_part(uint32_t sector, unsigned off, unsigned len, void *buf)
{
	uint8_t chunk[64], *out = buf;
	unsigned pos;

	/* the semihosted file: just seek inside the sector */
	for (pos = 0; pos < len; pos += sizeof(chunk)) {
		unsigned n = len - pos < sizeof(chunk) ? len - pos : sizeof(chunk);
		uint32_t args[3] = { disk_fd, (uint32_t) chunk, n };

		uint32_t ps = sector;

		if (disk_fd < 0 || disk_map(&ps, 1) != 0) return -1;
		{
			uint32_t sk[2] = { disk_fd,
				ps * HAL_SECTOR_SIZE + off + pos };
			if (semihost(SYS_SEEK, sk) != 0) return -1;
		}
		if (semihost(SYS_READ, args) != 0) return -1;
		memcpy(out + pos, chunk, n);
	}
	return 0;
}

int hal_disk_read(uint32_t sector, void *buf, unsigned count)
{
	uint32_t args[3] = { disk_fd, (uint32_t) buf, count * HAL_SECTOR_SIZE };
	int h;

	if (disk_fake == 1 || (h = disk_seek(sector, count)) < 0) return -1;
	if (h) {				/* the R12.39 test hole */
		memset(buf, 0, count * HAL_SECTOR_SIZE);
		return 0;
	}
	return semihost(SYS_READ, args) == 0 ? 0 : -1;	/* 0 = all read */
}

int hal_disk_write(uint32_t sector, const void *buf, unsigned count)
{
	uint32_t args[3] = { disk_fd, (uint32_t) buf, count * HAL_SECTOR_SIZE };

	if (disk_fake == 1 || disk_seek(sector, count) != 0) return -1;
	disk_wsect += count;
	return semihost(SYS_WRITE, args) == 0 ? 0 : -1;
}

/* R12.40 in QEMU: the image has no DISCARD, so the range is filled with
 * zeros, which tests can see (a real card's discarded data is undefined).
 * One nap first, as a busy card would cost (the kernel's tick sleep). */
int hal_disk_discard(uint32_t first, uint32_t last)
{
	static const uint8_t zero[4096];
	uint32_t n;

	if (disk_fake == 1) return -1;
	if (last < first) return 0;		/* only asked */
	hal_disk_nap();
	while (first <= last) {
		n = last - first + 1;
		if (n > sizeof zero / HAL_SECTOR_SIZE)
			n = sizeof zero / HAL_SECTOR_SIZE;
		if (hal_disk_write(first, zero, n) != 0) return -1;
		first += n;
	}
	return 0;
}

/* R12.33 in QEMU: a disk image has no ERASE, so the range gets the erased
 * value, 0x00 (a card whose DATA_STAT_AFTER_ERASE is 0), which tests can
 * see.  Only the 64 KB pieces holding something else are written: a fresh
 * (sparse) image stays sparse and the first boot's /etc/setup costs reads
 * only.  The pieces pass through SSRAM2/3 far above the 192 KB MINIX uses
 * (QEMU only; no RAM of the Flipper's).  One nap first, as discard. */
#define ERASE_BUF	((uint32_t *) 0x20200000u)
#define ERASE_SECTS	128u			/* 64 KB */

int hal_disk_erase(uint32_t first, uint32_t last)
{
	const uint32_t *w, *e;
	uint32_t n;

	if (disk_fake == 1) return -1;
	if (last < first) return 0;
	hal_disk_nap();
	while (first <= last) {
		n = last - first + 1;
		if (n > ERASE_SECTS) n = ERASE_SECTS;
		if (hal_disk_read(first, ERASE_BUF, n) != 0) return -1;
		e = ERASE_BUF + n * (HAL_SECTOR_SIZE / 4);
		for (w = ERASE_BUF; w < e; w += 8)
			if ((w[0] | w[1] | w[2] | w[3] | w[4] | w[5] | w[6]
							| w[7]) != 0) break;
		if (w < e) {
			memset(ERASE_BUF, 0, n * HAL_SECTOR_SIZE);
			if (hal_disk_write(first, ERASE_BUF, n) != 0) return -1;
		}
		first += n;
	}
	return 0;
}

/* No USB in QEMU: the console stays on the UART. */
int hal_usb_init(void) { return -1; }
int hal_usb_irq(void) { return -1; }
void hal_usb_poll(void) { }
int hal_usb_connected(void) { return 0; }
int hal_usb_awake(void) { return 0; }
unsigned hal_usb_write(const void *buf, unsigned n) { (void) buf; return n; }
unsigned hal_usb_room(void) { return 512; }
int hal_usb_getc(void) { return -1; }
int hal_usb_peekc(void) { return -1; }

/* USB HID, the QEMU backend (spec R11.3.1): no USB here, so each report
 * becomes one console line, "hid< kbd 02 00 0b 00 00 00 00 00", which
 * nattest and M2 check.  Configured from the start; hal_hid_fake() plays
 * the host (unplug, suspend, LEDs).  RAM: the state and the last line's
 * hash, 8 B (the spec allows 32). */
static uint32_t hid_st = HAL_HID_ATTACHED | HAL_HID_CONFIGURED;
static uint32_t hid_hash;

static void hid_put(int c)
{
	hid_hash = (hid_hash ^ (uint8_t) c) * 16777619u;	/* FNV-1a */
	kputc(c);
}

uint32_t hal_hid_state(void) { return hid_st; }
void hal_hid_via(unsigned via) { (void) via; }	/* no Bluetooth here */

int hal_hid_send(unsigned kind, const uint8_t *rep, unsigned n)
{
	static const char names[4][6] = { "kbd", "mouse", "cons", "pad" };
	static const char hex[] = "0123456789abcdef";
	const char *s;

	if (kind > HAL_HID_PAD || (hid_st & (HAL_HID_CONFIGURED |
			HAL_HID_SUSPENDED)) != HAL_HID_CONFIGURED) return -1;
	hid_hash = 2166136261u;
	for (s = "hid< "; *s; s++) hid_put(*s);
	for (s = names[kind]; *s; s++) hid_put(*s);
	while (n-- > 0) {
		hid_put(' ');
		hid_put(hex[*rep >> 4]);
		hid_put(hex[*rep++ & 15]);
	}
	kputc('\n');
	return 0;
}

void hal_ble_hid(unsigned svc, unsigned rep, unsigned on) { (void) svc; (void) rep; (void) on; }
int hal_ble_hid_on(void) { return 0; }
int hal_ble_hid_send(unsigned kind, const uint8_t *rep, unsigned n) { (void) kind; (void) rep; (void) n; return -1; }

int hal_hid_fake(uint32_t st)
{
	hid_st = st & (0xFF0000u | HAL_HID_ATTACHED | HAL_HID_CONFIGURED
						| HAL_HID_SUSPENDED);
	if (!(hid_st & HAL_HID_ATTACHED)) hid_st &= 0xFF0000u;	/* unplugged */
	return 0;
}

int hal_hid_line(uint32_t *hash)
{
	*hash = hid_hash;
	return 0;
}

void hal_backlight(unsigned level) { (void) level; }
int hal_disk_dma_irq(void) { return -1; }	/* QEMU: semihosting, no DMA */
void hal_disk_dma_ack(void) { }
void hal_backlight_fade(unsigned from, unsigned to, unsigned ms) { (void) from; (void) to; (void) ms; }
static uint32_t bl_state = 255u << 16 | 15u;	/* QEMU: no backup register */
uint32_t hal_bl_state(void) { return bl_state; }
void hal_bl_state_set(uint32_t s) { bl_state = s & 0x0FFFFFFFu; }
void hal_led(unsigned r, unsigned g, unsigned b) { (void) r; (void) g; (void) b; }
void hal_led_pwm(unsigned r, unsigned g, unsigned b) { (void) r; (void) g; (void) b; }
int hal_led_pattern(const char *name, unsigned long rgb) { (void) name; return (rgb & 0xFFFFFF) ? 0 : -1; }
void hal_led_get(unsigned char rgb[3]) { rgb[0] = rgb[1] = rgb[2] = 0; }


/* Installed-programs flash.  QEMU's "flash" (SSRAM1 at 0) is RAM: copy. */
uint32_t hal_flash_sr;
uint32_t hal_disk_errors;
unsigned hal_disk_mhz;

/* A fake SFSA (T30a, R2b.1a): tools/radioslot.py puts one at FAKE_SFSA
 * (-device loader) and carries the installed region from one QEMU run to
 * the next (monitor pmemsave, then a loader file), as a CPU2 stack swap
 * would leave it.  The layout is then worked out from it as on the
 * Flipper (hal/flipper/board.c): the programs from 0x48000 up to the 4
 * guard pages.  Taken only up
 * to 0xD0000 and page aligned (else, and when 0, today's fixed layout);
 * below QFL_MIN neither region is used.  The word sits in the guard,
 * below CUT_CFG. */
#define FAKE_SFSA	((volatile uint32_t *) 0x000CFFE0)
#define QFL_INST	0x00048000u
#define QFL_GUARD	(4u * 4096u)	/* as the Flipper's GUARD_PAGES */
#define QFL_MIN		(QFL_INST + QFL_GUARD + HAL_INST_MIN)	/* dirs, /dev/rom */

int hal_flash_radio_ok(uint32_t addr, uint32_t len)	/* no CPU2 */
{
	(void) addr; (void) len;
	return 0;
}

void hal_flash_layout(uint32_t *l)	/* no CPU2: a made-up SFSA */
{
	uint32_t sfsa = FAKE_SFSA[0], top;

	if (sfsa != 0 && sfsa <= 0x000D0000u && (sfsa & 4095u) == 0) {
		l[HAL_FL_SFSA] = sfsa;
		if (sfsa < QFL_MIN) {	/* no room: neither region */
			l[HAL_FL_INST] = l[HAL_FL_INST_SIZE] = 0;
			l[HAL_FL_ROM] = l[HAL_FL_ROM_SIZE] = 0;
			return;
		}
		top = sfsa - QFL_GUARD;
		l[HAL_FL_INST] = QFL_INST;
		l[HAL_FL_INST_SIZE] = top - QFL_INST;
		l[HAL_FL_ROM] = QFL_INST + HAL_ROM_OFF;
		l[HAL_FL_ROM_SIZE] = HAL_ROM_SIZE;
		return;
	}
	l[HAL_FL_SFSA] = 0x000D0000;
	l[HAL_FL_INST] = 0x00048000;		/* after 188 KB of system and
						 * 100 KB of shared libs
						 * libfuri (<minix/shlibc.h>) */
	/* 528 KB, near the Flipper's (its SFSA is higher still): a
	 * --flash package as big as subghz (130 KB of text) fits */
	l[HAL_FL_INST_SIZE] = 0x00084000;	/* up to the 4 guard pages */
	l[HAL_FL_ROM] = 0x00048000 + HAL_ROM_OFF;
	l[HAL_FL_ROM_SIZE] = HAL_ROM_SIZE;
}

uint32_t hal_rom_base(void) { return 0x00048000 + HAL_ROM_OFF; }

/* Like the STM32WB's flash, a double word may be programmed only when it
 * is erased (or with zeros: the "dead" marks); otherwise PROGERR.
 *
 * Power-cut test (AC2b.5, tools/powercut.py): the words at CUT_CFG are
 * loaded by QEMU (-device loader,data=...) and survive a system reset,
 * like the region itself.  CUT_CFG[0] = N: the Nth operation on the
 * installed-programs region since power-on (1 = the first; an erase or one
 * double word) is cut: CUT_CFG[1] 0 = not done at all, 1 = half done (half
 * the page erased, or only the first word of the double word written);
 * then the machine resets.  CUT_CFG[2] = CUT_DONE afterwards, so the cut
 * happens once.  N = 0xFFFFFFFF: print every erase and directory write
 * with its number instead (to choose N). */
#define CUT_CFG		((volatile uint32_t *) 0x000CFFF0)	/* unused */
#define CUT_DONE	0x43555421u	/* "!TUC" */
/* The count goes on over resets (a word of SSRAM1 nothing else uses or
 * loads): the test boots with the base set to bind, and the first boot of
 * a card restarts once, so "since boot" would not name one operation. */
#define cut_ops		(*(volatile uint32_t *) 0x001FFFF0)

/* The base set built into the installed region (tools/powercut.py loads
 * minix-seed.bin, the region of minix-base.bin, at SEED_AT): copied in
 * once, at power-on, as a DFU would have left it.  QEMU loads its files
 * again at every reset; the copy is not repeated (SEED_MARK), so installs
 * and bindings survive resets as on the Flipper. */
#define SEED_AT		((const uint32_t *) 0x00200000)
#define SEED_MARK	(*(volatile uint32_t *) 0x001FFFF4)
#define SEED_MAGIC	0x424E4947u	/* "GINB", mm/finst.c IN_SEED */

void hal_flash_seed(void)
{
	if (SEED_AT[0] != SEED_MAGIC || SEED_MARK == SEED_MAGIC) return;
	memcpy((void *) QFL_INST, SEED_AT, 0x000CC000u - QFL_INST);
	SEED_MARK = SEED_MAGIC;
}

static void cut_say(const char *s, uint32_t a, uint32_t b)	/* small */
{
	int i;

	while (*s) hal_uart_putc(*s++);
	for (i = 28; i >= 0; i -= 4) hal_uart_putc("0123456789abcdef"[a >> i & 15]);
	hal_uart_putc(' ');
	for (i = 28; i >= 0; i -= 4) hal_uart_putc("0123456789abcdef"[b >> i & 15]);
	hal_uart_putc(']');
	hal_uart_putc('\n');
}

static int cut_here(uint32_t addr, int erase)	/* 1: cut now */
{
	uint32_t l[HAL_FL_N], end;

	hal_flash_layout(l);
	end = l[HAL_FL_INST] + l[HAL_FL_INST_SIZE];
	if (addr < l[HAL_FL_INST] || addr >= end
			|| CUT_CFG[0] == 0 || CUT_CFG[2] == CUT_DONE)
		return 0;
	cut_ops++;
	if (CUT_CFG[0] == 0xFFFFFFFFu) {
		if (erase || addr < l[HAL_FL_INST] + 2 * HAL_FLASH_PAGE)
			cut_say(erase ? "[flashop erase " : "[flashop write ",
							cut_ops, addr);
		return 0;
	}
	return cut_ops == CUT_CFG[0];
}

static void cut_power(void)
{
	/* the MPU stays on during flash operations (R4a.3) and only the
	 * target is writable: off for this test hook's own word */
	*(volatile uint32_t *) 0xE000ED94 = 0;		/* MPU_CTRL */
	__asm volatile ("dsb; isb");
	CUT_CFG[2] = CUT_DONE;
	cut_say("\n[power cut at flash op ", cut_ops, 0);
	*(volatile uint32_t *) 0xE000ED0C = 0x05FA0004u;	/* SYSRESETREQ */
	for (;;) ;
}

int hal_flash_erase(uint32_t page_addr)
{
	uint32_t *p = (uint32_t *) page_addr;
	unsigned i, n = HAL_FLASH_PAGE / 4;

	if (cut_here(page_addr, 1)) {
		if (CUT_CFG[1]) for (i = 0; i < n / 2; i++) p[i] = 0xFFFFFFFFu;
		cut_power();
	}
	for (i = 0; i < n; i++) p[i] = 0xFFFFFFFFu;
	return 0;
}

int hal_flash_write(uint32_t dst, const void *src, unsigned len)
{
	const uint8_t *s = src;
	volatile uint32_t *d;
	uint32_t w0, w1;

	if (dst % 8 != 0 || len % 8 != 0) return -1;
	for (; len > 0; len -= 8, dst += 8, s += 8) {
		memcpy(&w0, s, 4);
		memcpy(&w1, s + 4, 4);
		if (w0 == 0xFFFFFFFFu && w1 == 0xFFFFFFFFu) continue;
		d = (volatile uint32_t *) dst;
		if ((d[0] != 0xFFFFFFFFu || d[1] != 0xFFFFFFFFu)
				&& (w0 != 0 || w1 != 0)) {
			cut_say("[flash: double word not erased ", dst, 0);
			hal_flash_sr = 0x8;			/* PROGERR */
			return -1;
		}
		if (cut_here(dst, 0)) {
			if (CUT_CFG[1]) d[0] = w0;
			cut_power();
		}
		d[0] = w0;
		d[1] = w1;
	}
	return 0;
}

/* Flash erase accounting (R2b.11): QEMU has no backup registers; this
 * word lives as long as the machine (QEMU RAM, not the Flipper's). */
static uint32_t fl_erased;

void hal_flash_count(void) { fl_erased++; }
uint32_t hal_flash_erased(void) { return fl_erased; }

/* /dev/mem ranges: the 192 KB of RAM MINIX uses and SSRAM1 (its "flash")
 * up to the made-up SFSA. */
#define RAM_RANGES	{ 0x20000000u, 0x20030000u }
#define ROM_SPANS \
	sfsa = 0x000D0000; /* hal_flash_layout's made-up SFSA */ \
	if ((n = span_in(addr, len, 0, sfsa)) != 0) return n;

static uint32_t span_in(uint32_t addr, uint32_t len, uint32_t lo, uint32_t hi)
{
	if (addr < lo || addr >= hi) return 0;
	return len < hi - addr ? len : hi - addr;
}

uint32_t hal_mem_span(uint32_t addr, uint32_t len, int write)
{
	static const uint32_t ram[][2] = { RAM_RANGES };
	uint32_t sfsa, n;	/* no layout table: the MEMORY task's stack */
	unsigned i;

	for (i = 0; i < sizeof ram / sizeof ram[0]; i++)
		if ((n = span_in(addr, len, ram[i][0], ram[i][1])) != 0)
			return n;
	if (write) return 0;		/* flash and ROM only read */
	ROM_SPANS
	return 0;
}

/* QEMU: the host's clock, seconds since 1970 (semihosting). */
uint32_t hal_rtc_time(void) { return semihost(SYS_TIME, 0); }
int hal_rtc_ok(void) { return 0; }	/* the host's clock: not settable */
int hal_rtc_set(uint32_t t) { (void) t; return -1; }
int hal_rtc_alarm(uint32_t due, unsigned lead) { (void) due; (void) lead; return -1; }
uint32_t hal_rtc_alarm_get(unsigned *lead, unsigned *flags) { *lead = 0; *flags = 0; return 0; }
int hal_rtc_alarm_irq(void) { return -1; }
int hal_rtc_alarm_ack(void) { return 0; }
int hal_rtc_cal(int set, int v) { (void) set; (void) v; return 0; }

/* No radios in QEMU (T14a). */
void hal_radios_park(void) { }
void hal_radios_check(unsigned *cc_us, unsigned *nfc_op, unsigned *nfc_id,
							int *smps)
{
	*cc_us = *nfc_op = *nfc_id = 0;
	*smps = 0;
}

/* No infrared in QEMU. */
int hal_btn_irq(int i) { (void) i; return -1; }
void hal_btn_arm(int on) { (void) on; }
int hal_stop2(void) { return -1; }
unsigned hal_flash_ecc(uint32_t *addr) { *addr = 0; return 0; }
int hal_can_stop2(void) { return 0; }

/* The ms timer (R4b.2) on the board's CMSDK APB timers, so that it works
 * in QEMU as on the Flipper (LPTIM1): TIMER0 runs free with a period of
 * 2 s = 65536 clocks of 32768 Hz, giving the 16-bit count; TIMER1 counts
 * down to the compare (IRQ 9, one-shot).  LPTIM1's "compare written"
 * interrupt is pended by hand at once. */
#define TIMER0		0x40000000u
#define TIMER1		0x40001000u
#define T_REG(t, o)	(*(volatile uint32_t *) ((t) + (o)))
#define T_CTRL(t)	T_REG(t, 0x0)	/* 1 enable, 8 interrupt enable */
#define T_VALUE(t)	T_REG(t, 0x4)
#define T_RELOAD(t)	T_REG(t, 0x8)
#define T_INT(t)	T_REG(t, 0xC)	/* read: status; write 1: clear */
#define MT_PERIOD	(2u * CPU_HZ)	/* 2 s: 65536 clocks */
#define MT_IRQ		9
#define NVIC_ISPR0	(*(volatile uint32_t *) 0xE000E200u)
static unsigned mt_cmp, mt_ready;

static void mt_init(void)
{
	T_RELOAD(TIMER0) = MT_PERIOD - 1;
	T_VALUE(TIMER0) = MT_PERIOD - 1;
	T_CTRL(TIMER0) = 1;
	T_CTRL(TIMER1) = 0;
}

int hal_mt_irq(void) { return MT_IRQ; }

unsigned hal_mt_now(void)
{
	uint32_t c = MT_PERIOD - 1 - T_VALUE(TIMER0);	/* < 50 000 000 */

	return (c / 3125) * 4096 / 1000;	/* x 65536 / 50 000 000 */
}

void hal_mt_set(unsigned due)
{
	unsigned d = (due - hal_mt_now()) & 0xFFFF;

	mt_cmp = due & 0xFFFF;
	T_CTRL(TIMER1) = 0;
	T_RELOAD(TIMER1) = d * 763 + 1;	/* 762.9 cycles a clock: never early */
	T_VALUE(TIMER1) = d * 763 + 1;
	T_INT(TIMER1) = 1;
	T_CTRL(TIMER1) = 1 | 8;
	mt_ready = 1;
	NVIC_ISPR0 = 1u << MT_IRQ;
}

unsigned hal_mt_cmp(void) { return mt_cmp; }

unsigned hal_mt_ack(void)
{
	unsigned f = mt_ready ? HAL_MT_READY : 0;

	mt_ready = 0;
	if (T_INT(TIMER1) & 1) {
		T_INT(TIMER1) = 1;
		T_CTRL(TIMER1) = 0;		/* one-shot */
		f |= HAL_MT_MATCH;
	}
	return f;
}
int hal_adc_mv(int *mv) { (void) mv; return -1; }
int hal_adc_stream(unsigned pin, unsigned rate, uint32_t dst, unsigned n) { (void) pin; (void) rate; (void) dst; (void) n; return -1; }
unsigned hal_adc_stream_left(void) { return 0; }
void hal_adc_stream_stop(void) { }
void hal_ir_carrier(int on) { (void) on; }
void hal_ir_target(int rfid) { (void) rfid; }
void hal_ir_freq(unsigned hz, unsigned duty) { (void) hz; (void) duty; }
int hal_ir_tx_irq(void) { return -1; }
void hal_ir_tx_start(uint32_t a, uint32_t b) { (void) a; (void) b; }
int hal_ir_tx_ack(void) { return 0; }
void hal_ir_tx_next(uint32_t us) { (void) us; }
void hal_ir_tx_stop(void) { }
/* /dev/subghzraw's reader waits for a fake frame (hal_subghz_fake) */
int hal_pulse_rx(unsigned i, uint32_t d, unsigned n, unsigned g) { (void) d; (void) n; (void) g; return i == 1 && sg_hz != 0 ? 0 : -1; }
int hal_pulse_ack(void) { return 0; }
unsigned hal_pulse_left(void) { return 0; }
void hal_pulse_stop(void) { }
int hal_rfid_read(uint32_t d, unsigned n, unsigned c) { (void) d; (void) n; (void) c; return -1; }
int hal_subghz_stream(uint32_t dst, unsigned n) { (void) dst; (void) n; return -1; }
int hal_rfid_stream_irq(void) { return -1; }
int hal_rfid_emu_irq(void) { return -1; }
unsigned hal_rfid_emu_ack(void) { return 0; }
unsigned hal_rfid_stream_ack(void) { return 0; }
void hal_rfid_stop(void) { }
void hal_rfid_field(int on) { (void) on; }
void hal_rfid_pull(int release) { (void) release; }
int hal_rfid_capture(uint32_t d, unsigned n) { (void) d; (void) n; return -1; }
void hal_rfid_capture_stop(void) { }
int hal_rfid_emulate(uint32_t d, uint32_t p, unsigned n)
	{ (void) d; (void) p; (void) n; return -1; }
void hal_rfid_emulate_stop(void) { }
/* Coarse cycles from the ms tick.  A kernel task that waits on this in a
 * loop (the /dev/subghz read's 30 ms of RSSI samples, issue #157) runs
 * with the lowest-priority SysTick unable to come in, so hal_ms alone
 * stood still there and the loop never ended.  SysTick's COUNTFLAG (set at
 * each reload, cleared by the read) counts the ms the handler missed;
 * when the handler does run later the count only jumps forward. */
uint32_t hal_cycles(void)
{
	static uint32_t missed, seen;
	uint32_t ms = hal_ms;

	if ((SYST_CSR & 0x10000u) && ms == seen) missed++;
	seen = ms;
	return (ms + missed) * 25000u;
}

int hal_cpu2_start(void) { return -1; }
int hal_cpu2_info(uint32_t v[4]) { (void) v; return -1; }
int hal_cpu2_last(uint32_t v[4]) { (void) v; return -1; }
unsigned hal_cpu2_ipcc(void) { return 0; }
int hal_cpu2_hci(unsigned op, const uint8_t *par, unsigned plen,
					uint8_t *rsp, unsigned rmax)
{
	(void) op; (void) par; (void) plen; (void) rsp; (void) rmax;
	return -1;
}
int hal_cpu2_evt(uint8_t *b, unsigned max) { (void) b; (void) max; return 0; }
int hal_ble_open(void) { return -1; }
int hal_sram2_free(unsigned *a_kb, unsigned *b_kb) { *a_kb = *b_kb = 32; return 0; }
int hal_flash_ecc_cpu2(uint32_t *addr) { (void) addr; return 0; }
void hal_cpu2_ecc_recover(void) { }
void hal_cpu2_clk48(int hold) { (void) hold; }
int hal_cpu2_shci(unsigned op, const uint8_t *par, unsigned plen,
					uint8_t *rsp, unsigned rmax)
{
	(void) op; (void) par; (void) plen; (void) rsp; (void) rmax;
	return -1;
}

/* #572: QEMU's MTP line is a serial port: the state is kept, nothing else */
int hal_usb_files(int on) { static int st; if (on >= 0) st = on != 0; return st; }
int hal_usb_drive(int on) { static int st; if (on >= 0) st = on; return st; }
