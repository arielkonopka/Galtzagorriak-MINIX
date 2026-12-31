/* atea_hw.c - atea on the STM32WB55 (Flipper Zero): start-up, the chip's
 * flash, the SD card in SPI mode, the LCD, the backlight and the buttons,
 * then atea_step() (atea.c) and the jump into the system image.
 *
 * Fast path (nothing staged, image whole): one backup-register read, the
 * image's vector words, the jump.  No clock, no SPI, no card.
 *
 * Everything else runs on MSI at 48 MHz (no crystal wait, nothing to put
 * back but the range), HSI16 for the flash controller, SPI2 shared by the
 * card and the LCD like the system does it.  No CRCs on the card: the
 * signature and the SHA-512 of every section protect the file; a garbled
 * read is a failed check, not a bad flash.  Not shared with the system:
 * the system's drivers need its kernel, atea is 16 KB.
 *
 * Untested on a device until the local agent runs flipper/atea's checks
 * (docs/devguide/atea.md); the portable part is tested on the PC
 * (tests/atea).
 */
#include <stddef.h>
#include <stdint.h>
#include "stm32wbxx.h"
#include "atea.h"
#include "gzkeys.h"

#define SYS		0x08004000u
#define SYSEND_DEF	0x080CB000u	/* flash below the radio stack */
/* The trusted keys (RS.6): gzkeys.h from tools/gzkeys.py, at 0x08003F00. */
static const gz_u8 keys[GZ_NKEYS][32]
	__attribute__((section(".keys"), used)) = GZ_KEYS;
#define SYSMEM		0x1FFF0000u

extern uint32_t _sbss, _ebss, _estack;

/*---------------------------------------------------------------- libc */
void *memcpy(void *d, const void *s, size_t n)
{
	uint8_t *a = d;
	const uint8_t *b = s;

	while (n--)
		*a++ = *b++;
	return d;
}

void *memset(void *d, int c, size_t n)
{
	uint8_t *a = d;

	while (n--)
		*a++ = (uint8_t) c;
	return d;
}

int memcmp(const void *x, const void *y, size_t n)
{
	const uint8_t *a = x, *b = y;

	for (; n--; a++, b++)
		if (*a != *b)
			return *a - *b;
	return 0;
}

/*---------------------------------------------------------------- time */
static void cycles_init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

#define CPU_MHZ		48
static void delay_ms(unsigned ms)
{
	uint32_t t = DWT->CYCCNT;

	while ((uint32_t) (DWT->CYCCNT - t) < ms * (CPU_MHZ * 1000u)) ;
}

static uint32_t ms_since(uint32_t t)
{
	return (DWT->CYCCNT - t) / (CPU_MHZ * 1000u);
}

/* MSI at 48 MHz (range 11), 2 wait states; back to the reset state
 * (4 MHz, no wait states) before the jump so the system starts as from a
 * reset. */
static void clock_fast(void)
{
	FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_2WS
		   | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
	while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_2WS) ;
	RCC->CR = (RCC->CR & ~RCC_CR_MSIRANGE) | RCC_CR_MSIRANGE_11;
	while (!(RCC->CR & RCC_CR_MSIRDY)) ;
	cycles_init();
}

static void clock_slow(void)
{
	RCC->CR = (RCC->CR & ~RCC_CR_MSIRANGE) | RCC_CR_MSIRANGE_6;
	while (!(RCC->CR & RCC_CR_MSIRDY)) ;
	FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_0WS;
}

/*---------------------------------------------------------------- GPIO */
enum { MODE_IN = 0, MODE_OUT = 1, MODE_AF = 2 };

static void gpio_cfg(GPIO_TypeDef *port, unsigned pin, unsigned mode,
		     unsigned pull, unsigned af)
{
	unsigned s2 = pin * 2;

	port->OSPEEDR = (port->OSPEEDR & ~(3u << s2)) | (2u << s2);
	port->PUPDR = (port->PUPDR & ~(3u << s2)) | (pull << s2);
	if (pin < 8)
		port->AFR[0] = (port->AFR[0] & ~(0xFu << (pin * 4))) |
			       (af << (pin * 4));
	else
		port->AFR[1] = (port->AFR[1] & ~(0xFu << ((pin - 8) * 4))) |
			       (af << ((pin - 8) * 4));
	port->MODER = (port->MODER & ~(3u << s2)) | (mode << s2);
}

