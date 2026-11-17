#ifndef __USB_PROTOCOL_H_
#define __USB_PROTOCOL_H_

#include <stdint.h>

#define USB_CMD_PING               0x01
#define USB_CMD_KEY_SIM            0x02
#define USB_CMD_SETTINGS_GET       0x03
#define USB_CMD_SETTINGS_SET       0x04
#define USB_CMD_SCREEN_READ_CHUNK  0x05

void usb_protocol_init(void);
void usb_protocol_rx_isr(const uint8_t *buf, uint32_t len);
void usb_protocol_poll(void);

#endif
