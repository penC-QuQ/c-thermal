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
#define USB_CMD_THERMAL_READ       0x07

/* 0x07 原始温度应答固定长度与字段规格 */
#define USB_THERMAL_ACK_LEN        28
#define USB_THERMAL_ROWS           24
#define USB_THERMAL_COLS           32
#define USB_THERMAL_DATA_LEN       (USB_THERMAL_ROWS * USB_THERMAL_COLS)
#define USB_THERMAL_FORMAT_CENTI_C 1
#define USB_THERMAL_HEADER_VERSION 1

#define USB_THERMAL_STATUS_OK       0
#define USB_THERMAL_STATUS_BUSY     1
#define USB_THERMAL_STATUS_NO_FRAME 2
#define USB_THERMAL_STATUS_ERROR    3

#define USB_PING_CAP_THERMAL_RAW    0x01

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
