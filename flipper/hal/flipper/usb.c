/* USB CDC-ACM serial port ("virtual COM port"), a HID keyboard, mouse
 * and media keys (interface 2, T28b, R10.2, R11.3.1) and an MTP interface
 * for files (interface 3, T29b, R10.4) for the Flipper Zero,
 * on top of libusb_stm32 (flipper/vendor/libusb_stm32, Apache-2.0).  Or,
 * instead of all of them, one device alone: mass storage (R10.3, usbdrive),
 * a U2F security key (R17.1, the u2f app), a CCID smart card reader (the
 * card is on the NFC side; usbreader) or a MIDI device (the midi app).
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
#include <stddef.h>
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
/* MTP (T29b, R10.4): still-image class, PTP protocol, one bulk pair and one
 * interrupt endpoint.  The bulk packets are 64 B (full speed). */
#define MTP_IF		3
#define MTP_OUT_EP	0x04
#define MTP_IN_EP	0x84
#define MTP_INT_EP	0x85
#define MTP_SZ		0x40
#define MTP_INT_SZ	0x10
#define MTP_VENDOR	0x4D		/* bMS_VendorCode of the OS string */
/* HID report ids: keyboard (also the LED output report), mouse, media,
 * game pad; each is its HAL_HID_* kind + 1 */
#define RID_KBD		1
#define RID_MOUSE	2
#define RID_CONS	3
#define RID_PAD		4

#define TX_RING		512	/* power of 2 */
#define RX_RING		256	/* power of 2 */

struct hid_class {				/* the HID class descriptor */
	uint8_t		bLength, bDescriptorType;
	uint16_t	bcdHID;
	uint8_t		bCountryCode, bNumDescriptors;
	uint8_t		bReportType;
	uint16_t	wReportLength;
} __attribute__((packed));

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
	struct hid_class			hid_desc;
	struct usb_endpoint_descriptor		hid_ep;
	struct usb_interface_descriptor		mtp;
	struct usb_endpoint_descriptor		mtp_out;
	struct usb_endpoint_descriptor		mtp_in;
	struct usb_endpoint_descriptor		mtp_int;
} __attribute__((packed));

/* One report descriptor, three reports by id (no boot protocol: hosts use
 * the report protocol with a report descriptor).  Keyboard: modifiers, a
 * reserved byte, six keys, and the LED output report (Num, Caps, Scroll,
 * Compose, Kana); mouse: three buttons, X, Y, wheel, each -127..127;
 * consumer control: one 16-bit usage; game pad: eight buttons, X and Y,
 * each -127..127.  The device files' sizes (8, 4, 2, 3, <minix/hid.h>)
 * are these reports without the id byte. */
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
	0x05, 0x01, 0x09, 0x05, 0xA1, 0x01,	/* Game Pad */
	0x85, RID_PAD,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x08,	/* buttons */
	0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
	0x05, 0x01, 0x09, 0x30, 0x09, 0x31,	/* X, Y */
	0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x02, 0x81, 0x02,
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

/* The configuration (#572): with the MTP interface (USB files on) and
 * without it, the same bytes up to the MTP interface. */
