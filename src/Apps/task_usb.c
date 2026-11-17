#include "colour.h"
#include "main.h"
#include "task_usb.h"
#include "usbd_core.h"
#include "usb_protocol.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "log.h"

SemaphoreHandle_t frame_finish = NULL;

void task_usb()
{
    frame_finish = xSemaphoreCreateBinary();
    if(frame_finish == NULL) {
        log_error("没有足够的 FreeRTOS 堆可用于成功创建[frame_finish]信号量\r\n");
        return;
    }

    while(1) {
        BaseType_t ret = xSemaphoreTake(frame_finish, pdMS_TO_TICKS(5));
        if(ret == pdTRUE) {
            usbd_video_send_frame(0);
        }

        usb_protocol_poll();
    }
}

void task_usb_frame_finish()
{
    if(frame_finish == NULL) return;

    xSemaphoreGive(frame_finish);
}

void usbd_ctrl_out_packet_received(uint8_t *buf, uint32_t len)
{
    usb_protocol_rx_isr(buf, len);
}
