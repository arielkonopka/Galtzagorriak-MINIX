/* usbtest.c - PC test of the USB device side (hal/flipper/usb.c, the CDC
 * serial port, on vendor/libusb_stm32/src/usbd_core.c) against a hostile
 * USB host (security review 2026-11-16).
 *
 * Both files are compiled unchanged (the interrupt masking is compiled
 * out); the hardware driver below them is a model of the STM32 USB
 * peripheral, driven by a random "host": SETUP packets with any fields,
 * control data, bulk data, endpoint halts, resets, suspends, and the
 * console reading and writing meanwhile.  Checked, under ASan/UBSan:
 *   - no memory error (descriptors and buffers are never overrun);
 *   - no packet longer than its endpoint, no control IN data longer than
 *     the host asked for;
 *   - every byte the host sent on the bulk endpoint reaches hal_usb_getc,
 *     in order, none lost or invented (flow control), and the receive
 *     ring never holds more than its size.
 * Exit status: the number of failures.  Run: make -C tests/host
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stm32wbxx.h"
#include "usb.h"
#include "hal.h"

RCC_TypeDef t_rcc = { 0, 3u << RCC_PLLCFGR_PLLSRC_Pos };
PWR_TypeDef t_pwr;
GPIO_TypeDef t_gpioa;

/* the kernel's HID event hook (T28b): not observed here */
void hid_event(unsigned what) { (void) what; }
/* the MTP line's hook (T29b): counted */
static long n_line_ev;
void line_event(void) { n_line_ev++; }
/* the Bluetooth HID routing (#540, board.c): no Bluetooth host here */
int hal_ble_hid_on(void) { return 0; }
int hal_ble_hid_send(unsigned kind, const unsigned char *rep, unsigned n)
{ (void) kind; (void) rep; (void) n; return -1; }

#define NEP	8
static struct {
	int size;			/* 0: not configured */
	uint8_t out[64];		/* OUT/SETUP packet waiting (NAK) */
	int out_len;			/* -1: none */
	int in_busy, in_len;		/* IN packet loaded, not yet taken */
	int stalled;
} ep[NEP];
static int fails, pend_ev = -1, pend_ep;
/* what the device wrote into the IN endpoints (the MTP test, T29b) */
static int pk_n, cap_n;
static struct { int ep, len; uint8_t d[64]; } pk[64];
static uint8_t cap[512];		/* control IN data */
static int cap_on;
static long iter, n_ctl_in, n_rx, n_tx;

/* What the host expects on the control pipe. */
static int ctl_in_left = -1;		/* IN bytes still allowed */

/* Bulk OUT data sent by the host and not yet read by the console. */
#define SENT_MAX	(1 << 20)
static uint8_t *sent;
static unsigned sent_h, sent_t;

static void fail(const char *why)
{
	if (fails++ < 20) printf("FAIL at step %ld: %s\n", iter, why);
}

/* ---- the model of the USB peripheral (usbd_driver) ---- */
static uint32_t m_getinfo(void) { return USBD_HW_ENABLED; }
static void m_enable(bool on) { (void) on; }
static uint8_t m_connect(bool on) { (void) on; return usbd_lane_sdp; }
static void m_setaddr(uint8_t a) { (void) a; }

static bool m_ep_config(uint8_t e, uint8_t type, uint16_t size)
{
	(void) type;
	if (size > 64) fail("endpoint configured larger than 64 bytes");
	ep[e & 7].size = size;
	ep[e & 7].out_len = -1;
	ep[e & 7].in_busy = 0;
	ep[e & 7].stalled = 0;
	return true;
}

static void m_ep_deconfig(uint8_t e)
{
	ep[e & 7].size = 0;
	ep[e & 7].out_len = -1;
	ep[e & 7].in_busy = 0;
}

static int32_t m_ep_read(uint8_t e, void *buf, uint16_t blen)
{
	int n = ep[e & 7].out_len;

	if (n < 0) return -1;			/* nothing there */
	if (n > blen) n = blen;			/* the rest is dropped */
	if (n > 0) memcpy(buf, ep[e & 7].out, n);
	ep[e & 7].out_len = -1;
	return n;
}