#define CDC_CONFIG(total, nif) { \
	.config = { \
		.bLength		= sizeof(struct usb_config_descriptor), \
		.bDescriptorType	= USB_DTYPE_CONFIGURATION, \
		.wTotalLength		= (total), \
		.bNumInterfaces		= (nif), \
		.bConfigurationValue	= 1, \
		.iConfiguration		= NO_DESCRIPTOR, \
		.bmAttributes		= USB_CFG_ATTR_RESERVED \
					| USB_CFG_ATTR_SELFPOWERED, \
		.bMaxPower		= USB_CFG_POWER_MA(100), \
	}, \
	.comm_iad = { \
		.bLength		= sizeof(struct usb_iad_descriptor), \
		.bDescriptorType	= USB_DTYPE_INTERFASEASSOC, \
		.bFirstInterface	= 0, \
		.bInterfaceCount	= 2, \
		.bFunctionClass		= USB_CLASS_CDC, \
		.bFunctionSubClass	= USB_CDC_SUBCLASS_ACM, \
		.bFunctionProtocol	= USB_PROTO_NONE, \
		.iFunction		= NO_DESCRIPTOR, \
	}, \
	.comm = { \
		.bLength		= sizeof(struct usb_interface_descriptor), \
		.bDescriptorType	= USB_DTYPE_INTERFACE, \
		.bInterfaceNumber	= 0, \
		.bAlternateSetting	= 0, \
		.bNumEndpoints		= 1, \
		.bInterfaceClass	= USB_CLASS_CDC, \
		.bInterfaceSubClass	= USB_CDC_SUBCLASS_ACM, \
		.bInterfaceProtocol	= USB_PROTO_NONE, \
		.iInterface		= NO_DESCRIPTOR, \
	}, \
	.cdc_hdr = { \
		.bFunctionLength	= sizeof(struct usb_cdc_header_desc), \
		.bDescriptorType	= USB_DTYPE_CS_INTERFACE, \
		.bDescriptorSubType	= USB_DTYPE_CDC_HEADER, \
		.bcdCDC			= VERSION_BCD(1, 1, 0), \
	}, \
	.cdc_mgmt = { \
		.bFunctionLength	= sizeof(struct usb_cdc_call_mgmt_desc), \
		.bDescriptorType	= USB_DTYPE_CS_INTERFACE, \
		.bDescriptorSubType	= USB_DTYPE_CDC_CALL_MANAGEMENT, \
		.bmCapabilities		= 0, \
		.bDataInterface		= 1, \
	}, \
	.cdc_acm = { \
		.bFunctionLength	= sizeof(struct usb_cdc_acm_desc), \
		.bDescriptorType	= USB_DTYPE_CS_INTERFACE, \
		.bDescriptorSubType	= USB_DTYPE_CDC_ACM, \
		.bmCapabilities		= USB_CDC_CAP_LINE, \
	}, \
	.cdc_union = { \
		.bFunctionLength	= sizeof(struct usb_cdc_union_desc), \
		.bDescriptorType	= USB_DTYPE_CS_INTERFACE, \
		.bDescriptorSubType	= USB_DTYPE_CDC_UNION, \
		.bMasterInterface0	= 0, \
		.bSlaveInterface0	= 1, \
	}, \
	.comm_ep = { \
		.bLength		= sizeof(struct usb_endpoint_descriptor), \
		.bDescriptorType	= USB_DTYPE_ENDPOINT, \
		.bEndpointAddress	= NTF_EP, \
		.bmAttributes		= USB_EPTYPE_INTERRUPT, \
		.wMaxPacketSize		= NTF_SZ, \
		.bInterval		= 0xFF, \
	}, \
	.data = { \
		.bLength		= sizeof(struct usb_interface_descriptor), \
		.bDescriptorType	= USB_DTYPE_INTERFACE, \
		.bInterfaceNumber	= 1, \
		.bAlternateSetting	= 0, \
		.bNumEndpoints		= 2, \
		.bInterfaceClass	= USB_CLASS_CDC_DATA, \
		.bInterfaceSubClass	= USB_SUBCLASS_NONE, \
		.bInterfaceProtocol	= USB_PROTO_NONE, \
		.iInterface		= NO_DESCRIPTOR, \
	}, \
	.data_eprx = { \
		.bLength		= sizeof(struct usb_endpoint_descriptor), \
		.bDescriptorType	= USB_DTYPE_ENDPOINT, \
		.bEndpointAddress	= RXD_EP, \
		.bmAttributes		= USB_EPTYPE_BULK, \
		.wMaxPacketSize		= DATA_SZ, \
		.bInterval		= 0x01, \
	}, \
	.data_eptx = { \
		.bLength		= sizeof(struct usb_endpoint_descriptor), \
		.bDescriptorType	= USB_DTYPE_ENDPOINT, \
		.bEndpointAddress	= TXD_EP, \
		.bmAttributes		= USB_EPTYPE_BULK, \
		.wMaxPacketSize		= DATA_SZ, \
		.bInterval		= 0x01, \
	}, \
	.hid = { \
		.bLength		= sizeof(struct usb_interface_descriptor), \
		.bDescriptorType	= USB_DTYPE_INTERFACE, \
		.bInterfaceNumber	= HID_IF, \
		.bAlternateSetting	= 0, \
		.bNumEndpoints		= 1, \
		.bInterfaceClass	= 0x03,		/* HID */ \
		.bInterfaceSubClass	= 0,		/* no boot interface */ \
		.bInterfaceProtocol	= 0, \
		.iInterface		= NO_DESCRIPTOR, \
	}, \
	.hid_desc = { \
		.bLength		= 9, \
		.bDescriptorType	= 0x21,		/* HID */ \
		.bcdHID			= VERSION_BCD(1, 1, 1), \
		.bCountryCode		= 0, \
		.bNumDescriptors	= 1, \
		.bReportType		= 0x22,		/* report */ \
		.wReportLength		= sizeof(report_desc), \
	}, \
	.hid_ep = { \
		.bLength		= sizeof(struct usb_endpoint_descriptor), \
		.bDescriptorType	= USB_DTYPE_ENDPOINT, \
		.bEndpointAddress	= HID_EP, \
		.bmAttributes		= USB_EPTYPE_INTERRUPT, \
		.wMaxPacketSize		= HID_SZ, \
		.bInterval		= 0x01,		/* 1 ms: AC10.R */ \
	}, \
	.mtp = { \
		.bLength		= sizeof(struct usb_interface_descriptor), \
		.bDescriptorType	= USB_DTYPE_INTERFACE, \
		.bInterfaceNumber	= MTP_IF, \
		.bAlternateSetting	= 0, \
		.bNumEndpoints		= 3, \
		.bInterfaceClass	= 0x06,		/* still image (PTP/MTP) */ \
		.bInterfaceSubClass	= 0x01, \
		.bInterfaceProtocol	= 0x01, \
		.iInterface		= 3,		/* "MTP": libmtp's probe (mtp-probe, gvfs) \
						 * takes a class 6 interface by this \
						 * name; the 0xEE OS string it asks \
						 * only of class 00/FF devices, and we \
						 * are EF (composite) */ \
	}, \
	.mtp_out = { \
		.bLength		= sizeof(struct usb_endpoint_descriptor), \
		.bDescriptorType	= USB_DTYPE_ENDPOINT, \
		.bEndpointAddress	= MTP_OUT_EP, \
		.bmAttributes		= USB_EPTYPE_BULK, \
		.wMaxPacketSize		= MTP_SZ, \
		.bInterval		= 0x00, \
	}, \
	.mtp_in = { \
		.bLength		= sizeof(struct usb_endpoint_descriptor), \
		.bDescriptorType	= USB_DTYPE_ENDPOINT, \
		.bEndpointAddress	= MTP_IN_EP, \
		.bmAttributes		= USB_EPTYPE_BULK, \
		.wMaxPacketSize		= MTP_SZ, \
		.bInterval		= 0x00, \
	}, \
	.mtp_int = { \
		.bLength		= sizeof(struct usb_endpoint_descriptor), \
		.bDescriptorType	= USB_DTYPE_ENDPOINT, \
		.bEndpointAddress	= MTP_INT_EP, \
		.bmAttributes		= USB_EPTYPE_INTERRUPT, \
		.wMaxPacketSize		= MTP_INT_SZ, \
		.bInterval		= 0x06, \
	}, \
}
static const struct cdc_config config_desc =
	CDC_CONFIG(sizeof(struct cdc_config), 4);
static const struct cdc_config config_nomtp =
	CDC_CONFIG(offsetof(struct cdc_config, mtp), 3);

/* "USB drive" (R10.3): mass storage and nothing else, as a BIOS wants it,
 * under another product id (a PC keeps what it learnt of one).  Bulk-Only
 * Transport of SCSI, served by usbdrive over /dev/mtpline: the packets go
 * through MTP's two endpoints and its framing. */
static const struct usb_device_descriptor msc_device_desc = {
	.bLength		= sizeof(struct usb_device_descriptor),
	.bDescriptorType	= USB_DTYPE_DEVICE,
	.bcdUSB			= VERSION_BCD(2, 0, 0),
	.bMaxPacketSize0	= EP0_SIZE,
	.idVendor		= 0x0483,	/* ST "Mass Storage", as */
	.idProduct		= 0x5720,	/* the stock firmware's */
	.bcdDevice		= VERSION_BCD(2, 0, 0),
	.iManufacturer		= 1,
	.iProduct		= 2,
	.iSerialNumber		= INTSERIALNO_DESCRIPTOR,
	.bNumConfigurations	= 1,
};