static void gpio_set(GPIO_TypeDef *port, unsigned pin, int on)
{
	port->BSRR = on ? (1u << pin) : (1u << (pin + 16));
}

#define LCD_CS(on)	gpio_set(GPIOC, 11, !(on))
#define LCD_DATA(on)	gpio_set(GPIOB, 1, (on))
#define LCD_RST(on)	gpio_set(GPIOB, 0, !(on))
#define SD_CS(on)	gpio_set(GPIOC, 12, !(on))

/* The buttons (board.c hal_buttons): bit 0 Up .. as BTN_*. */
#define B_LEFT	4
#define B_OK	0x10
#define B_BACK	0x20
static unsigned buttons(void)
{
	unsigned b = 0;

	if (!(GPIOB->IDR & (1u << 11))) b |= B_LEFT;
	if (GPIOH->IDR & (1u << 3)) b |= B_OK;
	if (!(GPIOC->IDR & (1u << 13))) b |= B_BACK;
	return b;
}

static void gpio_init(void)
{
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN
		      | RCC_AHB2ENR_GPIOCEN | RCC_AHB2ENR_GPIODEN
		      | RCC_AHB2ENR_GPIOHEN;
	(void) RCC->AHB2ENR;
	gpio_set(GPIOC, 11, 1);			/* both chip selects off */
	gpio_set(GPIOC, 12, 1);
	gpio_cfg(GPIOC, 11, MODE_OUT, 0, 0);
	gpio_cfg(GPIOC, 12, MODE_OUT, 0, 0);
	gpio_cfg(GPIOB, 0, MODE_OUT, 0, 0);	/* LCD reset */
	gpio_cfg(GPIOB, 1, MODE_OUT, 0, 0);	/* LCD A0 */
	gpio_cfg(GPIOB, 11, MODE_IN, 1, 0);	/* Left */
	gpio_cfg(GPIOH, 3, MODE_IN, 2, 0);	/* OK, active high */
	gpio_cfg(GPIOC, 13, MODE_IN, 1, 0);	/* Back */
}

/*---------------------------------------------------------------- SPI2 */
#define DIV_INIT	7		/* /256 = 188 kHz: card identification */
#define DIV_FAST	2		/* /8 = 6 MHz: card and LCD */

static void spi_speed(unsigned code)
{
	SPI2->CR1 &= ~SPI_CR1_SPE;
	SPI2->CR1 = (SPI2->CR1 & ~SPI_CR1_BR) | (code << SPI_CR1_BR_Pos)
		  | SPI_CR1_SPE;
}

