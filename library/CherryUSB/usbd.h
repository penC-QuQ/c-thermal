#ifndef __USBD_H_
#define __USBD_H_

void usbd_init();
void usbd_reset();

void usbd_video_send_frame(uint8_t busid);
void usbd_send_thermal_data(float *data, uint32_t len);

#endif