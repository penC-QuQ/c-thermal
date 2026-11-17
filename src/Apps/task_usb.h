#ifndef __TASK_USB_H_
#define __TASK_USB_H_

#include <stdbool.h>

void task_usb_frame_finish();
void usbd_ctrl_out_packet_received(uint8_t *buf, uint32_t len);
bool task_usb_is_host_connected(void);

#endif
