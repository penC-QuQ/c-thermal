#ifndef __USB_PROTOCOL_H_
#define __USB_PROTOCOL_H_

#include <stdbool.h>
#include <stdint.h>

#define USB_CMD_PING               0x01
#define USB_CMD_KEY_SIM            0x02
#define USB_CMD_SETTINGS_GET       0x03
#define USB_CMD_SETTINGS_SET       0x04
#define USB_CMD_SCREEN_READ_CHUNK  0x05
#define USB_CMD_REBOOT_BOOTLOADER  0x06

/* 上位机 SDK 的会话握手走 EP0 厂商请求（不占用 bulk 控制管道），
   wValue = 操作码；attach 后需要按心跳周期续命，超时视为掉线。 */
#define USB_SESSION_REQUEST_CODE   0x18
#define USB_SESSION_OP_DETACH      0
#define USB_SESSION_OP_ATTACH      1
#define USB_SESSION_OP_KEEPALIVE   2
#define USB_SESSION_TIMEOUT_MS     3000

void usb_protocol_init(void);
void usb_protocol_rx_isr(const uint8_t *buf, uint32_t len);
void usb_protocol_poll(void);

void usb_protocol_sdk_attach(void);
void usb_protocol_sdk_keepalive(void);
void usb_protocol_sdk_detach(void);
bool usb_protocol_sdk_connected(void);

#endif
