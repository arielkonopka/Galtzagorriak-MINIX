/* USB CDC-ACM serial port ("virtual COM port") and a HID keyboard, mouse
 * and media keys (interface 2, T28b, R10.2, R11.3.1) for the Flipper Zero,
 * on top of libusb_stm32 (flipper/vendor/libusb_stm32, Apache-2.0).
 *
 * The device appears on the host as /dev/ttyACM*.  Output is buffered in a
 * ring and sent once the host has opened the port (DTR set); what is
 * written before that - the boot messages - waits in the ring until it is
 * full.  Input goes into a second ring, read with hal_usb_getc().
 *
 * hal_usb_poll() must be called from the USB interrupt (or a loop).
 * hal_usb_write()/hal_usb_getc() may be called from thread code; they mask
 * interrupts briefly.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "stm32wbxx.h"
#include "usb.h"
#include "usb_cdc.h"
#include "hal.h"

#define EP0_SIZE	0x08
#define RXD_EP		0x01
#define TXD_EP		0x81
#define DATA_SZ		0x40
#define NTF_EP		0x82
#define NTF_SZ		0x08
#define HID_EP		0x83		/* interrupt IN, all three reports */
#define HID_SZ		0x10
#define HID_IF		2
/* HID report ids: keyboard (also the LED output report), mouse, media */
#define RID_KBD		1
#define RID_MOUSE	2
#define RID_CONS	3

#define TX_RING		512	/* power of 2 */
#define RX_RING		256	/* power of 2 */

struct cdc_config {
	struct usb_config_descriptor		config;
	struct usb_iad_descriptor		comm_iad;
	struct usb_interface_descriptor		comm;
	struct usb_cdc_header_desc		cdc_hdr;
	struct usb_cdc_call_mgmt_desc		cdc_mgmt;
	struct usb_cdc_acm_desc			cdc_acm;
	struct usb_cdc_union_desc		cdc_union;
	struct usb_endpoint_descriptor		comm_ep;
	struct usb_interface_descriptor		data;
	struct usb_endpoint_descriptor		data_eprx;
	struct usb_endpoint_descriptor		data_eptx;
	struct usb_interface_descriptor		hid;
	struct {				/* the HID class descriptor */
		uint8_t		bLength, bDescriptorType;
		uint16_t	bcdHID;
		uint8_t		bCountryCode, bNumDescriptors;
		uint8_t		bReportType;
		uint16_t	wReportLength;
	} __attribute__((packed))		hid_desc;
	struct usb_endpoint_descriptor		hid_ep;
} __attribute__((packed));

/* One report descriptor, three reports by id (no boot protocol: hosts use
 * the report protocol with a report descriptor).  Keyboard: modifiers, a
 * reserved byte, six keys, and the LED output report (Num, Caps, Scroll,
 * Compose, Kana); mouse: three buttons, X, Y, wheel, each -127..127;
 * consumer control: one 16-bit usage.  The device files' sizes (8, 4, 2,
 * <minix/hid.h>) are these reports without the id byte. */
static const uint8_t report_desc[] = {
	0x05, 0x01, 0x09, 0x06, 0xA1, 0x01,	/* Generic Desktop, Keyboard */
	0x85, RID_KBD,
	0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7,	/* modifiers */
	0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
	0x95, 0x01, 0x75, 0x08, 0x81, 0x01,	/* reserved */
	0x05, 0x08, 0x19, 0x01, 0x29, 0x05,	/* LEDs, output */
	0x95, 0x05, 0x75, 0x01, 0x91, 0x02,
	0x95, 0x01, 0x75, 0x03, 0x91, 0x01,
	0x05, 0x07, 0x19, 0x00, 0x29, 0xFF,	/* six keys */
	0x15, 0x00, 0x26, 0xFF, 0x00, 0x95, 0x06, 0x75, 0x08, 0x81, 0x00,
	0xC0,
	0x05, 0x01, 0x09, 0x02, 0xA1, 0x01,	/* Mouse */
	0x85, RID_MOUSE, 0x09, 0x01, 0xA1, 0x00,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x03,	/* buttons */
	0x15, 0x00, 0x25, 0x01, 0x95, 0x03, 0x75, 0x01, 0x81, 0x02,
	0x95, 0x01, 0x75, 0x05, 0x81, 0x01,
	0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x38,	/* X, Y, wheel */
	0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x03, 0x81, 0x06,
	0xC0, 0xC0,
	0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01,	/* Consumer Control */
	0x85, RID_CONS,
	0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF, 0x03,
	0x75, 0x10, 0x95, 0x01, 0x81, 0x00,
	0xC0,
};