static void spi_init(void)
{
	RCC->APB1ENR1 |= RCC_APB1ENR1_SPI2EN;
	(void) RCC->APB1ENR1;
	gpio_cfg(GPIOD, 1, MODE_AF, 0, 5);	/* SCK */
	gpio_cfg(GPIOB, 15, MODE_AF, 0, 5);	/* MOSI */
	gpio_cfg(GPIOC, 2, MODE_AF, 1, 5);	/* MISO */
	SPI2->CR1 = 0;
	SPI2->CR2 = (7u << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;
	SPI2->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI |
		    (DIV_FAST << SPI_CR1_BR_Pos) | SPI_CR1_SPE;
}

static uint8_t xfer(uint8_t out)
{
	while (!(SPI2->SR & SPI_SR_TXE)) ;
	*(volatile uint8_t *) &SPI2->DR = out;
	while (!(SPI2->SR & SPI_SR_RXNE)) ;
	return *(volatile uint8_t *) &SPI2->DR;
}

static void spi_idle(void)
{
	while (SPI2->SR & SPI_SR_BSY) ;
}

/*---------------------------------------------------------------- SD */
#define CMD0	0
#define CMD8	8
#define CMD17	17
#define CMD24	24
#define CMD55	55
#define CMD58	58
#define ACMD41	(0x80 | 41)

static int sd_block_addr;
static int sd_ok;

static uint8_t sd_cmd(uint8_t cmd, uint32_t arg)
{
	uint8_t r;
	uint32_t t;
	int n;

	if (cmd & 0x80) {
		r = sd_cmd(CMD55, 0);
		if (r > 1)
			return r;
		cmd &= 0x7F;
	}
	SD_CS(0);
	xfer(0xFF);
	SD_CS(1);
	xfer(0xFF);
	if (cmd != CMD0) {
		t = DWT->CYCCNT;
		while (xfer(0xFF) != 0xFF)
			if (ms_since(t) > 500)
				return 0xFF;
	}
	xfer(0x40 | cmd);
	xfer(arg >> 24);
	xfer(arg >> 16);
	xfer(arg >> 8);
	xfer(arg);
	/* the CRC counts for CMD0 and CMD8 only (SPI mode) */
	xfer(cmd == CMD0 ? 0x95 : cmd == CMD8 ? 0x87 : 0x01);
	for (n = 0; n < 10; n++)
		if (!((r = xfer(0xFF)) & 0x80))
			break;
	return r;
}

/* The card's power off and on before atea talks to it (#577), as the
 * kernel's sd_power_cycle (board.c) and stock's furi_hal_sd_init: the
 * peripheral 3.3 V switch (PA3, on unless pulled low) off, the bus, card
 * detect and CS low so the card is not fed through its pins, 250 ms; then
 * all back, 100 ms.  A reset of the CPU alone never powers the card down,
 * so atea may meet a card left mid-command by the last start; the bench's
 * 128 GB SDXC, met that way, later answered the kernel's whole init as a
 * version 1 card (413 MB, byte addresses). */
static void sd_power_cycle(void)
{
	gpio_set(GPIOA, 3, 0);
	gpio_cfg(GPIOA, 3, MODE_OUT, 0, 0);
	gpio_set(GPIOD, 1, 0);
	gpio_set(GPIOB, 15, 0);
	gpio_set(GPIOC, 2, 0);
	gpio_set(GPIOC, 10, 0);
	gpio_set(GPIOC, 12, 0);
	gpio_cfg(GPIOD, 1, MODE_OUT, 0, 0);
	gpio_cfg(GPIOB, 15, MODE_OUT, 0, 0);
	gpio_cfg(GPIOC, 2, MODE_OUT, 0, 0);
	gpio_cfg(GPIOC, 10, MODE_OUT, 0, 0);
	delay_ms(250);
	gpio_set(GPIOC, 12, 1);			/* CS off */
	gpio_cfg(GPIOD, 1, MODE_AF, 0, 5);	/* SCK */
	gpio_cfg(GPIOB, 15, MODE_AF, 0, 5);	/* MOSI */
	gpio_cfg(GPIOC, 2, MODE_AF, 1, 5);	/* MISO */
	gpio_cfg(GPIOC, 10, MODE_IN, 1, 0);	/* card detect */
	gpio_cfg(GPIOA, 3, 3, 0, 0);		/* analog: the switch on */
	delay_ms(100);
}

static int sd_init(void *c)
{
	uint8_t ocr[4];
	uint32_t t;
	int i, v2, tries;

	(void) c;
	if (sd_ok)
		return 0;
	sd_power_cycle();
	spi_speed(DIV_INIT);
	for (tries = 0; ; tries++) {
		SD_CS(0);
		for (i = 0; i < 10; i++)
			xfer(0xFF);
		if (sd_cmd(CMD0, 0) == 1)
			break;
		if (tries == 40)
			return -1;
		SD_CS(0);
		delay_ms(10);
	}
	v2 = 0;
	if (!(sd_cmd(CMD8, 0x1AA) & 4)) {
		for (i = 0; i < 4; i++)
			ocr[i] = xfer(0xFF);
		if (ocr[2] != 1 || ocr[3] != 0xAA)
			return -1;
		v2 = 1;
	}
	t = DWT->CYCCNT;
	while (sd_cmd(ACMD41, v2 ? 0x40000000u : 0) != 0) {
		if (ms_since(t) > 1000)
			return -1;
		SD_CS(0);
		delay_ms(10);
	}
	sd_block_addr = 0;
	if (v2) {
		if (sd_cmd(CMD58, 0) != 0)
			return -1;
		for (i = 0; i < 4; i++)
			ocr[i] = xfer(0xFF);
		sd_block_addr = (ocr[0] & 0x40) != 0;
	}
	if (!sd_block_addr && sd_cmd(16, 512) != 0)
		return -1;
	SD_CS(0);
	xfer(0xFF);
	spi_speed(DIV_FAST);
	sd_ok = 1;
	return 0;
}

static int sd_read(void *c, gz_u32 sec, gz_u8 *buf)
{
	uint32_t t;
	unsigned i;
	uint8_t tok;

	(void) c;
	if (sd_cmd(CMD17, sd_block_addr ? sec : sec * 512) != 0)
		goto bad;
	t = DWT->CYCCNT;
	while ((tok = xfer(0xFF)) == 0xFF)
		if (ms_since(t) > 200)
			goto bad;
	if (tok != 0xFE)
		goto bad;
	for (i = 0; i < 512; i++)
		buf[i] = xfer(0xFF);
	xfer(0xFF);			/* the CRC, not checked */
	xfer(0xFF);
	SD_CS(0);
	xfer(0xFF);
	return 0;
bad:
	SD_CS(0);
	xfer(0xFF);
	return -1;
}

static int sd_write(void *c, gz_u32 sec, const gz_u8 *buf)
{
	uint32_t t;
	unsigned i;

	(void) c;
	if (sd_cmd(CMD24, sd_block_addr ? sec : sec * 512) != 0)
		goto bad;
	xfer(0xFF);
	xfer(0xFE);
	for (i = 0; i < 512; i++)
		xfer(buf[i]);
	xfer(0xFF);			/* the CRC: off in SPI mode */
	xfer(0xFF);
	if ((xfer(0xFF) & 0x1F) != 5)
		goto bad;
	t = DWT->CYCCNT;
	while (xfer(0xFF) != 0xFF)
		if (ms_since(t) > 1000)
			goto bad;
	SD_CS(0);
	xfer(0xFF);
	return 0;
bad:
	SD_CS(0);
	xfer(0xFF);
	return -1;
}

/*---------------------------------------------------------------- flash */
#define KEY1	0x45670123u
#define KEY2	0xCDEF89ABu
#define FLERRS	(FLASH_SR_OPERR | FLASH_SR_PROGERR | FLASH_SR_WRPERR | \
		 FLASH_SR_PGAERR | FLASH_SR_SIZERR | FLASH_SR_PGSERR | \
		 FLASH_SR_MISERR | FLASH_SR_FASTERR | FLASH_SR_RDERR | \
		 FLASH_SR_OPTVERR)

