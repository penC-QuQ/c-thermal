#ifndef __TASK_USB_H_
#define __TASK_USB_H_

void task_usb_frame_finish();
void usbd_ctrl_out_packet_received(uint8_t *buf, uint32_t len);

#endif