#ifndef __USB_SERIAL_H_
#define __USB_SERIAL_H_

#include <stdbool.h>
#include <stdint.h>

/* CDC ACM 虚拟串口的接口号与端点号，必须和 library/CherryUSB/usbd.c 里的描述符一致 */
#define USB_SERIAL_INTF_NUM  0x04
#define USB_SERIAL_NOTIFY_EP 0x82
#define USB_SERIAL_OUT_EP    0x02
#define USB_SERIAL_IN_EP     0x87

void usb_serial_reset(void);
void usb_serial_poll(void);
bool usb_serial_is_opened(void);
uint32_t usb_serial_write(const uint8_t *data, uint32_t len);
uint32_t usb_serial_read(uint8_t *data, uint32_t len);
void usb_serial_putc(uint8_t ch);

/* 下面几个由 usbd.c 转发 CDC 类请求与端点事件进来 */
struct usb_setup_packet;
int usb_serial_class_request(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len);
void usb_serial_notify(uint8_t busid, uint8_t event, void *arg);
void usb_serial_ep_in_done(uint8_t busid, uint8_t ep, uint32_t nbytes);
void usb_serial_ep_out(uint8_t busid, uint8_t ep, uint32_t nbytes);

#endif