static int fl_wait(void)
{
	uint32_t sr, n;

	for (n = 0; FLASH->SR & FLASH_SR_BSY; )
		if (++n == 4000000u)
			return -1;
	sr = FLASH->SR;
	FLASH->SR = (sr & FLERRS) | FLASH_SR_EOP;
	for (n = 0; FLASH->SR & FLASH_SR_CFGBSY; )
		if (++n == 4000000u)
			return -1;
	return (sr & FLERRS) ? -1 : 0;
}

static int fl_unlock(void)
{
	uint32_t n;

	if (!(RCC->CR & RCC_CR_HSIRDY)) {	/* the controller's timing */
		RCC->CR |= RCC_CR_HSION;
		for (n = 0; !(RCC->CR & RCC_CR_HSIRDY); )
			if (++n == 1000000u)
				return -1;
	}
	if (FLASH->CR & FLASH_CR_LOCK) {
		FLASH->KEYR = KEY1;
		FLASH->KEYR = KEY2;
	}
	if (FLASH->CR & FLASH_CR_LOCK)
		return -1;
	(void) fl_wait();		/* old errors are not ours */
	return (FLASH->SR & (FLASH_SR_BSY | FLASH_SR_CFGBSY)) ? -1 : 0;
}

static void fl_done(void)
{
	uint32_t acr = FLASH->ACR & (FLASH_ACR_ICEN | FLASH_ACR_DCEN);

	if (FLASH->SR & (FLASH_SR_BSY | FLASH_SR_CFGBSY))
		return;
	FLASH->CR |= FLASH_CR_LOCK;
	FLASH->ACR &= ~(FLASH_ACR_ICEN | FLASH_ACR_DCEN);
	FLASH->ACR |= FLASH_ACR_ICRST | FLASH_ACR_DCRST;
	FLASH->ACR &= ~(FLASH_ACR_ICRST | FLASH_ACR_DCRST);
	FLASH->ACR |= acr;
}