static int32_t m_ep_write(uint8_t e, const void *buf, uint16_t blen)
{
	static uint8_t sink[64];
	int i = e & 7;

	if (!ep[i].size) return -1;
	if (ep[i].in_busy) return -1;		/* still VALID: refused */
	if (ep[i].stalled && i != 0) return -1;	/* halted: refused */
	if (blen > ep[i].size) {
		fail("IN packet longer than the endpoint");
		return -1;
	}
	if (blen) memcpy(sink, buf, blen);	/* ASan: the source is real */
	if (i == 0 && cap_on && cap_n + blen <= (int) sizeof cap)
		memcpy(cap + cap_n, buf, blen), cap_n += blen;
	if (i >= 4 && pk_n < 64) {
		pk[pk_n].ep = i;
		pk[pk_n].len = blen;
		memcpy(pk[pk_n++].d, buf, blen);
	}
	if (i == 0 && ctl_in_left >= 0) {
		ctl_in_left -= blen;
		if (ctl_in_left < 0) fail("control IN data beyond wLength");
	}
	ep[i].in_busy = 1;
	ep[i].in_len = blen;
	if (i == 0) n_ctl_in += blen;
	if (i == 1) n_tx += blen;
	return blen;
}

/* A halt takes the packet in flight with it, and no completion event
 * comes (K5); a halted IN endpoint takes no packet. */
static void m_ep_setstall(uint8_t e, bool s)
{
	ep[e & 7].stalled = s;
	if (e & 0x80) ep[e & 7].in_busy = 0;
}
static bool m_ep_isstalled(uint8_t e) { return ep[e & 7].stalled; }

static void m_poll(usbd_device *dev, usbd_evt_callback cb)
{
	int ev = pend_ev;

	if (ev < 0) return;
	pend_ev = -1;
	cb(dev, ev, pend_ep);
}

static uint16_t m_frame(void) { return 0; }

static uint16_t m_serial(void *buffer)
{
	memset(buffer, 0, 18);
	return 18;
}

const struct usbd_driver usbd_devfs = {
	m_getinfo, m_enable, m_connect, m_setaddr, m_ep_config, m_ep_deconfig,
	m_ep_read, m_ep_write, m_ep_setstall, m_ep_isstalled, m_poll,
	m_frame, m_serial,
};

static void event(int ev, int e)
{
	pend_ev = ev;
	pend_ep = e;
	hal_usb_poll();
}

/* ---- the host ---- */
static void send_setup(void)
{
	static const uint8_t types[] = { 0x00, 0x80, 0x01, 0x81, 0x02, 0x82,
		0x21, 0xA1, 0x40, 0xC0, 0x22, 0xFF };
	uint8_t *s = ep[0].out;
	uint16_t len;

	s[0] = types[rand() % sizeof types];
	s[1] = rand() % 4 ? rand() % 13 : (rand() % 3 ? 0x20 + rand() % 4
								: rand());
	s[2] = rand();
	s[3] = rand() % 2 ? rand() % 4 : rand();	/* descriptor type */
	s[4] = rand() % 3 ? rand() % 3 : rand();
	s[5] = rand() % 3 ? 0x80 * (rand() % 2) : rand();
	len = rand() % 3 ? rand() % 140 : (uint16_t) rand();
	s[6] = len;
	s[7] = len >> 8;
	ep[0].out_len = rand() % 16 ? 8 : rand() % 9;	/* short: invalid */
	ep[0].in_busy = 0;
	ctl_in_left = (s[0] & 0x80) ? len : -1;
	event(usbd_evt_epsetup, 0);
}

static void send_bulk(void)
{
	int n = rand() % 65, i;

	if (!ep[1].size || ep[1].out_len >= 0) return;	/* host: NAKed */
	if (sent_h - sent_t + n > SENT_MAX) return;
	for (i = 0; i < n; i++) {
		ep[1].out[i] = rand();
		sent[sent_h++ % SENT_MAX] = ep[1].out[i];
	}
	ep[1].out_len = n;
	event(usbd_evt_eprx, 1);
}

static void console_reads(void)
{
	int n = rand() % 100, c;

	while (n-- > 0 && (c = hal_usb_getc()) >= 0) {
		if (sent_t == sent_h) {
			fail("hal_usb_getc returned a byte nobody sent");
			return;
		}
		n_rx++;
		if (c != sent[sent_t++ % SENT_MAX]) {
			fail("received byte differs from the one sent");
			return;
		}
	}
}


/* ---- MTP (T29b): the descriptors, the framed stream, the IN packets ---- */
#define CHECK(c, why) do { if (!(c)) fail(why); } while (0)