static const struct usb_device_descriptor device_desc = {
	.bLength		= sizeof(struct usb_device_descriptor),
	.bDescriptorType	= USB_DTYPE_DEVICE,
	.bcdUSB			= VERSION_BCD(2, 0, 0),
	.bDeviceClass		= USB_CLASS_IAD,
	.bDeviceSubClass	= USB_SUBCLASS_IAD,
	.bDeviceProtocol	= USB_PROTO_IAD,
	.bMaxPacketSize0	= EP0_SIZE,
	.idVendor		= 0x0483,	/* ST "Virtual COM Port", like */
	.idProduct		= 0x5740,	/* the stock firmware */
	.bcdDevice		= VERSION_BCD(2, 0, 0),
	.iManufacturer		= 1,
	.iProduct		= 2,
	.iSerialNumber		= INTSERIALNO_DESCRIPTOR,
	.bNumConfigurations	= 1,
};

static const struct cdc_config config_desc = {
	.config = {
		.bLength		= sizeof(struct usb_config_descriptor),
		.bDescriptorType	= USB_DTYPE_CONFIGURATION,
		.wTotalLength		= sizeof(struct cdc_config),
		.bNumInterfaces		= 3,
		.bConfigurationValue	= 1,
		.iConfiguration		= NO_DESCRIPTOR,
		.bmAttributes		= USB_CFG_ATTR_RESERVED
					| USB_CFG_ATTR_SELFPOWERED,
		.bMaxPower		= USB_CFG_POWER_MA(100),
	},
	.comm_iad = {
		.bLength		= sizeof(struct usb_iad_descriptor),
		.bDescriptorType	= USB_DTYPE_INTERFASEASSOC,
		.bFirstInterface	= 0,
		.bInterfaceCount	= 2,
		.bFunctionClass		= USB_CLASS_CDC,
		.bFunctionSubClass	= USB_CDC_SUBCLASS_ACM,
		.bFunctionProtocol	= USB_PROTO_NONE,
		.iFunction		= NO_DESCRIPTOR,
	},
	.comm = {
		.bLength		= sizeof(struct usb_interface_descriptor),
		.bDescriptorType	= USB_DTYPE_INTERFACE,
		.bInterfaceNumber	= 0,
		.bAlternateSetting	= 0,
		.bNumEndpoints		= 1,
		.bInterfaceClass	= USB_CLASS_CDC,
		.bInterfaceSubClass	= USB_CDC_SUBCLASS_ACM,
		.bInterfaceProtocol	= USB_PROTO_NONE,
		.iInterface		= NO_DESCRIPTOR,
	},
	.cdc_hdr = {
		.bFunctionLength	= sizeof(struct usb_cdc_header_desc),
		.bDescriptorType	= USB_DTYPE_CS_INTERFACE,
		.bDescriptorSubType	= USB_DTYPE_CDC_HEADER,
		.bcdCDC			= VERSION_BCD(1, 1, 0),
	},
	.cdc_mgmt = {
		.bFunctionLength	= sizeof(struct usb_cdc_call_mgmt_desc),
		.bDescriptorType	= USB_DTYPE_CS_INTERFACE,
		.bDescriptorSubType	= USB_DTYPE_CDC_CALL_MANAGEMENT,
		.bmCapabilities		= 0,
		.bDataInterface		= 1,
	},
	.cdc_acm = {
		.bFunctionLength	= sizeof(struct usb_cdc_acm_desc),
		.bDescriptorType	= USB_DTYPE_CS_INTERFACE,
		.bDescriptorSubType	= USB_DTYPE_CDC_ACM,
		.bmCapabilities		= USB_CDC_CAP_LINE,
	},
	.cdc_union = {
		.bFunctionLength	= sizeof(struct usb_cdc_union_desc),
		.bDescriptorType	= USB_DTYPE_CS_INTERFACE,
		.bDescriptorSubType	= USB_DTYPE_CDC_UNION,
		.bMasterInterface0	= 0,
		.bSlaveInterface0	= 1,
	},
	.comm_ep = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= NTF_EP,
		.bmAttributes		= USB_EPTYPE_INTERRUPT,
		.wMaxPacketSize		= NTF_SZ,
		.bInterval		= 0xFF,
	},
	.data = {
		.bLength		= sizeof(struct usb_interface_descriptor),
		.bDescriptorType	= USB_DTYPE_INTERFACE,
		.bInterfaceNumber	= 1,
		.bAlternateSetting	= 0,
		.bNumEndpoints		= 2,
		.bInterfaceClass	= USB_CLASS_CDC_DATA,
		.bInterfaceSubClass	= USB_SUBCLASS_NONE,
		.bInterfaceProtocol	= USB_PROTO_NONE,
		.iInterface		= NO_DESCRIPTOR,
	},
	.data_eprx = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= RXD_EP,
		.bmAttributes		= USB_EPTYPE_BULK,
		.wMaxPacketSize		= DATA_SZ,
		.bInterval		= 0x01,
	},
	.data_eptx = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= TXD_EP,
		.bmAttributes		= USB_EPTYPE_BULK,
		.wMaxPacketSize		= DATA_SZ,
		.bInterval		= 0x01,
	},
	.hid = {
		.bLength		= sizeof(struct usb_interface_descriptor),
		.bDescriptorType	= USB_DTYPE_INTERFACE,
		.bInterfaceNumber	= HID_IF,
		.bAlternateSetting	= 0,
		.bNumEndpoints		= 1,
		.bInterfaceClass	= 0x03,		/* HID */
		.bInterfaceSubClass	= 0,		/* no boot interface */
		.bInterfaceProtocol	= 0,
		.iInterface		= NO_DESCRIPTOR,
	},
	.hid_desc = {
		.bLength		= 9,
		.bDescriptorType	= 0x21,		/* HID */
		.bcdHID			= VERSION_BCD(1, 1, 1),
		.bCountryCode		= 0,
		.bNumDescriptors	= 1,
		.bReportType		= 0x22,		/* report */
		.wReportLength		= sizeof(report_desc),
	},
	.hid_ep = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= HID_EP,
		.bmAttributes		= USB_EPTYPE_INTERRUPT,
		.wMaxPacketSize		= HID_SZ,
		.bInterval		= 0x01,		/* 1 ms: AC10.R */
	},
};