#ifdef ATEA_CUTTEST
/* TEST BUILD ONLY (make ATEA_CUTTEST=1; #572, the power-cut test of the
 * user's decision 2026-12-02): atea resets itself in the middle of a flash
 * operation, the way a power cut would, once per start through five
 * stages kept in BKP7R (0xC7 in the top byte, the stage below):
 *   1 during the first page erase	2 during a programming in page 2
 *   3 during the 20th page erase	4 while the vector is programmed
 *   5 while the seal is programmed	6 no more cuts: the install finishes
 * It arms itself when it finds an update pending and BKP7R without its
 * mark, and clears BKP7R when an install is done.  The reset comes right
 * after the operation was started, before the flash controller finished:
 * the page or double word is left half done. */
#define CUT_MARK	0xC7000000u
static unsigned cut_erases, cut_progs;

static uint32_t cut_get(void)
{
	RCC->APB1ENR1 |= RCC_APB1ENR1_RTCAPBEN;
	(void) RCC->APB1ENR1;
	return RTC->BKP7R;
}

static void cut_set(uint32_t v)
{
	RCC->APB1ENR1 |= RCC_APB1ENR1_RTCAPBEN;
	(void) RCC->APB1ENR1;
	PWR->CR1 |= PWR_CR1_DBP;
	RTC->BKP7R = v;
	(void) RTC->BKP7R;
	PWR->CR1 &= ~PWR_CR1_DBP;
}

static unsigned cut_stage(void)
{
	uint32_t v = cut_get();

	return (v & 0xFF000000u) == CUT_MARK ? v & 0xFF : 0;
}

/* The operation has been started: note the next stage, then the reset. */
static void cut_now(void)
{
	cut_set(CUT_MARK | (cut_stage() + 1));
	NVIC_SystemReset();
}
#endif

static int fl_erase(void *c, gz_u32 addr)
{
	int r;

	(void) c;
	if (addr % 4096 || addr < SYS || fl_unlock() < 0) {
		fl_done();
		return -1;
	}
	FLASH->CR = (FLASH->CR & ~FLASH_CR_PNB) | FLASH_CR_PER |
		    (((addr - FLASH_BASE) / 4096) << FLASH_CR_PNB_Pos);
	FLASH->CR |= FLASH_CR_STRT;
#ifdef ATEA_CUTTEST
	cut_erases++;
	if ((cut_stage() == 1 && cut_erases == 1)
	    || (cut_stage() == 3 && cut_erases == 20))
		cut_now();
#endif
	r = fl_wait();
	FLASH->CR &= ~(FLASH_CR_PER | FLASH_CR_PNB);
	fl_done();
	return r;
}

/* The first page's vector (8 bytes at SYS) is programmed last by the core;
 * nothing below SYS is ever written. */
static int fl_prog(void *c, gz_u32 dst, const gz_u8 *s, gz_u32 len)
{
	uint32_t w0, w1;
	int r = 0;

	(void) c;
	if (dst % 8 || len % 8 || dst < SYS || fl_unlock() < 0) {
		fl_done();
		return -1;
	}
	FLASH->CR |= FLASH_CR_PG;
	for (; len > 0; len -= 8, dst += 8, s += 8) {
		w0 = s[0] | s[1] << 8 | s[2] << 16 | (uint32_t) s[3] << 24;
		w1 = s[4] | s[5] << 8 | s[6] << 16 | (uint32_t) s[7] << 24;
		if (w0 == 0xFFFFFFFFu && w1 == 0xFFFFFFFFu)
			continue;
		__disable_irq();
		*(volatile uint32_t *) dst = w0;
		*(volatile uint32_t *) (dst + 4) = w1;
#ifdef ATEA_CUTTEST
		cut_progs++;
		if ((cut_stage() == 2 && cut_erases >= 2 && cut_progs > 100)
		    || (cut_stage() == 4 && dst == SYS)
		    || (cut_stage() == 5 && dst == SYS + ATEA_SEAL_OFF))
			cut_now();
#endif
		__enable_irq();
		if ((r = fl_wait()) < 0)
			break;
	}
	FLASH->CR &= ~FLASH_CR_PG;
	fl_done();
	return r;
}

/* How far atea may write: below the radio stack (the secure flash
 * start SFSA, the pages CPU2 owns), and below the installed programs'
 * cache the system manages itself. */