static void setup(const uint8_t *req)
{
	memcpy(ep[0].out, req, 8);
	ep[0].out_len = 8;
	ep[0].in_busy = 0;
	ctl_in_left = (req[0] & 0x80) ? req[6] | req[7] << 8 : -1;
	event(usbd_evt_epsetup, 0);
}

/* A control IN request: what the device sent. */
static int ctl_get(const uint8_t *req)
{
	cap_n = 0;
	cap_on = 1;
	setup(req);
	while (ep[0].in_busy) {
		ep[0].in_busy = 0;
		event(usbd_evt_eptx, 0x80);
	}
	cap_on = 0;
	ep[0].out_len = 0;			/* the status stage */
	event(usbd_evt_eprx, 0);
	ep[0].in_busy = 0;
	return cap_n;
}

/* A control OUT request with its data. */
static void ctl_put(const uint8_t *req, const uint8_t *data, int n)
{
	setup(req);
	if (n > 0) {
		memcpy(ep[0].out, data, n);
		ep[0].out_len = n;
		event(usbd_evt_eprx, 0);
	}
	ep[0].in_busy = 0;
}

static void host_packet(const uint8_t *d, int n)	/* bulk OUT of MTP */
{
	memcpy(ep[4].out, d, n);
	ep[4].out_len = n;
	event(usbd_evt_eprx, 4);
}

static int line_read(uint8_t *buf, int max)
{
	int n = 0, c;

	while (n < max && (c = hal_line_getc()) >= 0) buf[n++] = c;
	return n;
}

static void in_done(int e)			/* the host took an IN packet */
{
	if (ep[e & 7].in_busy) {
		ep[e & 7].in_busy = 0;
		event(usbd_evt_eptx, e);
	}
}

void hal_delay_ms(uint32_t ms) { (void) ms; }

/* #572: no MTP interface until USB files is switched on */
static void files_off_test(void)
{
	static const uint8_t cfg[] = { 0x80, 6, 0, 2, 0, 0, 0xFF, 0 };
	static const uint8_t ostr[] = { 0x80, 6, 0xEE, 3, 0, 0, 0xFF, 0 };
	int n, i, cls6 = 0;

	CHECK(hal_usb_files(-1) == 0, "USB files off at start");
	n = ctl_get(cfg);
	CHECK(n == (cap[2] | cap[3] << 8), "config length differs from wTotalLength (files off)");
	CHECK(n >= 9 && cap[4] == 3, "three interfaces with USB files off");
	for (i = 0; i + 1 < n && cap[i] > 0; i += cap[i])
		if (cap[i + 1] == 4 && cap[i + 5] == 6) cls6 = 1;
	CHECK(!cls6, "no still image interface with USB files off");
	CHECK(ctl_get(ostr) == 0, "no Microsoft OS string with USB files off");
	CHECK(hal_usb_files(1) == 1, "USB files on");
}

/* K5: the host halts the console's IN endpoint with a packet in flight,
 * then clears the halt: output goes on (it stopped until a USB reset). */
static void halt_test(void)
{
	long before;

	ep[1].in_busy = 0;
	event(usbd_evt_eptx, 0x81);		/* whatever was out: taken */
	while (ep[1].in_busy) {
		ep[1].in_busy = 0;
		event(usbd_evt_eptx, 0x81);
	}
	CHECK(hal_usb_write("kaixo", 5) == 5 && ep[1].in_busy,
	      "a packet in flight");
	memcpy(ep[0].out, "\x02\x03\x00\x00\x81\x00\x00\x00", 8);
	ep[0].out_len = 8;
	event(usbd_evt_epsetup, 0);		/* SET_FEATURE(ENDPOINT_HALT) */
	ep[0].in_busy = 0;
	CHECK(ep[1].stalled, "the IN endpoint is halted");
	before = n_tx;
	(void) hal_usb_write("agur", 4);
	CHECK(n_tx == before, "nothing goes out of a halted endpoint");
	memcpy(ep[0].out, "\x02\x01\x00\x00\x81\x00\x00\x00", 8);
	ep[0].out_len = 8;
	event(usbd_evt_epsetup, 0);		/* CLEAR_FEATURE */
	ep[0].in_busy = 0;
	CHECK(!ep[1].stalled, "the halt is cleared");
	CHECK(n_tx == before + 4, "K5: output goes on after the halt");
	ep[1].in_busy = 0;
	event(usbd_evt_eptx, 0x81);
}

