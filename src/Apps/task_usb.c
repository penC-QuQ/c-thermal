#include "colour.h"
#include "main.h"
#include "task_usb.h"
#include "usbd_core.h"
#include "usbd_msc.h"
#include "usb_protocol.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "log.h"

SemaphoreHandle_t frame_finish = NULL;

/* 连续消耗掉多少个自旋预算还没把 MSC 搬完（见 MSC_SPIN_BUDGETS） */
static uint32_t msc_spin_budgets = 0;

/* MSC 一次连续搬运最多轮询多少次再让出 CPU。
   这里**不能**逐次 taskYIELD：task_thermal/task_battery_monitor 和 task_usb 同为
   优先级 2，一 yield 就把一整个 1 ms 时间片交给它们了，效果和原来等 1 tick 一样差
   （实测每 512 B 仍要 1.37 ms）。改成纯忙轮询 + 每 MSC_SPIN_LIMIT 次让出一次。 */
#define MSC_SPIN_LIMIT 20000
/* 连续这么多个自旋预算都还没搬完（约几秒），就认为主机侧卡住了，改成 1 tick 让一次，
   避免把 task_sd(优先级 1) 永久饿死。 */
#define MSC_SPIN_BUDGETS 200

void task_usb()
{
    frame_finish = xSemaphoreCreateBinary();
    if(frame_finish == NULL) {
        log_error("没有足够的 FreeRTOS 堆可用于成功创建[frame_finish]信号量\r\n");
    }

    while(1) {
        /* MSC 有数据要搬时纯忙轮询，不再每轮等 1 tick：
           原来每轮循环开头都要 xSemaphoreTake(frame_finish, 1 tick)，而 frame_finish
           只有 task_thermal 完成一帧才给一次（约 8.7 Hz），所以每一笔 512 B 的
           USB 搬运都会白等整整 1 ms —— 512 B/1.37 ms 里有一大半是这个空转。
           内层不带 taskYIELD，理由见 MSC_SPIN_LIMIT 的注释。 */
        for(uint32_t spin = 0; spin < MSC_SPIN_LIMIT; spin++) {
            usbd_msc_polling(0);
            usb_protocol_poll();
            if(usbd_msc_is_busy(0) == false) {
                msc_spin_budgets = 0;
                break;
            }
        }

        if(usbd_msc_is_busy(0)) {
            if(++msc_spin_budgets < MSC_SPIN_BUDGETS) {
                /* 还没搬完：让出一次 CPU，但只让 1 个时间片，回来接着忙轮询 */
                taskYIELD();
            } else {
                /* 已经连续几秒搬不完，当成主机侧卡住：退回 1 tick 节奏，别饿死低优先级任务 */
                msc_spin_budgets = 0;
                vTaskDelay(pdMS_TO_TICKS(1));
            }
            continue;
        }

        if(frame_finish != NULL) {
            BaseType_t ret = xSemaphoreTake(frame_finish, pdMS_TO_TICKS(1));
            if(ret == pdTRUE) {
                usbd_video_send_frame(0);
            }
        } else {
            vTaskDelay(pdMS_TO_TICKS(1));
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