static const struct usb_string_descriptor lang_desc =
	USB_ARRAY_DESC(USB_LANGID_ENG_US);
static const struct usb_string_descriptor manuf_desc =
	USB_STRING_DESC("Galtzagorriak");
static const struct usb_string_descriptor prod_desc =
	USB_STRING_DESC("Galtzagorriak MINIX on Flipper Zero");
static const struct usb_string_descriptor *const dtable[] = {
	&lang_desc, &manuf_desc, &prod_desc,
};

static usbd_device udev;
static uint32_t ubuf[0x20];		/* control transfer buffer */
static struct usb_cdc_line_coding line = {
	.dwDTERate = 115200, .bCharFormat = USB_CDC_1_STOP_BITS,
	.bParityType = USB_CDC_NO_PARITY, .bDataBits = 8,
};

/* bytes, not ints: the kernel's static RAM is at its budget, and the HID
 * state (T28b) had to fit in what these gave back */
static volatile uint8_t configured, dtr, tx_busy, last_full;
static volatile uint8_t rx_paused;	/* a packet waits in the endpoint */
static volatile uint8_t hid_busy;	/* a report is in the HID endpoint */
static volatile uint8_t hid_led;	/* the host's LED byte (output report) */
static uint8_t tx_ring[TX_RING], rx_ring[RX_RING];
static volatile unsigned tx_head, tx_tail, rx_head, rx_tail;
static volatile uint8_t started;	/* 1; 2 with the bus suspended (no cable) */

