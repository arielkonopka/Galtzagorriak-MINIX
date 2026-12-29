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
#define HAL_HID_BLE		0x08
#define HAL_HID_KBD		0
#define HAL_HID_MOUSE		1
#define HAL_HID_CONS		2
#define HAL_HID_PAD		3
#define HAL_HID_EV_STATE	1
#define HAL_HID_EV_LED		2
void hid_event(unsigned what);
int hal_ble_hid_on(void);
int hal_ble_hid_send(unsigned kind, const unsigned char *rep, unsigned n);
uint32_t hal_hid_state(void);
void hal_hid_via(unsigned via);
int hal_hid_send(unsigned kind, const uint8_t *rep, unsigned n);
/* USB files on demand (#572) */
int hal_usb_files(int on);
int hal_usb_drive(int on);
void hal_delay_ms(uint32_t ms);
/* the MTP line (T29b) */
int hal_line_getc(void);
int hal_line_avail(void);
int hal_line_write(const uint8_t *p, unsigned n);
int hal_line_room(void);
void hal_line_open(void);
void line_event(void);