static void mtp_test(void)
{
	static const uint8_t cfg[] = { 0x80, 6, 0, 2, 0, 0, 0xFF, 0 };
	static const uint8_t ostr[] = { 0x80, 6, 0xEE, 3, 0, 0, 0xFF, 0 };
	static const uint8_t compat[] = { 0xC0, 0x4D, 0, 0, 4, 0, 0xFF, 0 };
	static const uint8_t cancel[] = { 0x21, 0x64, 0, 0, 3, 0, 6, 0 };
	static const uint8_t status[] = { 0xA1, 0x66, 0, 0, 3, 0, 4, 0 };
	static const uint8_t bad[] = { 0xA1, 0x65, 0, 0, 3, 0, 4, 0 };
	uint8_t b[300], p[64], frame[80];
	int n, i, nep = 0, mtpif = 0;

	/* the configuration: four interfaces, the last the still image class */
	n = ctl_get(cfg);
	CHECK(n == (b[0] = 0, cap[2] | cap[3] << 8), "config length differs from wTotalLength");
	CHECK(n >= 9 && cap[4] == 4, "four interfaces");
	for (i = 0; i + 1 < n && cap[i] > 0; i += cap[i]) {
		if (cap[i + 1] == 4 && cap[i + 2] == 3) {
			mtpif = 1;
			CHECK(cap[i + 4] == 3 && cap[i + 5] == 6 && cap[i + 6] == 1
			      && cap[i + 7] == 1, "interface 3: class 6, 1, 1");
		} else if (mtpif && cap[i + 1] == 5) {
			nep++;
			CHECK(cap[i + 2] == 0x04 || cap[i + 2] == 0x84
			      || cap[i + 2] == 0x85, "MTP endpoint address");
			CHECK(cap[i + 4] == 64 || cap[i + 2] == 0x85, "bulk packets of 64");
		}
	}
	CHECK(mtpif && nep == 3, "MTP interface with three endpoints");
	/* the Microsoft OS string and the extended compat ID name MTP */
	n = ctl_get(ostr);
	CHECK(n == 18 && cap[0] == 18 && cap[1] == 3 && cap[16] == 0x4D
	      && cap[17] == 0, "OS string descriptor MSFT100 + vendor code");
	CHECK(n == 18 && memcmp(cap + 2, "M\0S\0F\0T\0" "1\0" "0\0" "0\0", 14) == 0,
	      "OS string text MSFT100");
	n = ctl_get(compat);
	CHECK(n == 40 && cap[0] == 40 && cap[6] == 4 && cap[16] == 3
	      && memcmp(cap + 18, "MTP", 4) == 0, "extended compat ID names interface 3 MTP");
	n = ctl_get(status);
	CHECK(n == 4 && cap[0] == 4 && cap[2] == 0x01 && cap[3] == 0x20,
	      "Get Device Status: OK");
	n = ctl_get(bad);
	CHECK(n == 0, "no extended event data");

	/* host -> mtpd: one frame per packet, a header and the bytes */
	pk_n = 0;
	memset(p, 0, sizeof p);
	for (i = 0; i < 64; i++) p[i] = i + 1;
	host_packet(p, 5);
	n = line_read(b, sizeof b);
	CHECK(n == 7 && b[0] == 5 && b[1] == 0 && !memcmp(b + 2, p, 5), "frame of 5 bytes");
	host_packet(p, 64);
	n = line_read(b, sizeof b);
	CHECK(n == 66 && b[0] == 64 && b[1] == 0 && !memcmp(b + 2, p, 64), "frame of 64 bytes");
	/* a second packet while the first is unread stays in the endpoint */
	host_packet(p, 3);
	host_packet(p + 10, 4);			/* refused by the model: ignored */
	CHECK(ep[4].out_len == 4, "second packet waits in the endpoint");
	n = hal_line_getc();			/* the first byte of frame 1 */
	CHECK(n == 3, "frame header, low byte");
	n = line_read(b, 2);
	CHECK(n == 2 && b[0] == 0 && b[1] == 1, "frame header high byte, first data");
	n = line_read(b, sizeof b);		/* the rest: 2 bytes, then... */
	CHECK(n == 2 + 2 + 4 && b[0] == 2 && b[1] == 3 && b[2] == 4 && b[3] == 0
	      && b[4] == 11 && b[7] == 14, "the waiting packet follows, in order");
	CHECK(!hal_line_avail(), "nothing left");

	/* Cancel is a frame of its own, between frames, once mtpd has been
	 * talking */
	ctl_put(cancel, (const uint8_t *) "\x01\x40\x01\x00\x00\x00", 6);
	n = line_read(b, sizeof b);
	CHECK(n == 2 && b[0] == 0xFF && b[1] == 0xFF, "Cancel: frame 0xFFFF");
	/* a bus reset: the hangup frame, once */
	event(usbd_evt_reset, 0);
	n = line_read(b, sizeof b);
	CHECK(n == 2 && b[0] == 0 && b[1] == 0, "gone host: hangup frame");
	n = line_read(b, sizeof b);
	CHECK(n == 0, "the hangup only once");
	/* no hangup for a stream that never started */
	event(usbd_evt_reset, 0);
	n = line_read(b, sizeof b);
	CHECK(n == 0, "no hangup without traffic");
	n = ctl_get(cfg);			/* re-enumerate and configure */
	setup((const uint8_t *) "\x00\x09\x01\x00\x00\x00\x00\x00");
	ep[0].in_busy = 0;
	CHECK(ep[4].size == 64 && ep[5].size == 16, "MTP endpoints configured");

	/* mtpd -> host: frames of bytes into 64 byte packets, F_END ends the
	 * transfer (a short packet, or a zero length packet) */
	hal_line_open();
	pk_n = 0;
	memset(frame, 0xA5, sizeof frame);
	frame[0] = 12; frame[1] = 0x40;			/* 12 B, last */
	CHECK(hal_line_write(frame, 14) == 14, "12 byte container taken");
	CHECK(pk_n == 1 && pk[0].ep == 4 && pk[0].len == 12, "short packet of 12");
	in_done(0x84);
	pk_n = 0;
	frame[0] = 64; frame[1] = 0x40;			/* 64 B, last: + ZLP */
	CHECK(hal_line_write(frame, 66) == 66, "64 byte container taken");
	CHECK(pk_n == 1 && pk[0].len == 64, "full packet first");
	in_done(0x84);
	CHECK(pk_n == 2 && pk[1].len == 0 && pk[1].ep == 4, "then the zero length packet");
	in_done(0x84);
	/* a container of 200 bytes in two frames (150 + 50, F_END on the
	 * last), written while the endpoint is busy half of the time: the
	 * writer is told to wait, goes on when a packet is taken, and the
	 * packets are 64, 64, 64, 8 with the bytes in order */
	pk_n = 0;
	{
		uint8_t src[2 + 150 + 2 + 50], got[200];
		unsigned done = 0, tries = 0, g = 0;
		int k;

		src[0] = 150 & 0xFF; src[1] = 0;
		for (k = 0; k < 150; k++) src[2 + k] = k;
		src[152] = 50; src[153] = 0x40;
		for (k = 0; k < 50; k++) src[154 + k] = 150 + k;
		while (done < sizeof src && tries++ < 100) {
			k = hal_line_write(src + done, sizeof src - done);
			CHECK(k >= 0 && (unsigned) k <= sizeof src - done, "write count");
			done += k;
			if (done < sizeof src) {
				CHECK(!hal_line_room(), "short write: no room");
				in_done(0x84);
				CHECK(hal_line_room() || ep[4].in_busy, "room after a packet left");
			}
		}
		in_done(0x84);
		in_done(0x84);
		CHECK(done == sizeof src, "all of the container written");
		CHECK(pk_n == 4 && pk[0].len == 64 && pk[1].len == 64
		      && pk[2].len == 64 && pk[3].len == 8, "packets 64, 64, 64, 8");
		for (k = 0; k < pk_n && k < 4; k++) {
			memcpy(got + g, pk[k].d, pk[k].len);
			g += pk[k].len;
		}
		for (k = 0; k < 200 && g == 200; k++)
			if (got[k] != (uint8_t) k) { fail("bytes out of order"); break; }
	}

	/* an event frame goes to the interrupt endpoint, in one piece */
	hal_line_open();
	in_done(0x84);
	pk_n = 0;
	frame[0] = 16; frame[1] = 0x80;
	for (i = 0; i < 16; i++) frame[2 + i] = 0x40 + i;
	CHECK(hal_line_write(frame, 18) == 18, "event frame taken");
	CHECK(pk_n == 1 && pk[0].ep == 5 && pk[0].len == 16 && pk[0].d[15] == 0x4F,
	      "event on the interrupt endpoint");
	/* a second event while the first is still in the endpoint: dropped */
	hal_line_write(frame, 18);
	CHECK(pk_n == 1, "events are not queued");
	in_done(0x85);

	/* no host: nothing waits */
	event(usbd_evt_susp, 0);
	frame[0] = 8; frame[1] = 0x40;
	CHECK(hal_line_write(frame, 10) == 10, "dropped on a suspended bus, all consumed");
	CHECK(hal_line_room(), "room on a suspended bus");
	event(usbd_evt_wkup, 0);
}