static uint32_t irq_save(void)
{
	uint32_t primask;

	__asm volatile ("mrs %0, primask; cpsid i" : "=r" (primask) : : "memory");
	return primask;
}

static void irq_restore(uint32_t primask)
{
	__asm volatile ("msr primask, %0" : : "r" (primask) : "memory");
}

/* Send the next packet if the host is listening and the IN endpoint is
 * free.  Interrupts must be masked (or we are in the USB interrupt). */
static void tx_kick(void)
{
	uint8_t pkt[DATA_SZ];
	unsigned n = 0;

	if (!configured || !dtr || tx_busy) return;
	while (n < DATA_SZ && tx_tail != tx_head) {
		pkt[n++] = tx_ring[tx_tail % TX_RING];
		tx_tail++;
	}
	if (n == 0 && !last_full) return;
	/* The endpoint may refuse the packet (not NAK: still VALID, or
	 * stalled).  Ignored, tx_busy stayed set with nothing in flight: no
	 * completion event ever came, output stopped for good, the console
	 * task waited for ring space and input stopped too, until a USB reset
	 * (unplugging).  Now the bytes go back to the ring for the next try
	 * (the next write or endpoint event). */
	if (usbd_ep_write(&udev, TXD_EP, pkt, n) < 0) {
		tx_tail -= n;
		return;
	}
	last_full = (n == DATA_SZ);	/* n == 0: the zero length packet */
	tx_busy = 1;
}

static void cdc_rxtx(usbd_device *dev, uint8_t event, uint8_t ep)
{
	uint8_t pkt[DATA_SZ];
	int n, i;

	if (event == usbd_evt_eptx) {
		tx_busy = 0;
		tx_kick();
	} else {
		/* Flow control: with no room for a whole packet, leave it in
		 * the endpoint.  The endpoint stays NAK and the host retries
		 * until hal_usb_getc() has made room and fetched it. */
		if (RX_RING - (rx_head - rx_tail) < DATA_SZ) {
			rx_paused = 1;
			return;
		}
		n = usbd_ep_read(dev, RXD_EP, pkt, DATA_SZ);
		for (i = 0; i < n; i++) {
			rx_ring[rx_head % RX_RING] = pkt[i];
			rx_head++;
		}
	}
}

static usbd_respond cdc_getdesc(usbd_ctlreq *req, void **address,
							uint16_t *length)
{
	const uint8_t dtype = req->wValue >> 8;
	const uint8_t dnumber = req->wValue & 0xFF;
	const void *desc;
	uint16_t len = 0;

	switch (dtype) {
	case USB_DTYPE_DEVICE:
		desc = &device_desc;
		break;
	case USB_DTYPE_CONFIGURATION:
		desc = &config_desc;
		len = sizeof(config_desc);
		break;
	case USB_DTYPE_STRING:
		if (dnumber >= sizeof dtable / sizeof dtable[0]) return usbd_fail;
		desc = dtable[dnumber];
		break;
	default:
		return usbd_fail;
	}
	if (len == 0) len = ((const struct usb_header_descriptor *) desc)->bLength;
	*address = (void *) desc;
	*length = len;
	return usbd_ack;
}

static void hid_tx(usbd_device *dev, uint8_t event, uint8_t ep)
{
	(void) dev; (void) event; (void) ep;
	hid_busy = 0;
}

/* The HID interface's requests: its report and class descriptors (a
 * standard request to the interface), SET_IDLE, SET_PROTOCOL, GET_REPORT
 * (zeros), SET_REPORT (the keyboard's LEDs: id, byte). */
