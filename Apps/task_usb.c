#include "colour.h"
#include "main.h"
#include "task_usb.h"

void usbd_video_send_frame(uint8_t busid);

SemaphoreHandle_t frame_finish = NULL;


void task_usb()
{
    frame_finish = xSemaphoreCreateBinary();
    if(frame_finish == NULL) {
        log_error("没有足够的 FreeRTOS 堆可用于成功创建[frame_finish]信号量\r\n");
        return;
    }
    
    while(1) {
        xSemaphoreTake(frame_finish,  portMAX_DELAY);
        usbd_video_send_frame(0);
    }
}

void task_usb_frame_finish()
{
    if(frame_finish == NULL) return;

    xSemaphoreGive(frame_finish);
}