/* #593: what an mtpd that has not heard of the gone host yet still writes
 * never reaches the next host's session. */
static void bus_reset(void)
{
	int i;

	for (i = 0; i < NEP; i++) {
		ep[i].size = 0;
		ep[i].out_len = -1;
		ep[i].in_busy = ep[i].stalled = 0;
	}
	event(usbd_evt_reset, 0);
}

static void set_config(void)
{
	setup((const uint8_t *) "\x00\x09\x01\x00\x00\x00\x00\x00");
	ep[0].in_busy = 0;
}

static void session(void)		/* a host that has said something */
{
	uint8_t b[80];

	bus_reset();
	set_config();
	(void) line_read(b, sizeof b);
	hal_line_open();
	host_packet((const uint8_t *) "kaixo", 5);
	CHECK(line_read(b, sizeof b) == 7, "a session: mtpd has read a packet");
	pk_n = 0;
}

static void gone_test(void)
{
	uint8_t f[66], b[80];
	int n;

	memset(f, 0x5A, sizeof f);
	f[0] = 64; f[1] = 0;

	/* a reset: not configured until SET_CONFIGURATION */
	session();
	CHECK(hal_hid_state() & HAL_HID_CONFIGURED, "configured");
	bus_reset();
	CHECK(!(hal_hid_state() & HAL_HID_CONFIGURED), "a reset ends the configuration");

	/* mtpd in the middle of an object when the host goes and comes back */
	session();
	CHECK(hal_line_write(f, 66) == 66 && pk_n == 1, "object data goes out");
	CHECK(hal_line_write(f, 66) == 66 && hal_line_write(f, 66) < 66,
	      "the writer waits");
	bus_reset();
	set_config();
	pk_n = 0;
	CHECK(hal_line_room(), "gone host: the waiting writer is woken");
	CHECK(hal_line_write(f, 30) < 0, "gone host: the write fails");
	CHECK(pk_n == 0, "gone host: no old bytes to the new host");
	host_packet((const uint8_t *) "agur", 4);	/* the new host speaks */
	n = line_read(b, 2);
	CHECK(n == 2 && b[0] == 0 && b[1] == 0, "then the hangup frame");
	n = line_read(b, sizeof b);
	CHECK(n == 6 && b[0] == 4 && !memcmp(b + 2, "agur", 4),
	      "the new host's packet is kept");
	f[0] = 12; f[1] = 0x40;
	CHECK(hal_line_write(f, 14) == 14 && pk_n == 1 && pk[0].len == 12,
	      "the new session answers");

	/* the host clears a halt with a packet in flight: it is lost, and
	 * the endpoint goes on */
	session();
	CHECK(hal_line_write(f, 14) == 14 && ep[4].in_busy, "a packet in flight");
	setup((const uint8_t *) "\x02\x03\x00\x00\x84\x00\x00\x00");
	ep[0].in_busy = 0;
	setup((const uint8_t *) "\x02\x01\x00\x00\x84\x00\x00\x00");
	ep[0].in_busy = 0;
	pk_n = 0;
	CHECK(hal_line_write(f, 14) == 14 && pk_n == 1, "MTP goes on after a halt");

	/* suspend and resume without a reset, a packet unread and one in the
	 * endpoint: the endpoint takes packets again */
	session();
	host_packet((const uint8_t *) "bat", 3);
	host_packet((const uint8_t *) "bi", 2);
	CHECK(ep[4].out_len == 2, "the second packet waits");
	event(usbd_evt_susp, 0);
	event(usbd_evt_wkup, 0);
	CHECK(ep[4].out_len < 0, "a resumed bus: the endpoint is free again");
	n = line_read(b, sizeof b);
	CHECK(n == 2 && b[0] == 0 && b[1] == 0, "only the hangup is left");
	bus_reset();
	set_config();
}