static uint32_t sys_end(void)
{
	uint32_t sfsa = FLASH_BASE + (FLASH->SFR & FLASH_SFR_SFSA) * 4096;

	return sfsa > SYS && sfsa < SYSEND_DEF ? sfsa : SYSEND_DEF;
}

/*---------------------------------------------------------------- state */
static gz_u32 bkp_get(void *c)
{
	(void) c;
	RCC->APB1ENR1 |= RCC_APB1ENR1_RTCAPBEN;
	(void) RCC->APB1ENR1;
	return RTC->BKP9R;
}

static void bkp_set(void *c, gz_u32 v)
{
	(void) c;
	RCC->APB1ENR1 |= RCC_APB1ENR1_RTCAPBEN;
	(void) RCC->APB1ENR1;
	PWR->CR1 |= PWR_CR1_DBP;
	RTC->BKP9R = v;
	(void) RTC->BKP9R;
	PWR->CR1 &= ~PWR_CR1_DBP;
}

/*---------------------------------------------------------------- LCD */
extern const unsigned char font_4x6[95][6];
static uint8_t fb[8 * 128];

static void lcd_cmds(const uint8_t *cmd, unsigned n)
{
	LCD_DATA(0);
	LCD_CS(1);
	while (n--)
		xfer(*cmd++);
	spi_idle();
	LCD_CS(0);
}

static int i2c_write(uint8_t reg, uint8_t val)
{
	uint32_t t = DWT->CYCCNT;

	while (I2C1->ISR & I2C_ISR_BUSY)
		if (ms_since(t) > 5)
			return -1;
	I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
	I2C1->CR2 = (0x30u << 1) | (2u << I2C_CR2_NBYTES_Pos) |
		    I2C_CR2_AUTOEND | I2C_CR2_START;
	while (!(I2C1->ISR & I2C_ISR_TXIS))
		if ((I2C1->ISR & I2C_ISR_NACKF) || ms_since(t) > 5)
			goto out;
	I2C1->TXDR = reg;
	while (!(I2C1->ISR & I2C_ISR_TXIS))
		if ((I2C1->ISR & I2C_ISR_NACKF) || ms_since(t) > 5)
			goto out;
	I2C1->TXDR = val;
out:
	while (!(I2C1->ISR & I2C_ISR_STOPF))
		if (ms_since(t) > 10)
			break;
	I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
	return 0;
}

static int lcd_up;

static void lcd_init(void)
{
	static const uint8_t erc[] =
		{ 0xE2, 0xA2, 0xA0, 0xC8, 0x40, 0x25, 0x81, 0x20, 0x2F, 0xA4, 0xAF };
	static const uint8_t mgg[] =
		{ 0xE2, 0xA2, 0xA0, 0xC8, 0x40, 0x26, 0x81, 0x1C, 0x2F, 0xA4, 0xAF };
	const volatile uint8_t *otp = (const volatile uint8_t *) OTP_AREA_BASE;
	int is_mgg = otp[0] == 0xBE && otp[1] == 0xBA && otp[2] == 2 &&
		     otp[12] == 2;

	if (lcd_up)
		return;
	lcd_up = 1;
	spi_speed(DIV_FAST);
	SD_CS(0);
	LCD_RST(1);
	delay_ms(1);
	LCD_RST(0);
	delay_ms(1);
	if (is_mgg)
		lcd_cmds(mgg, sizeof mgg);
	else
		lcd_cmds(erc, sizeof erc);
	/* the backlight: LP5562 on I2C1, the stock register sequence */
	RCC->APB1ENR1 |= RCC_APB1ENR1_I2C1EN;
	(void) RCC->APB1ENR1;
	gpio_cfg(GPIOA, 9, MODE_AF, 0, 4);
	gpio_cfg(GPIOA, 10, MODE_AF, 0, 4);
	GPIOA->OTYPER |= (1u << 9) | (1u << 10);
	I2C1->CR1 = 0;
	I2C1->TIMINGR = 0x10707DBC;	/* the system's: 100 kHz at 64 MHz, 75 here */
	I2C1->CR1 = I2C_CR1_PE;
	i2c_write(0x0D, 0xFF);
	i2c_write(0x08, 0x61);
	i2c_write(0x70, 0x00);
	i2c_write(0x00, 0xC0);
	delay_ms(1);
	i2c_write(0x0F, 150);
	i2c_write(0x0E, 255);
}

