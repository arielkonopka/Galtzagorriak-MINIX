/* Host stub of flipper/hal/hal.h: the USB part. */
int hal_usb_init(void);
int hal_usb_irq(void);
void hal_usb_poll(void);
int hal_usb_connected(void);
int hal_usb_awake(void);
unsigned hal_usb_write(const void *buf, unsigned n);
unsigned hal_usb_room(void);
int hal_usb_getc(void);
int hal_usb_peekc(void);
#define HAL_HID_ATTACHED	0x01
#define HAL_HID_CONFIGURED	0x02
#define HAL_HID_SUSPENDED	0x04
#define HAL_HID_KBD		0
#define HAL_HID_MOUSE		1
#define HAL_HID_CONS		2
#define HAL_HID_EV_STATE	1
#define HAL_HID_EV_LED		2
void hid_event(unsigned what);