/* R10.3: "USB drive", a mass storage device and nothing else; its packets
 * are the line's. */
static void drive_test(void)
{
	static const uint8_t dev[] = { 0x80, 6, 0, 1, 0, 0, 18, 0 };
	static const uint8_t cfg[] = { 0x80, 6, 0, 2, 0, 0, 0xFF, 0 };
	static const uint8_t maxlun[] = { 0xA1, 0xFE, 0, 0, 0, 0, 1, 0 };
	static const uint8_t reset[] = { 0x21, 0xFF, 0, 0, 0, 0, 0, 0 };
	uint8_t p[31], b[80], f[15];
	int n;

	CHECK(hal_usb_drive(-1) == 0, "USB drive off at start");
	session();
	CHECK(hal_usb_drive(1) == 1, "USB drive on");
	n = line_read(b, sizeof b);
	CHECK(n == 2 && b[0] == 0 && b[1] == 0, "mtpd gets its hangup");
	bus_reset();
	n = ctl_get(dev);
	CHECK(n == 18 && cap[4] == 0 && cap[10] == 0x20 && cap[11] == 0x57,
	      "device: per interface, product 5720");
	n = ctl_get(cfg);
	CHECK(n == 32 && cap[2] == 32 && cap[4] == 1, "one interface");
	CHECK(n == 32 && cap[14] == 8 && cap[15] == 6 && cap[16] == 0x50,
	      "mass storage, SCSI, bulk only");
	CHECK(n == 32 && cap[20] == 0x04 && cap[27] == 0x84, "its endpoints");
	set_config();
	CHECK(ep[4].size == 64 && !ep[3].size && !ep[5].size && !ep[2].size,
	      "only the bulk pair");
	CHECK(!(hal_hid_state() & HAL_HID_CONFIGURED), "no keyboard");
	CHECK(!hal_usb_connected(), "no console");
	CHECK(ctl_get(maxlun) == 1 && cap[0] == 0, "Get Max LUN: one unit");
	/* a command in, data and a status out */
	memset(p, 0x42, sizeof p);
	pk_n = 0;
	host_packet(p, 31);
	n = line_read(b, sizeof b);
	CHECK(n == 33 && b[0] == 31 && !memcmp(b + 2, p, 31), "the command's frame");
	memset(f, 0, sizeof f);
	f[0] = 13; f[1] = 0x40;
	CHECK(hal_line_write(f, 15) == 15 && pk_n == 1 && pk[0].ep == 4
	      && pk[0].len == 13, "the status, a short packet");
	in_done(0x84);
	/* USB files may be switched meanwhile: the drive stays */
	CHECK(hal_usb_files(0) == 0 && hal_usb_drive(-1) == 1, "files off, drive on");
	CHECK(hal_usb_files(1) == 1, "files on again");
	/* the class reset is a hangup */
	ctl_put(reset, NULL, 0);
	n = line_read(b, sizeof b);
	CHECK(n == 2 && b[0] == 0 && b[1] == 0, "reset: the hangup frame");
	CHECK(hal_usb_drive(0) == 0, "USB drive off");
	bus_reset();
	n = ctl_get(cfg);
	CHECK(n > 32 && cap[4] == 4, "as before: four interfaces");
	set_config();
}