static void lcd_flush(void)
{
	uint8_t a[3];
	unsigned p;
	uint8_t had_sd = !(GPIOC->ODR & (1u << 12));

	(void) had_sd;
	for (p = 0; p < 8; p++) {
		a[0] = 0xB0 | p;
		a[1] = 0x10;
		a[2] = 0x00;
		lcd_cmds(a, 3);
		LCD_DATA(1);
		LCD_CS(1);
		{
			unsigned i;

			for (i = 0; i < 128; i++)
				xfer(fb[p * 128 + i]);
		}
		spi_idle();
		LCD_CS(0);
	}
}

static void put_char(unsigned x, unsigned y, char ch)
{
	const unsigned char *g;
	unsigned r, c;

	if (ch < 32 || ch > 126)
		ch = '?';
	g = font_4x6[ch - 32];
	for (r = 0; r < 6; r++)
		for (c = 0; c < 4; c++)
			if (g[r] & (0x80 >> c))
				fb[((y + r) >> 3) * 128 + x + c] |=
					1 << ((y + r) & 7);
}

/* Twice the font's size, as the system's DFU screen (board.c dfu_text2). */
static void put_big(unsigned x, unsigned y, const char *s)
{
	unsigned r, c;

	for (; *s; s++, x += 8)
		for (r = 0; r < 12; r++)
			for (c = 0; c < 8; c++)
				if (font_4x6[*s - 32][r >> 1] & (0x80 >> (c >> 1)))
					fb[((y + r) >> 3) * 128 + x + c] |=
						1 << ((y + r) & 7);
}

/* What goes on while an update is written (messages of atea.c that start
 * with ATEA_NOW): the words of the DFU screen, and the message below. */
static void updating(const char *msg)
{
	unsigned x = 0;

	memset(fb, 0, sizeof fb);
	put_big(16, 14, "Galtzagorria");
	put_big(20, 30, "updating...");
	while (msg[x])
		x++;
	for (x = (128 - 4 * x) / 2; *msg; msg++, x += 4)
		put_char(x, 52, *msg);
	lcd_flush();
}

/* A title bar and the message in lines of 30 columns, broken at spaces
 * and full stops where it can. */
static void screen(const char *msg, const char *hint)
{
	unsigned x, y = 10, i, n, brk;
	const char *p = msg;

	memset(fb, 0, sizeof fb);
	for (i = 0; i < 4; i++)
		put_char(2 + 4 * i, 1, "atea"[i]);
	for (i = 0; i < 128; i++)		/* the bar: black, text white */
		fb[i] ^= 0xFF;
	while (*p && y < 52) {
		for (n = 0, brk = 0; p[n] && n < 30; n++)
			if (p[n] == ' ' || p[n] == '.')
				brk = n + 1;
		if (p[n] && brk)
			n = brk;
		for (x = 0, i = 0; i < n; i++, x += 4)
			put_char(2 + x, y, p[i]);
		p += n;
		while (*p == ' ')
			p++;
		y += 7;
	}
	for (x = 0, p = hint; *p; p++, x += 4)
		put_char(2 + x, 57, *p);
	lcd_flush();
}

static void say(void *c, const char *msg)
{
	(void) c;
	lcd_init();
	if (*msg == ATEA_NOW)
		updating(msg + 1);
	else
		screen(msg, "");
}

/* OK within 30 s: 1. */
static int ask(void *c, const char *msg)
{
	uint32_t t = DWT->CYCCNT;

	(void) c;
	lcd_init();
	screen(msg, "OK: yes   Back: no");
	while (ms_since(t) < 30000) {
		if (buttons() & B_OK) {
			delay_ms(30);
			if (buttons() & B_OK)
				return 1;
		}
		if (buttons() & B_BACK)
			return 0;
	}
	return 0;
}

/*---------------------------------------------------------------- jumps */
static void jump_dfu(void)
{
	const volatile uint32_t *sm = (const volatile uint32_t *) SYSMEM;
	uint32_t sp = sm[0], pc = sm[1];

	SYSCFG->MEMRMP = (SYSCFG->MEMRMP & ~SYSCFG_MEMRMP_MEM_MODE) |
			 SYSCFG_MEMRMP_MEM_MODE_0;
	SCB->VTOR = SYSMEM;
	__set_MSP(sp);
	((void (*)(void)) pc)();
	for (;;) ;
}