static usbd_respond hid_control(usbd_device *dev, usbd_ctlreq *req)
{
	static const uint8_t zero[9];
	uint8_t t = req->bmRequestType & (USB_REQ_RECIPIENT | USB_REQ_TYPE);

	if (t == (USB_REQ_INTERFACE | USB_REQ_STANDARD)
	    && req->bRequest == USB_STD_GET_DESCRIPTOR) {
		if ((req->wValue >> 8) == 0x22) {
			dev->status.data_ptr = (void *) report_desc;
			dev->status.data_count = sizeof report_desc;
		} else if ((req->wValue >> 8) == 0x21) {
			dev->status.data_ptr = (void *) &config_desc.hid_desc;
			dev->status.data_count = sizeof config_desc.hid_desc;
		} else
			return usbd_fail;
		return usbd_ack;
	}
	if (t != (USB_REQ_INTERFACE | USB_REQ_CLASS)) return usbd_fail;
	switch (req->bRequest) {
	case 0x0A:				/* SET_IDLE */
	case 0x0B:				/* SET_PROTOCOL */
		return usbd_ack;
	case 0x01:				/* GET_REPORT */
		dev->status.data_ptr = (void *) zero;
		dev->status.data_count = req->wLength < sizeof zero
					 ? req->wLength : sizeof zero;
		return usbd_ack;
	case 0x09:				/* SET_REPORT */
		if (req->wLength >= 2 && req->data[0] == RID_KBD
						&& req->data[1] != hid_led) {
			hid_led = req->data[1];
			hid_event(HAL_HID_EV_LED);
		} else if (req->wLength == 1 && req->data[0] != hid_led) {
			hid_led = req->data[0];		/* without an id */
			hid_event(HAL_HID_EV_LED);
		}
		return usbd_ack;
	default:
		return usbd_fail;
	}
}

static usbd_respond cdc_control(usbd_device *dev, usbd_ctlreq *req,
					usbd_rqc_callback *callback)
{
	(void) callback;
	if (req->wIndex == HID_IF
	    && (req->bmRequestType & USB_REQ_RECIPIENT) == USB_REQ_INTERFACE)
		return hid_control(dev, req);
	if (((USB_REQ_RECIPIENT | USB_REQ_TYPE) & req->bmRequestType)
				!= (USB_REQ_INTERFACE | USB_REQ_CLASS)
	    || req->wIndex != 0)
		return usbd_fail;

	switch (req->bRequest) {
	case USB_CDC_SET_CONTROL_LINE_STATE:
		dtr = (req->wValue & 0x01) != 0;	/* terminal opened */
		tx_kick();
		return usbd_ack;
	case USB_CDC_SET_LINE_CODING:
		/* R4a.7: the host says how much it sent */
		if (req->wLength != sizeof line) return usbd_fail;
		memcpy(&line, req->data, sizeof line);	/* ignored */
		return usbd_ack;
	case USB_CDC_GET_LINE_CODING:
		dev->status.data_ptr = &line;
		dev->status.data_count = sizeof line;
		return usbd_ack;
	default:
		return usbd_fail;
	}
}

static usbd_respond cdc_setconf(usbd_device *dev, uint8_t cfg)
{
	switch (cfg) {
	case 0:
		configured = dtr = tx_busy = rx_paused = hid_busy = 0;
		usbd_ep_deconfig(dev, HID_EP);
		usbd_reg_endpoint(dev, HID_EP, 0);
		usbd_ep_deconfig(dev, NTF_EP);
		usbd_ep_deconfig(dev, TXD_EP);
		usbd_ep_deconfig(dev, RXD_EP);
		usbd_reg_endpoint(dev, RXD_EP, 0);
		usbd_reg_endpoint(dev, TXD_EP, 0);
		hid_event(HAL_HID_EV_STATE);
		return usbd_ack;
	case 1:
		usbd_ep_config(dev, RXD_EP, USB_EPTYPE_BULK, DATA_SZ);
		usbd_ep_config(dev, TXD_EP, USB_EPTYPE_BULK, DATA_SZ);
		usbd_ep_config(dev, NTF_EP, USB_EPTYPE_INTERRUPT, NTF_SZ);
		usbd_reg_endpoint(dev, RXD_EP, cdc_rxtx);
		usbd_reg_endpoint(dev, TXD_EP, cdc_rxtx);
		usbd_ep_config(dev, HID_EP, USB_EPTYPE_INTERRUPT, HID_SZ);
		usbd_reg_endpoint(dev, HID_EP, hid_tx);
		configured = 1;
		tx_busy = last_full = hid_busy = 0;
		tx_kick();
		hid_event(HAL_HID_EV_STATE);
		return usbd_ack;
	default:
		return usbd_fail;
	}
}