static const struct {
	struct usb_config_descriptor		config;
	struct usb_interface_descriptor		msc;
	struct usb_endpoint_descriptor		out;
	struct usb_endpoint_descriptor		in;
} __attribute__((packed)) msc_config = {
	.config = {
		.bLength		= sizeof(struct usb_config_descriptor),
		.bDescriptorType	= USB_DTYPE_CONFIGURATION,
		.wTotalLength		= sizeof(msc_config),
		.bNumInterfaces		= 1,
		.bConfigurationValue	= 1,
		.iConfiguration		= NO_DESCRIPTOR,
		.bmAttributes		= USB_CFG_ATTR_RESERVED
					| USB_CFG_ATTR_SELFPOWERED,
		.bMaxPower		= USB_CFG_POWER_MA(100),
	},
	.msc = {
		.bLength		= sizeof(struct usb_interface_descriptor),
		.bDescriptorType	= USB_DTYPE_INTERFACE,
		.bNumEndpoints		= 2,
		.bInterfaceClass	= 0x08,		/* mass storage */
		.bInterfaceSubClass	= 0x06,		/* SCSI */
		.bInterfaceProtocol	= 0x50,		/* bulk only */
		.iInterface		= NO_DESCRIPTOR,
	},
	.out = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= MTP_OUT_EP,
		.bmAttributes		= USB_EPTYPE_BULK,
		.wMaxPacketSize		= MTP_SZ,
	},
	.in = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= MTP_IN_EP,
		.bmAttributes		= USB_EPTYPE_BULK,
		.wMaxPacketSize		= MTP_SZ,
	},
};

/* "U2F" (R17.1): a FIDO HID device and nothing else, as on stock.  The
 * 64 byte reports go through MTP's two endpoints (here interrupt ones) and
 * its framing to /dev/mtpline, where the u2f app reads and writes them. */
static const uint8_t fido_report[] = {
	0x06, 0xD0, 0xF1, 0x09, 0x01, 0xA1, 0x01,	/* FIDO, U2F device */
	0x09, 0x20, 0x15, 0x00, 0x26, 0xFF, 0x00,	/* data in */
	0x75, 0x08, 0x95, 0x40, 0x81, 0x02,
	0x09, 0x21, 0x15, 0x00, 0x26, 0xFF, 0x00,	/* data out */
	0x75, 0x08, 0x95, 0x40, 0x91, 0x02,
	0xC0,
};

static const struct usb_device_descriptor u2f_device_desc = {
	.bLength		= sizeof(struct usb_device_descriptor),
	.bDescriptorType	= USB_DTYPE_DEVICE,
	.bcdUSB			= VERSION_BCD(2, 0, 0),
	.bMaxPacketSize0	= EP0_SIZE,
	.idVendor		= 0x0483,	/* as the stock */
	.idProduct		= 0x5741,	/* firmware's U2F */
	.bcdDevice		= VERSION_BCD(2, 0, 0),
	.iManufacturer		= 1,
	.iProduct		= 2,
	.iSerialNumber		= INTSERIALNO_DESCRIPTOR,
	.bNumConfigurations	= 1,
};

static const struct {
	struct usb_config_descriptor		config;
	struct usb_interface_descriptor		hid;
	struct hid_class			hid_desc;
	struct usb_endpoint_descriptor		out;
	struct usb_endpoint_descriptor		in;
} __attribute__((packed)) u2f_config = {
	.config = {
		.bLength		= sizeof(struct usb_config_descriptor),
		.bDescriptorType	= USB_DTYPE_CONFIGURATION,
		.wTotalLength		= sizeof(u2f_config),
		.bNumInterfaces		= 1,
		.bConfigurationValue	= 1,
		.iConfiguration		= NO_DESCRIPTOR,
		.bmAttributes		= USB_CFG_ATTR_RESERVED
					| USB_CFG_ATTR_SELFPOWERED,
		.bMaxPower		= USB_CFG_POWER_MA(100),
	},
	.hid = {
		.bLength		= sizeof(struct usb_interface_descriptor),
		.bDescriptorType	= USB_DTYPE_INTERFACE,
		.bNumEndpoints		= 2,
		.bInterfaceClass	= 0x03,		/* HID */
		.iInterface		= NO_DESCRIPTOR,
	},
	.hid_desc = {
		.bLength		= 9,
		.bDescriptorType	= 0x21,		/* HID */
		.bcdHID			= VERSION_BCD(1, 1, 1),
		.bNumDescriptors	= 1,
		.bReportType		= 0x22,		/* report */
		.wReportLength		= sizeof(fido_report),
	},
	.out = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= MTP_OUT_EP,
		.bmAttributes		= USB_EPTYPE_INTERRUPT,
		.wMaxPacketSize		= MTP_SZ,
		.bInterval		= 5,
	},
	.in = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= MTP_IN_EP,
		.bmAttributes		= USB_EPTYPE_INTERRUPT,
		.wMaxPacketSize		= MTP_SZ,
		.bInterval		= 5,
	},
};

/* "Smart card reader": a CCID device alone, one slot.  Its messages are
 * usbreader's, over /dev/mtpline; the interrupt endpoint says that a card
 * came or went (the line's event frames).  usbreader does the card: the NFC
 * front end stays in user space.  The id is our own: Windows and macOS take
 * the class, Linux needs it listed in libccid (docs/manual/usb-reader.md). */
static const struct usb_device_descriptor ccid_device_desc = {
	.bLength		= sizeof(struct usb_device_descriptor),
	.bDescriptorType	= USB_DTYPE_DEVICE,
	.bcdUSB			= VERSION_BCD(2, 0, 0),
	.bMaxPacketSize0	= EP0_SIZE,
	.idVendor		= 0x0483,
	.idProduct		= 0x5742,
	.bcdDevice		= VERSION_BCD(2, 0, 0),
	.iManufacturer		= 1,
	.iProduct		= 2,
	.iSerialNumber		= INTSERIALNO_DESCRIPTOR,
	.bNumConfigurations	= 1,
};