/* "MIDI": a USB-MIDI device alone; a write never waits. */
static void midi_test(void)
{
	static const uint8_t dev[] = { 0x80, 6, 0, 1, 0, 0, 18, 0 };
	static const uint8_t cfg[] = { 0x80, 6, 0, 2, 0, 0, 0xFF, 0 };
	static const uint8_t ev[4] = { 0x09, 0x90, 60, 100 };
	uint8_t f[6] = { 4, 0x40, 0x09, 0x90, 60, 100 }, b[80];
	int n, i, total;

	session();
	CHECK(hal_usb_drive(4) == 4, "MIDI on");
	(void) line_read(b, sizeof b);		/* mtpd's hangup */
	bus_reset();
	n = ctl_get(dev);
	CHECK(n == 18 && cap[10] == 0x43 && cap[11] == 0x57, "product 5743");
	n = ctl_get(cfg);
	CHECK(n == 101 && cap[2] == 101 && cap[4] == 2, "two interfaces");
	for (i = 0, total = 0; i < n && cap[i] != 0; i += cap[i]) total += cap[i];
	CHECK(total == 101, "the descriptor lengths add up");
	for (i = 0, total = 0; i < n && cap[i] != 0; i += cap[i])
		if (i >= 36) total += cap[i];
	CHECK(total == 65, "the streaming header's total length");
	set_config();
	CHECK(ep[4].size == 64 && !ep[3].size && !ep[2].size, "only the bulk pair");
	pk_n = 0;
	host_packet(ev, 4);
	n = line_read(b, sizeof b);
	CHECK(n == 6 && b[0] == 4 && !memcmp(b + 2, ev, 4), "a note from the host");
	CHECK(hal_line_write(f, 6) == 6 && pk_n == 1 && pk[0].ep == 4
	      && pk[0].len == 4, "a note to the host");
	/* nobody reads: every write returns, the excess is dropped */
	for (i = 0, total = 0; i < 40; i++) total += hal_line_write(f, 6);
	CHECK(total == 240 && pk_n == 1, "a deaf host blocks nothing");
	in_done(0x84);
	CHECK(pk_n == 2 && pk[1].len == 60, "what was kept goes in one packet");
	in_done(0x84);
	CHECK(pk_n == 2, "and no more");
	CHECK(hal_usb_drive(0) == 0, "MIDI off");
	bus_reset();
	set_config();
}