static void jump_sys(void)
{
	const uint32_t *v = (const uint32_t *) SYS;

	__disable_irq();
	SCB->VTOR = SYS;
	__set_MSP(v[0]);
	((void (*)(void)) v[1])();
	for (;;) ;
}

/* Left held at power-on: the ROM loader (as board.c hal_early_boot; the
 * Left button's RC network needs a few ms to settle). */
static int left_held(void)
{
	volatile uint32_t k;
	int left;

	for (k = 0; k < 2000; k++) ;
	left = (buttons() & B_LEFT) != 0;
	if (left) {
		for (k = 0; k < 40000; k++) ;
		left = (buttons() & B_LEFT) != 0;
	}
	return left;
}

/* A stop: the message stays; OK goes to the ROM loader for a DFU flash,
 * Back starts the whole thing again. */
static void stop(void)
{
	lcd_init();
	for (;;) {
		if (buttons() & B_OK) {
			delay_ms(30);
			if (buttons() & B_OK) {
				jump_dfu();
			}
		}
		if (buttons() & B_BACK) {
			delay_ms(30);
			if (buttons() & B_BACK)
				NVIC_SystemReset();
		}
	}
}

static struct atea_hw hw = {
	0, sd_init, sd_read, sd_write, (const gz_u8 *) FLASH_BASE, FLASH_BASE,
	fl_erase, fl_prog, bkp_get, bkp_set, say, ask
};

void atea_main(void)
{
	int r;
	uint32_t csr;
	const uint32_t *v = (const uint32_t *) SYS;

	/* The ROM loader leaves the flash controller stuck after "leave":
	 * one reset clears it (as hal_early_boot does for the system). */
	csr = RCC->CSR;
	if ((FLASH->SR & FLASH_SR_CFGBSY) && !(csr & RCC_CSR_SFTRSTF)) {
		RCC->CSR = csr | RCC_CSR_RMVF;
		NVIC_SystemReset();
	}
	/* The fast path touches nothing but the backup register. */
	if (v[0] != 0xFFFFFFFFu && v[1] != 0xFFFFFFFFu &&
	    (bkp_get(0) & (ATEA_BKP_MASK | ATEA_BKP_PEND | ATEA_BKP_ARMED)) ==
	    ATEA_BKP_MAGIC &&
	    ((const uint32_t *) (SYS + ATEA_META_OFF))[0] == ATEA_META_MAGIC &&
	    ((const uint32_t *) (SYS + ATEA_SEAL_OFF))[0] == 0 &&
	    ((const uint32_t *) (SYS + ATEA_SEAL_OFF))[1] == 0)
		jump_sys();

	gpio_init();
	clock_fast();
	spi_init();
	if (left_held())
		jump_dfu();
#ifdef ATEA_CUTTEST
	if ((bkp_get(0) & ATEA_BKP_PEND) && cut_stage() == 0)
		cut_set(CUT_MARK | 1);		/* arm: an update to cut */
#endif
	r = atea_step(&hw, SYS, sys_end(), keys, GZ_NKEYS, "flipper-f7");
#ifdef ATEA_CUTTEST
	if (r == ATEA_DONE)
		cut_set(0);
#endif
	if (r == ATEA_STOP)
		stop();
	if (r == ATEA_DONE) {
		updating("Starting the new system");
		delay_ms(300);
		NVIC_SystemReset();
	}
	clock_slow();
	jump_sys();
}

/*---------------------------------------------------------------- start */
static void dfu_handler(void)
{
	jump_dfu();
}

void Reset_Handler(void)
{
	uint32_t *p;

	for (p = &_sbss; p < &_ebss; p++)
		*p = 0;
	atea_main();
	for (;;) ;
}

__attribute__((section(".isr_vector"), used))
void (*const vector_table[16])(void) = {
	(void (*)(void)) &_estack,
	Reset_Handler,
	dfu_handler,	/* NMI */
	dfu_handler,	/* HardFault */
	dfu_handler, dfu_handler, dfu_handler,
	0, 0, 0, 0,
	dfu_handler, dfu_handler, 0, dfu_handler, dfu_handler,
};