/* 48 MHz for USB from PLLSAI1, as the stock firmware does: HSE 32 MHz /
 * M 2 (shared with the main PLL) * N 6 = 96 MHz / Q 2. */
static int usb_clock(void)
{
	uint32_t timeout;

	if ((RCC->PLLCFGR & RCC_PLLCFGR_PLLSRC) != (3u << RCC_PLLCFGR_PLLSRC_Pos))
		return -1;			/* no crystal: no USB */
	RCC->CR &= ~RCC_CR_PLLSAI1ON;
	while (RCC->CR & RCC_CR_PLLSAI1RDY) ;
	RCC->PLLSAI1CFGR = (6u << RCC_PLLSAI1CFGR_PLLN_Pos)
			 | (1u << RCC_PLLSAI1CFGR_PLLQ_Pos)	/* /2 */
			 | RCC_PLLSAI1CFGR_PLLQEN;
	RCC->CR |= RCC_CR_PLLSAI1ON;
	for (timeout = 200000; !(RCC->CR & RCC_CR_PLLSAI1RDY); )
		if (--timeout == 0) return -1;
	RCC->CCIPR = (RCC->CCIPR & ~RCC_CCIPR_CLK48SEL) | RCC_CCIPR_CLK48SEL_0;
	PWR->CR2 |= PWR_CR2_USV;		/* VDDUSB is valid */
	return 0;
}

static void usb_pins(void)
{
	unsigned pin;

	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
	for (pin = 11; pin <= 12; pin++) {	/* DM, DP: AF10 */
		GPIOA->OSPEEDR |= 3u << (pin * 2);
		GPIOA->PUPDR &= ~(3u << (pin * 2));
		GPIOA->AFR[1] = (GPIOA->AFR[1] & ~(0xFu << ((pin - 8) * 4)))
			      | (10u << ((pin - 8) * 4));
		GPIOA->MODER = (GPIOA->MODER & ~(3u << (pin * 2)))
			     | (2u << (pin * 2));
	}
}

/* Suspend: 3 ms without bus activity, also when the cable is pulled out;
 * reset or resume: a host again.  While suspended the kernel may take the
 * clocks away (Stop2); the bus activity of a host wakes the CPU through
 * the USB wake-up line. */
static void usb_bus(usbd_device *dev, uint8_t event, uint8_t ep)
{
	uint8_t was = started;

	(void) dev; (void) ep;
	if (event == usbd_evt_susp) started = 2;
	else started = 1;
	if (event == usbd_evt_reset) hid_busy = 0;
	if (started != was || event == usbd_evt_reset)
		hid_event(HAL_HID_EV_STATE);
}

int hal_usb_awake(void)
{
	return started == 1;
}

int hal_usb_init(void)
{
	if (started) return 0;
	if (usb_clock() < 0) return -1;
	usb_pins();
	usbd_init(&udev, &usbd_hw, EP0_SIZE, ubuf, sizeof ubuf);
	usbd_reg_config(&udev, cdc_setconf);
	usbd_reg_control(&udev, cdc_control);
	usbd_reg_descr(&udev, cdc_getdesc);
	usbd_reg_event(&udev, usbd_evt_reset, usb_bus);
	usbd_reg_event(&udev, usbd_evt_susp, usb_bus);
	usbd_reg_event(&udev, usbd_evt_wkup, usb_bus);
	usbd_enable(&udev, true);
	usbd_connect(&udev, true);
	started = 1;
	return 0;
}

int hal_usb_irq(void)
{
	return USB_LP_IRQn;
}

void hal_usb_poll(void)
{
	if (started) usbd_poll(&udev);
}

