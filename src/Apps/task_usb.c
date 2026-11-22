#include "colour.h"
#include "main.h"
#include "task_usb.h"
#include "status_bar.h"
#include "usbd_core.h"
#include "usbd_msc.h"
#include "usb_protocol.h"
#include "usb_serial.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "log.h"
#include "watchdog.h"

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

/* 主机使用状态去抖时长：打开/关闭串口、SDK 上下线都会让状态跳变，稳定这么久才更新状态栏 */
#define USB_HOST_DEBOUNCE_MS 50

/* 上位机是否正在使用设备（状态栏 USB 图标用） */
static volatile bool usb_host_active = false;

bool task_usb_is_active(void)
{
    return usb_host_active;
}

/* 判定状态栏 USB 图标的显示条件：虚拟串口被主机打开，或 SDK 会话在线。
   前置条件仍是"设备已被主机配置（SET_CONFIGURATION 之后）且总线未挂起"：
   拔线时 DWC2 不会上报 disconnect —— CherryUSB 的 AT32 端口关掉了 VBUS 传感，
   GOTGINT.SEDET 分支是空的；实际是总线静止约 3 ms 后触发 USB 挂起中断、
   把 is_suspend 置位，所以用"已配置且未挂起"来识别主机是否在线。 */
static void task_usb_sample_host_state(void)
{
    static bool candidate = false;
    static bool candidate_valid = false;
    static TickType_t candidate_since = 0;

    bool connected = usb_device_is_configured(0) && !usb_device_is_suspend(0);
    bool active = connected && (usb_serial_is_opened() || usb_protocol_sdk_connected());
    TickType_t now;

    if (active == usb_host_active) {
        candidate_valid = false;
        return;
    }

    now = xTaskGetTickCount();
    if (!candidate_valid || candidate != active) {
        candidate = active;
        candidate_since = now;
        candidate_valid = true;
        return;
    }
    if ((now - candidate_since) < pdMS_TO_TICKS(USB_HOST_DEBOUNCE_MS)) return;

    candidate_valid = false;
    usb_host_active = active;
    if (active) {
        log_info("USB 上位机已连接（串口=%d SDK=%d）\r\n",
                 (int)usb_serial_is_opened(), (int)usb_protocol_sdk_connected());
    } else {
        log_info("USB 上位机已断开\r\n");
    }
    status_bar_updata_usb_ico(active);
}

void task_usb()
{
    frame_finish = xSemaphoreCreateBinary();
    if(frame_finish == NULL) {
        log_error("没有足够的 FreeRTOS 堆可用于成功创建[frame_finish]信号量\r\n");
    }

    while(1) {
        watchdog_task_alive(WDG_TASK_USB);
        task_usb_sample_host_state();
        usb_serial_poll();

        /* MSC 有数据要搬时纯忙轮询，不再每轮等 1 tick：
           原来每轮循环开头都要 xSemaphoreTake(frame_finish, 1 tick)，而 frame_finish
           只有 task_thermal 完成一帧才给一次（约 8.7 Hz），所以每一笔 512 B 的
           USB 搬运都会白等整整 1 ms —— 512 B/1.37 ms 里有一大半是这个空转。
           内层不带 taskYIELD，理由见 MSC_SPIN_LIMIT 的注释。 */
        for(uint32_t spin = 0; spin < MSC_SPIN_LIMIT; spin++) {
            if((spin & 0xFFU) == 0U) {
                watchdog_task_alive(WDG_TASK_USB);
            }
            usbd_msc_polling(0);
            usb_protocol_poll();
            usb_serial_poll();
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
        usb_serial_poll();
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