static const struct {
	struct usb_config_descriptor		config;
	struct usb_interface_descriptor		ccid;
	uint8_t					ccid_desc[54];
	struct usb_endpoint_descriptor		out;
	struct usb_endpoint_descriptor		in;
	struct usb_endpoint_descriptor		intr;
} __attribute__((packed)) ccid_config = {
	.config = {
		.bLength		= sizeof(struct usb_config_descriptor),
		.bDescriptorType	= USB_DTYPE_CONFIGURATION,
		.wTotalLength		= sizeof(ccid_config),
		.bNumInterfaces		= 1,
		.bConfigurationValue	= 1,
		.iConfiguration		= NO_DESCRIPTOR,
		.bmAttributes		= USB_CFG_ATTR_RESERVED
					| USB_CFG_ATTR_SELFPOWERED,
		.bMaxPower		= USB_CFG_POWER_MA(100),
	},
	.ccid = {
		.bLength		= sizeof(struct usb_interface_descriptor),
		.bDescriptorType	= USB_DTYPE_INTERFACE,
		.bNumEndpoints		= 3,
		.bInterfaceClass	= 0x0B,		/* smart card */
		.iInterface		= NO_DESCRIPTOR,
	},
	.ccid_desc = {			/* CCID 1.1, table 5.1-1 */
		54, 0x21, 0x10, 0x01,	/* length, type, bcdCCID 1.10 */
		0, 0x07,		/* one slot; 5, 3 and 1.8 V */
		0x02, 0, 0, 0,		/* protocols: T=1 */
		0xFC, 0x0D, 0, 0,	/* default clock 3580 kHz */
		0xFC, 0x0D, 0, 0,	/* maximum clock */
		0,			/* clock list */
		0x80, 0x25, 0, 0,	/* data rate 9600 */
		0x80, 0x25, 0, 0,	/* maximum */
		0,			/* rate list */
		0xFE, 0, 0, 0,		/* IFSD 254 */
		0, 0, 0, 0,		/* synchronous protocols: none */
		0, 0, 0, 0,		/* mechanical: none */
		0x7E, 0, 0x02, 0,	/* automatic everything, short APDUs */
		0x0F, 0x01, 0, 0,	/* message of 271 bytes */
		0xFF, 0xFF,		/* class bytes echoed */
		0, 0,			/* no LCD */
		0, 1,			/* no PIN pad; one busy slot */
	},
	.out = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= MTP_OUT_EP,
		.bmAttributes		= USB_EPTYPE_BULK,
		.wMaxPacketSize		= MTP_SZ,
	},
	.in = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= MTP_IN_EP,
		.bmAttributes		= USB_EPTYPE_BULK,
		.wMaxPacketSize		= MTP_SZ,
	},
	.intr = {
		.bLength		= sizeof(struct usb_endpoint_descriptor),
		.bDescriptorType	= USB_DTYPE_ENDPOINT,
		.bEndpointAddress	= MTP_INT_EP,
		.bmAttributes		= USB_EPTYPE_INTERRUPT,
		.wMaxPacketSize		= MTP_INT_SZ,
		.bInterval		= 0x20,
	},
};

/* "MIDI": a USB-MIDI 1.0 device alone, one cable each way, which every
 * system takes with its own driver.  The 4 byte event packets are the midi
 * app's, over /dev/mtpline; no class requests. */
static const struct usb_device_descriptor midi_device_desc = {
	.bLength		= sizeof(struct usb_device_descriptor),
	.bDescriptorType	= USB_DTYPE_DEVICE,
	.bcdUSB			= VERSION_BCD(2, 0, 0),
	.bMaxPacketSize0	= EP0_SIZE,
	.idVendor		= 0x0483,
	.idProduct		= 0x5743,
	.bcdDevice		= VERSION_BCD(2, 0, 0),
	.iManufacturer		= 1,
	.iProduct		= 2,
	.iSerialNumber		= INTSERIALNO_DESCRIPTOR,
	.bNumConfigurations	= 1,
};

#define MIDI_CONFIG_LEN	101
static const uint8_t midi_config[MIDI_CONFIG_LEN] = {
	9, 2, MIDI_CONFIG_LEN, 0, 2, 1, 0, 0xC0, 50,	/* two interfaces */
	9, 4, 0, 0, 0, 1, 1, 0, 0,		/* audio control, empty */
	9, 0x24, 1, 0x00, 0x01, 9, 0, 1, 1,	/*   its header: 1 stream */
	9, 4, 1, 0, 2, 1, 3, 0, 0,		/* MIDI streaming */
	7, 0x24, 1, 0x00, 0x01, 65, 0,		/*   header */
	6, 0x24, 2, 1, 1, 0,			/*   IN jack 1, embedded */
	6, 0x24, 2, 2, 2, 0,			/*   IN jack 2, external */
	9, 0x24, 3, 1, 3, 1, 2, 1, 0,		/*   OUT jack 3, from 2 */
	9, 0x24, 3, 2, 4, 1, 1, 1, 0,		/*   OUT jack 4, from 1 */
	9, 5, MTP_OUT_EP, 2, MTP_SZ, 0, 0, 0, 0,	/* bulk OUT ... */
	5, 0x25, 1, 1, 1,			/*   ... into jack 1 */
	9, 5, MTP_IN_EP, 2, MTP_SZ, 0, 0, 0, 0,	/* bulk IN ... */
	5, 0x25, 1, 1, 3,			/*   ... from jack 3 */
};

static const struct usb_string_descriptor lang_desc =
	USB_ARRAY_DESC(USB_LANGID_ENG_US);
static const struct usb_string_descriptor manuf_desc =
	USB_STRING_DESC("Galtzagorriak");
static const struct usb_string_descriptor prod_desc =
	USB_STRING_DESC("Galtzagorriak MINIX on Flipper Zero");
static const struct usb_string_descriptor mtp_desc = USB_STRING_DESC("MTP");
static const struct usb_string_descriptor *const dtable[] = {
	&lang_desc, &manuf_desc, &prod_desc, &mtp_desc,
};

/* Windows (nothing installed on the PC, R10.4): string 0xEE is the
 * Microsoft OS string "MSFT100" and the vendor code; the request with that
 * code and wIndex 4 returns the extended compat ID, which names interface 3
 * as "MTP", so the in-box WPD driver takes it (AC10.4.1). */