/* Somebody reads the console: the port is open (DTR) on a configured,
 * running bus.  A suspended bus is nobody: pulling the cable out shows
 * only as a suspend (no SOF), while configured and DTR keep their values
 * from before; a program writing to the console then waited for ring room
 * until the cable came back (the self test "hung" on battery, owner
 * 2026-11-17).  The host's own suspend (a laptop asleep) is the same. */
#define LISTENING	(configured && dtr && started == 1)

int hal_usb_connected(void)
{
	return LISTENING;
}

unsigned hal_usb_room(void)
{
	/* nobody listening: writes drop the oldest bytes, never wait */
	if (!LISTENING) return TX_RING;
	return TX_RING - (tx_head - tx_tail);
}

unsigned hal_usb_write(const void *buf, unsigned n)
{
	const uint8_t *p = buf;
	unsigned done = 0;
	uint32_t s = irq_save();

	while (done < n) {
		if (tx_head - tx_tail >= TX_RING) {
			if (LISTENING) break;		/* host reads: wait */
			tx_tail++;	/* nobody listens: keep the newest */
		}
		tx_ring[tx_head % TX_RING] = p[done++];
		tx_head++;
	}
	if (started) tx_kick();
	irq_restore(s);
	return done;
}

int hal_usb_peekc(void)
{
	int c = -1;
	uint32_t s = irq_save();

	if (rx_tail != rx_head) c = rx_ring[rx_tail % RX_RING];
	irq_restore(s);
	return c;
}

int hal_usb_getc(void)
{
	int c = -1;
	uint32_t s = irq_save();

	if (rx_tail != rx_head) {
		c = rx_ring[rx_tail % RX_RING];
		rx_tail++;
	}
	if (rx_paused && RX_RING - (rx_head - rx_tail) >= DATA_SZ) {
		rx_paused = 0;
		cdc_rxtx(&udev, usbd_evt_eprx, RXD_EP);	/* fetch, re-arm */
	}
	irq_restore(s);
	return c;
}

/* USB HID (R10.2, R11.3.1, T28b): the bus bits and the LED byte; one
 * report at a time through the interrupt IN endpoint, its id first.  The
 * host fetches a report every 1 ms (bInterval), so a report waits at most
 * about 2 ms for the one before it (AC10.R): the caller, the device task,
 * spins with interrupts enabled while the USB interrupt (usb_int ->
 * hal_usb_poll) completes the last one.  No queue: no RAM. */
uint32_t hal_hid_state(void)
{
	uint32_t st = 0;

	if (hal_ble_hid_on())		/* a Bluetooth host listens (#540) */
		return HAL_HID_ATTACHED | HAL_HID_CONFIGURED
			| (uint32_t) hid_led << 16;
	if (started) st |= HAL_HID_ATTACHED;
	if (configured) st |= HAL_HID_CONFIGURED;
	if (started == 2) st |= HAL_HID_SUSPENDED;
	return st | (uint32_t) hid_led << 16;
}

int hal_hid_send(unsigned kind, const uint8_t *rep, unsigned n)
{
	uint8_t pkt[HID_SZ];
	uint32_t s, spin;

	if (hal_ble_hid_send(kind, rep, n) == 0) return 0;	/* #540 */
	if (kind > HAL_HID_CONS || n + 1 > HID_SZ || !configured
						|| started != 1) return -1;
	pkt[0] = (uint8_t) (kind == HAL_HID_KBD ? RID_KBD
			  : kind == HAL_HID_MOUSE ? RID_MOUSE : RID_CONS);
	memcpy(pkt + 1, rep, n);
	for (spin = 0; hid_busy; spin++)	/* the last one still waits */
		if (spin > 400000u || !configured || started != 1) return -1;
	s = irq_save();
	if (usbd_ep_write(&udev, HID_EP, pkt, (uint16_t) (n + 1)) < 0) {
		irq_restore(s);
		return -1;
	}
	hid_busy = 1;
	irq_restore(s);
	return 0;
}

int hal_hid_fake(uint32_t st) { (void) st; return -1; }
int hal_hid_line(uint32_t *hash) { (void) hash; return -1; }