int main(int argc, char **argv)
{
	long steps = argc > 1 ? atol(argv[1]) : 2000000;
	uint8_t junk[300];
	int i;

	if ((sent = malloc(SENT_MAX)) == NULL) return 1;
	for (i = 0; i < NEP; i++) ep[i].out_len = -1;
	srand(1);
	if (hal_usb_init() != 0) {
		printf("FAIL hal_usb_init\n");
		return 1;
	}
	event(usbd_evt_reset, 0);
	/* SET_CONFIGURATION 1 and DTR, as a terminal does */
	memcpy(ep[0].out, "\x00\x09\x01\x00\x00\x00\x00\x00", 8);
	ep[0].out_len = 8;
	ctl_in_left = -1;
	event(usbd_evt_epsetup, 0);
	ep[0].in_busy = 0;
	memcpy(ep[0].out, "\x21\x22\x01\x00\x00\x00\x00\x00", 8);
	ep[0].out_len = 8;
	event(usbd_evt_epsetup, 0);
	ep[0].in_busy = 0;

	halt_test();
	files_off_test();
	mtp_test();
	gone_test();
	drive_test();
	midi_test();
	if (fails) {
		printf("%d failure(s) in the MTP test\n", fails);
		return 1;
	}
	for (iter = 0; iter < steps && fails < 20; iter++) {
		switch (rand() % 16) {
		case 0: case 1: case 2:
			send_setup();
			break;
		case 3:				/* control OUT data */
			if (ep[0].out_len < 0) {
				ep[0].out_len = rand() % 9;
				for (i = 0; i < 8; i++) ep[0].out[i] = rand();
				event(usbd_evt_eprx, 0);
			}
			break;
		case 4:				/* control IN taken */
			if (ep[0].in_busy) {
				ep[0].in_busy = 0;
				event(usbd_evt_eptx, 0x80);
			}
			break;
		case 5: case 6: case 7:
			send_bulk();
			break;
		case 8: case 9:			/* bulk IN taken */
			if (ep[1].in_busy && !ep[1].stalled) {
				ep[1].in_busy = 0;
				event(usbd_evt_eptx, 0x81);
			}
			break;
		case 10:
			if (rand() % 64 == 0) {	/* bus reset */
				for (i = 0; i < NEP; i++) {
					ep[i].size = 0;
					ep[i].out_len = -1;
					ep[i].in_busy = 0;
				}
				event(usbd_evt_reset, 0);
			} else event(rand() % 2 ? usbd_evt_susp
						: usbd_evt_wkup, 0);
			break;
		case 11: case 12:
			for (i = rand() % sizeof junk; i > 0; i--)
				junk[i - 1] = rand();
			(void) hal_usb_write(junk, rand() % sizeof junk);
			(void) hal_usb_room();
			break;
		default:
			console_reads();
			break;
		}
		if (ep[1].size == 0 && ep[1].out_len < 0) {
			/* deconfigured: what was in flight is gone, the
			 * ring keeps what it had (the console still reads
			 * it) */
		}
	}
	/* What is still in the ring must come out intact. */
	console_reads();
	for (i = 0; i < 10000; i++) console_reads();
	if (sent_t != sent_h) fail("bytes sent never reached the console");
	printf("%s random USB host, %ld steps (%ld control IN bytes, %ld bytes"
		" received, %ld sent)\n", fails ? "FAIL" : "PASS", iter,
		n_ctl_in, n_rx, n_tx);
	printf("%d failure(s)\n", fails);
	return fails != 0;
}