static const struct usb_string_descriptor os_desc =
	USB_STRING_DESC("MSFT100M");	/* the last char is MTP_VENDOR + pad 0 */
static const uint8_t compat_id[40] = {
	40, 0, 0, 0,  0, 1,  4, 0,  1,  0, 0, 0, 0, 0, 0, 0,	/* header */
	MTP_IF, 1,  'M', 'T', 'P', 0, 0, 0, 0, 0,		/* the function */
	0, 0, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0, 0,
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
/* what the Flipper enumerates as, in one byte (the kernel's RAM is at its
 * budget): the MTP interface is offered (#572); mass storage (R10.3) or a
 * U2F key (R17.1) instead of it all */
#define AS_FILES	1
#define AS_DRIVE	2
#define AS_U2F		4
#define AS_CCID		8
#define AS_MIDI		16
static uint8_t persona;
#define mtp_files	(persona & AS_FILES)
#define alone	(persona & (AS_DRIVE | AS_U2F | AS_CCID | AS_MIDI))	/* one device only */
#define u2f		(persona & AS_U2F)
#define ccid		(persona & AS_CCID)
#define midi		(persona & AS_MIDI)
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

/* ---- MTP (T29b, R10.4) ------------------------------------------------
 * mtpd's framed stream (mtpd/mtpfd.c) through /dev/mtpline (kernel/arm/
 * mtpline.c): hal_line_getc() hands the kernel the host's bulk OUT packets
 * as frames (a 2 byte header, the packet's bytes), a class Cancel request
 * as 0xFFFF and a gone host as 0; hal_line_write() takes mtpd's frames
 * apart again and sends them as bulk IN packets (a frame's bytes are
 * collected into 64 byte packets; the frame with F_END ends the transfer
 * with a short packet or a zero length packet) or as an interrupt IN
 * event (collected in the bulk buffer, which is empty between containers).
 * 64 B in, 64 B out, a few bytes of state, and no ring in the kernel
 * either.  Nothing is queued in the kernel: a full
 * buffer with the IN endpoint busy makes hal_line_write() take less than
 * it was given, and the kernel's writer waits for line_event().  With no
 * host (not configured, suspended) the bytes are dropped, so that nothing
 * ever waits for a cable. */
#define F_EVENT		0x8000
#define F_END		0x4000
#define MF_ACT		1	/* mtpd has been given bytes: a hangup matters */
#define MF_HANG		2	/* the host is gone: tell mtpd once */
#define MF_CANCEL	4	/* Cancel class request: tell mtpd once */

static uint8_t mtp_rx[MTP_SZ], mtp_tx[MTP_SZ];
static volatile uint8_t mtp_rn, mtp_ri;	/* packet's bytes, given so far */
static volatile uint8_t mtp_st;		/* its header has been given */
static volatile uint8_t mtp_hn;		/* header bytes still to give */
static volatile uint16_t mtp_h;		/*   the header (little endian) */
static volatile uint8_t mtp_fl;		/* MF_* */
static volatile uint8_t mtp_pause;	/* a packet waits in the endpoint */
static volatile uint8_t mtp_tn;		/* bytes in mtp_tx */
static volatile uint8_t mtp_txb, mtp_evb;	/* IN / interrupt IN busy */
static volatile uint8_t mtp_pend;	/* F_END: flush (short packet or ZLP) */
static volatile uint8_t mtp_full;	/* the last packet had 64 bytes */
static uint8_t mtp_wh, mtp_en;		/* write: header bytes, event bytes */
static uint16_t mtp_wl, mtp_wf;		/*   frame bytes to go, its flags */
#define MF_KEEP		0x1000		/* in mtp_wf: the event is being kept */

/* A host for mtpd's bytes.  Not while the hangup waits to be read (#593):
 * what mtpd still writes then was meant for the host that went, and the
 * next one may be there already. */
static int mtp_up(void)
{
	return configured && started == 1 && !(mtp_fl & MF_HANG);
}

/* The host went (reset, deconfigured, suspended): what mtpd has not read
 * is dropped, what it has not sent too; mtpd gets the hangup frame if it
 * has been talking.  Interrupts masked, or in the USB interrupt. */
static void mtp_gone(void)
{
	if (mtp_fl & MF_ACT) mtp_fl |= MF_HANG;
	if (!mtp_st) mtp_rn = mtp_ri = 0;
	/* A packet left in the endpoint goes too; read, or the endpoint
	 * would refuse all others after a suspend without a reset (#593). */
	if (mtp_pause) (void) usbd_ep_read(&udev, MTP_OUT_EP, mtp_rx, 0);
	mtp_pause = 0;
	mtp_tn = 0;
	mtp_txb = mtp_evb = mtp_pend = mtp_full = 0;
	line_event();
}

static void mtp_rxev(usbd_device *dev, uint8_t event, uint8_t ep)
{
	int n;

	(void) event; (void) ep;
	if (mtp_rn != 0) {			/* the last one is still being read */
		mtp_pause = 1;
		return;
	}
	n = usbd_ep_read(dev, MTP_OUT_EP, mtp_rx, MTP_SZ);
	if (n > 0) {
		mtp_rn = (uint8_t) n;
		mtp_ri = 0;
		line_event();
	}
}

/* Send the buffer if it is a full packet or a flush is due, and the
 * endpoint is free; 1 when nothing is pending any more (the buffer takes
 * more bytes).  Interrupts masked, or in the USB interrupt. */
static int mtp_txgo(void)
{
	if (!mtp_up()) {
		mtp_tn = 0;
		mtp_pend = 0;
		return 1;
	}
	if (mtp_tn == MTP_SZ || (mtp_pend && (mtp_tn != 0 || mtp_full))) {
		if (mtp_txb || usbd_ep_write(&udev, MTP_IN_EP, mtp_tx, mtp_tn) < 0)
			return 0;
		mtp_txb = 1;
		mtp_full = mtp_tn == MTP_SZ;
		mtp_tn = 0;
		if (!mtp_full) mtp_pend = 0;	/* a full one needs the ZLP */
	} else {
		mtp_pend = 0;			/* nothing to end */
	}
	return !mtp_pend;
}

/* One callback per endpoint number, both directions (libusb_stm32). */
static void mtp_bulk(usbd_device *dev, uint8_t event, uint8_t ep)
{
	if (event != usbd_evt_eptx) {
		mtp_rxev(dev, event, ep);
		return;
	}
	mtp_txb = 0;
	mtp_txgo();
	line_event();
}

static void mtp_int_done(usbd_device *dev, uint8_t event, uint8_t ep)
{
	(void) dev; (void) event; (void) ep;
	mtp_evb = 0;
}

/* The MTP interface's class requests (PTP 1.1, annex D.5): Cancel,
 * Get Device Status; Device Reset ends the session like a gone host. */
static usbd_respond mtp_control(usbd_device *dev, usbd_ctlreq *req)
{
	static const uint8_t ok_status[4] = { 4, 0, 0x01, 0x20 };	/* 0x2001 */

	if ((req->bmRequestType & USB_REQ_TYPE) != USB_REQ_CLASS)
		return usbd_fail;
	switch (req->bRequest) {
	case 0x64:				/* Cancel Request */
		if (mtp_fl & MF_ACT) mtp_fl |= MF_CANCEL;
		line_event();
		return usbd_ack;
	case 0x66:				/* Get Device Status */
		dev->status.data_ptr = (void *) ok_status;
		dev->status.data_count = sizeof ok_status;
		return usbd_ack;
	case 0x67:				/* Device Reset */
		mtp_gone();
		return usbd_ack;
	default:				/* 0x65 extended events: none */
		return usbd_fail;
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
		desc = u2f ? &u2f_device_desc
		     : ccid ? (const void *) &ccid_device_desc
		     : midi ? (const void *) &midi_device_desc
		     : alone ? (const void *) &msc_device_desc : (const void *) &device_desc;
		break;
	case USB_DTYPE_CONFIGURATION:
		if (u2f) {
			desc = &u2f_config;
			len = sizeof(u2f_config);
		} else if (ccid) {
			desc = &ccid_config;
			len = sizeof(ccid_config);
		} else if (midi) {
			desc = midi_config;
			len = sizeof(midi_config);
		} else if (alone) {
			desc = &msc_config;
			len = sizeof(msc_config);
		} else if (mtp_files) {
			desc = &config_desc;
			len = sizeof(config_desc);
		} else {			/* #572: MTP on demand */
			desc = &config_nomtp;
			len = offsetof(struct cdc_config, mtp);
		}
		break;
	case USB_DTYPE_STRING:
		if (dnumber == 0xEE) {			/* Microsoft OS string */
			if (!mtp_files || alone) return usbd_fail;
			desc = &os_desc;
			break;
		}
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
			dev->status.data_ptr = (void *) (u2f ? fido_report
							      : report_desc);
			dev->status.data_count = u2f ? sizeof fido_report
						     : sizeof report_desc;
		} else if ((req->wValue >> 8) == 0x21) {
			dev->status.data_ptr = (void *) (u2f
				? &u2f_config.hid_desc : &config_desc.hid_desc);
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

/* Mass storage's class requests (BOT 3): Get Max LUN (one unit) and the
 * reset, which usbdrive sees as a gone host: it forgets the command. */
static usbd_respond msc_control(usbd_device *dev, usbd_ctlreq *req)
{
	static const uint8_t lun0[1];

	if ((req->bmRequestType & USB_REQ_TYPE) != USB_REQ_CLASS
	    || req->wIndex != 0) return usbd_fail;
	if (req->bRequest == 0xFE) {
		dev->status.data_ptr = (void *) lun0;
		dev->status.data_count = req->wLength < 1 ? 0 : 1;
		return usbd_ack;
	}
	if (req->bRequest != 0xFF) return usbd_fail;
	mtp_gone();
	return usbd_ack;
}

static usbd_respond cdc_control(usbd_device *dev, usbd_ctlreq *req,
					usbd_rqc_callback *callback)
{
	(void) callback;
	/* K5 (security review 2026-11-16): the host halts an IN endpoint or
	 * clears the halt.  A packet in flight is gone then and no completion
	 * event comes: tx_busy stayed set, and the console's output stopped
	 * until the cable was pulled; MTP's the same (#593; libmtp clears the
	 * halts after an error).  Nothing is in flight any more; when the halt
	 * is cleared (done here, as the library would) the output goes on.  A
	 * halted endpoint refuses the packet (see tx_kick). */
	if ((req->bmRequestType & (USB_REQ_RECIPIENT | USB_REQ_TYPE))
	    == (USB_REQ_ENDPOINT | USB_REQ_STANDARD)
	    && (req->bRequest == USB_STD_SET_FEATURE
		|| req->bRequest == USB_STD_CLEAR_FEATURE)) {
		if (req->wIndex == TXD_EP) tx_busy = last_full = 0;
		else if (req->wIndex == MTP_IN_EP) mtp_txb = 0;
		else if (req->wIndex == MTP_INT_EP) mtp_evb = 0;
		else return usbd_fail;
		if (req->bRequest == USB_STD_SET_FEATURE) return usbd_fail;
		dev->driver->ep_setstall(req->wIndex, 0);
		tx_kick();		/* each only if it has something */
		mtp_txgo();
		line_event();
		return usbd_ack;
	}
	if (alone && (req->bmRequestType & USB_REQ_RECIPIENT)
						== USB_REQ_INTERFACE) {
		if (ccid) {		/* Abort: the bulk message says it too */
			return (req->bmRequestType & USB_REQ_TYPE)
				== USB_REQ_CLASS && req->bRequest == 0x01
				? usbd_ack : usbd_fail;
		}
		if (midi) return usbd_fail;
		if (!u2f) return msc_control(dev, req);
		return req->wIndex == 0 ? hid_control(dev, req) : usbd_fail;
	}
	if ((req->bmRequestType & (USB_REQ_RECIPIENT | USB_REQ_TYPE
				   | USB_REQ_DEVTOHOST))
	    == (USB_REQ_DEVICE | USB_REQ_VENDOR | USB_REQ_DEVTOHOST)
	    && req->bRequest == MTP_VENDOR && req->wIndex == 4 && mtp_files
	    && !alone) {
		dev->status.data_ptr = (void *) compat_id;	/* extended compat ID */
		dev->status.data_count = sizeof compat_id;
		return usbd_ack;
	}
	if (req->wIndex == MTP_IF && mtp_files
	    && (req->bmRequestType & USB_REQ_RECIPIENT) == USB_REQ_INTERFACE)
		return mtp_control(dev, req);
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
		mtp_gone();
		usbd_ep_deconfig(dev, MTP_INT_EP);
		usbd_ep_deconfig(dev, MTP_IN_EP);
		usbd_ep_deconfig(dev, MTP_OUT_EP);
		usbd_reg_endpoint(dev, MTP_INT_EP, 0);
		usbd_reg_endpoint(dev, MTP_IN_EP, 0);
		usbd_reg_endpoint(dev, MTP_OUT_EP, 0);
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
		if (alone) {
			uint8_t type = u2f ? USB_EPTYPE_INTERRUPT
					   : USB_EPTYPE_BULK;

			usbd_ep_config(dev, MTP_OUT_EP, type, MTP_SZ);
			usbd_ep_config(dev, MTP_IN_EP, type, MTP_SZ);
			usbd_reg_endpoint(dev, MTP_OUT_EP, mtp_bulk);
			if (ccid) {
				usbd_ep_config(dev, MTP_INT_EP,
					USB_EPTYPE_INTERRUPT, MTP_INT_SZ);
				usbd_reg_endpoint(dev, MTP_INT_EP,
					mtp_int_done);
			}
			configured = 1;
			mtp_gone();
			hid_event(HAL_HID_EV_STATE);
			return usbd_ack;
		}
		usbd_ep_config(dev, RXD_EP, USB_EPTYPE_BULK, DATA_SZ);
		usbd_ep_config(dev, TXD_EP, USB_EPTYPE_BULK, DATA_SZ);
		usbd_ep_config(dev, NTF_EP, USB_EPTYPE_INTERRUPT, NTF_SZ);
		usbd_reg_endpoint(dev, RXD_EP, cdc_rxtx);
		usbd_reg_endpoint(dev, TXD_EP, cdc_rxtx);
		usbd_ep_config(dev, HID_EP, USB_EPTYPE_INTERRUPT, HID_SZ);
		usbd_reg_endpoint(dev, HID_EP, hid_tx);
		usbd_ep_config(dev, MTP_OUT_EP, USB_EPTYPE_BULK, MTP_SZ);
		usbd_ep_config(dev, MTP_IN_EP, USB_EPTYPE_BULK, MTP_SZ);
		usbd_ep_config(dev, MTP_INT_EP, USB_EPTYPE_INTERRUPT, MTP_INT_SZ);
		usbd_reg_endpoint(dev, MTP_OUT_EP, mtp_bulk);	/* and IN */
		usbd_reg_endpoint(dev, MTP_INT_EP, mtp_int_done);
		configured = 1;
		tx_busy = last_full = hid_busy = 0;
		mtp_gone();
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
	/* A reset ends the configuration; the driver has cleared the
	 * endpoints.  The next SET_CONFIGURATION starts it all again. */
	if (event == usbd_evt_reset) configured = hid_busy = 0;
	if (event == usbd_evt_susp || event == usbd_evt_reset) mtp_gone();
	if (started != was || event == usbd_evt_reset)
		hid_event(HAL_HID_EV_STATE);
}

/* "USB files" (#572, the user's wish 2026-12-02): the MTP interface only
 * when asked, so a PC shows no "new file device" at every start.  A change
 * is a disconnect of the pull-up for 20 ms (a hub sees it in microseconds)
 * and a new enumeration with or without the interface; the console drops
 * for that moment too.  mtpd, if it runs, gets its hangup as on unplug. */
/* Off the bus for a moment and on again as another device; what was
 * configured is gone, and nobody has the console's port open. */
static void usb_again(uint8_t next)
{
	if (started) usbd_connect(&udev, false);
	persona = next;
	configured = dtr = tx_busy = last_full = rx_paused = hid_busy = 0;
	mtp_gone();
	if (!started) return;
	hal_delay_ms(20);
	usbd_connect(&udev, true);
	hid_event(HAL_HID_EV_STATE);
}

/* 0 the usual device, 1 mass storage, 2 a U2F key, 3 a smart card reader,
 * 4 MIDI (<minix/usbfiles.h>). */
int hal_usb_drive(int on)
{
	uint8_t next = persona & AS_FILES;

	if (on >= 0) {
		if (on == 2) next |= AS_U2F;
		else if (on == 3) next |= AS_CCID;
		else if (on == 4) next |= AS_MIDI;
		else if (on != 0) next |= AS_DRIVE;
		if (next != persona) usb_again(next);
	}
	return midi ? 4 : ccid ? 3 : u2f ? 2 : alone ? 1 : 0;
}

int hal_usb_files(int on)
{
	if (on >= 0 && (on != 0) != (mtp_files != 0)) {
		if (alone) persona ^= AS_FILES;		/* for afterwards */
		else usb_again(persona ^ AS_FILES);
	}
	return mtp_files != 0;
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
static uint8_t hid_via;		/* HID_VIA_*: 0 auto, 1 USB, 2 BLE */

void hal_hid_via(unsigned via) { hid_via = (uint8_t) (via > 2 ? 0 : via); }

uint32_t hal_hid_state(void)
{
	uint32_t st = 0;

	if (hid_via != 1 && hal_ble_hid_on())	/* a Bluetooth host listens */
		return HAL_HID_ATTACHED | HAL_HID_CONFIGURED | HAL_HID_BLE
			| (uint32_t) hid_led << 16;
	if (hid_via == 2) return 0;		/* only Bluetooth: none */
	if (started) st |= HAL_HID_ATTACHED;
	if (configured && !alone) st |= HAL_HID_CONFIGURED;
	if (started == 2) st |= HAL_HID_SUSPENDED;
	return st | (uint32_t) hid_led << 16;
}

int hal_hid_send(unsigned kind, const uint8_t *rep, unsigned n)
{
	uint8_t pkt[HID_SZ];
	uint32_t s, spin;

	if (hid_via != 1 && hal_ble_hid_send(kind, rep, n) == 0)
		return 0;				/* #540 */
	if (hid_via == 2) return -1;		/* only Bluetooth */
	if (kind > HAL_HID_PAD || n + 1 > HID_SZ || !configured || alone
						|| started != 1) return -1;
	pkt[0] = (uint8_t) (kind + RID_KBD);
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

/* The MTP line, for the kernel's /dev/mtpline (kernel/arm/mtpline.c). */
void hal_line_init(void) { }
int hal_line_irq(void) { return -1; }	/* no interrupt of its own: the USB's */
void hal_line_rx_irq(int on) { (void) on; }	/* the endpoint stays NAK */

/* A new open of the line: whatever a dead mtpd left half written goes.
 * Not while the line is usbdrive's, usbreader's or the u2f app's: devd opens it too,
 * to wait for MTP, and would cut their frame in two. */
void hal_line_open(void)
{
	uint32_t s = irq_save();

	if (!alone) {
		mtp_wh = mtp_en = 0;
		mtp_wl = mtp_wf = 0;
		mtp_tn = 0;
		mtp_pend = 0;
	}
	irq_restore(s);
}

/* The next byte of the framed stream from the host, or -1. */
int hal_line_getc(void)
{
	int c = -1;
	uint32_t s = irq_save();

	if (mtp_hn == 0 && !(mtp_st && mtp_ri < mtp_rn)) {	/* between frames */
		mtp_st = 0;
		if (mtp_fl & MF_HANG) {
			mtp_fl &= ~(MF_HANG | MF_CANCEL | MF_ACT);
			mtp_h = 0;
			mtp_hn = 2;
		} else if (mtp_fl & MF_CANCEL) {
			mtp_fl &= ~MF_CANCEL;
			mtp_h = 0xFFFF;
			mtp_hn = 2;
		} else if (mtp_rn != 0) {
			mtp_h = mtp_rn;
			mtp_hn = 2;
			mtp_st = 1;
			mtp_fl |= MF_ACT;
		}
	}
	if (mtp_hn != 0) {
		c = (mtp_h >> (mtp_hn == 2 ? 0 : 8)) & 0xFF;
		mtp_hn--;
	} else if (mtp_st && mtp_ri < mtp_rn) {
		c = mtp_rx[mtp_ri++];
		if (mtp_ri == mtp_rn) {			/* the packet is through */
			mtp_rn = mtp_ri = mtp_st = 0;
			if (mtp_pause) {		/* fetch the next, re-arm */
				mtp_pause = 0;
				mtp_rxev(&udev, usbd_evt_eprx, MTP_OUT_EP);
			}
		}
	}
	irq_restore(s);
	return c;
}

/* Whether hal_line_getc() would return a byte. */
int hal_line_avail(void)
{
	int r;
	uint32_t s = irq_save();

	r = mtp_hn != 0 || (mtp_st && mtp_ri < mtp_rn)
	    || (mtp_fl & (MF_HANG | MF_CANCEL)) || mtp_rn != 0;
	irq_restore(s);
	return r;
}

/* Whether hal_line_write() takes more now. */
int hal_line_room(void)
{
	int r;
	uint32_t s = irq_save();

	r = !mtp_up() || !(mtp_tn == MTP_SZ || mtp_pend);
	irq_restore(s);
	return r;
}

/* MIDI is live: a write (one frame, whole event packets) never waits.  A
 * computer that has no port open takes nothing, and the app must go on:
 * what does not fit behind the packet in the endpoint is dropped.
 * Interrupts masked. */
static void midi_write(const uint8_t *p, unsigned n)
{
	if (!mtp_up() || mtp_tn + n > MTP_SZ - 4) return;
	memcpy(mtp_tx + mtp_tn, p, n);
	mtp_tn += n;
	mtp_pend = 1;		/* now, or when the endpoint is free */
	mtp_txgo();
}

/* mtpd's frames: take what can go now, the number of bytes used.  A full
 * packet buffer with the endpoint busy stops it (the rest is written when
 * line_event() says the endpoint is free).  -1: the host has gone and
 * mtpd has not read the hangup yet; the frame is forgotten (#593). */
int hal_line_write(const uint8_t *p, unsigned n)
{
	unsigned done = 0;
	uint32_t s = irq_save();

	if (mtp_fl & MF_HANG) {
		mtp_wh = mtp_en = mtp_tn = mtp_pend = 0;
		irq_restore(s);
		return -1;
	}
	if (midi) {
		midi_write(p + 2, n < 2 ? 0 : n - 2);
		irq_restore(s);
		return n;
	}
	while (done < n) {
		if (mtp_wh < 2) {			/* the frame header */
			if (mtp_wh == 0) {
				mtp_wf = p[done];
			} else {
				mtp_wf |= (uint16_t) p[done] << 8;
				mtp_wl = mtp_wf & 0x7FF;
				mtp_wf &= F_EVENT | F_END;
			}
			mtp_wh++;
			done++;
			if (mtp_wh == 2 && mtp_wl == 0) mtp_wh = 0;
			if (mtp_wh == 2 && (mtp_wf & F_EVENT) && mtp_tn == 0
			    && !mtp_pend && !mtp_evb && mtp_up())
				mtp_wf |= MF_KEEP;	/* else dropped: hints */
			continue;
		}
		if (mtp_wf & F_EVENT) {
			if ((mtp_wf & MF_KEEP) && mtp_en < MTP_INT_SZ)
				mtp_tx[mtp_en++] = p[done];
			done++;
			if (--mtp_wl == 0) {
				mtp_wh = 0;
				if ((mtp_wf & MF_KEEP) && mtp_en > 0 && mtp_up()
				    && usbd_ep_write(&udev, MTP_INT_EP, mtp_tx,
						     mtp_en) >= 0)
					mtp_evb = 1;
				mtp_en = 0;
			}
			continue;
		}
		if (mtp_tn == MTP_SZ || mtp_pend) {
			if (!mtp_txgo()) break;
		}
		mtp_tx[mtp_tn++] = p[done++];
		if (mtp_tn == MTP_SZ) mtp_txgo();	/* on its way if it can */
		if (--mtp_wl == 0) {
			mtp_wh = 0;
			if (mtp_wf & F_END) {
				mtp_pend = 1;
				mtp_txgo();
			}
		}
	}
	irq_restore(s);
	return done;
}
