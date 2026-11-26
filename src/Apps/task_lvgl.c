#include "Apps.h"
#include "watchdog.h"
#include "task_sd.h"

/* 供页面定时器按「整个 LVGL 任务耗时」自适应周期：
   周期小于实际耗时时 lv_timer_handler 会一直返回 0，别的任务被饿死 */
volatile uint32_t g_lvgl_handler_start_ms;
volatile uint32_t g_lvgl_handler_ms;

void task_lvgl(){
    while(1){
        watchdog_task_alive(WDG_TASK_LVGL);
        uint32_t time_till_next;

        g_lvgl_handler_start_ms = lv_tick_get();
        time_till_next = lv_timer_handler();
        g_lvgl_handler_ms = lv_tick_elaps(g_lvgl_handler_start_ms);
        /* lv_timer_handler 返回 0 时必须至少让出 1 tick：否则本任务自旋，
           优先级更低的 usb/thermal/watchdog 任务永远得不到 CPU，会被看门狗判死复位 */
        /* 拍照存卡期间多让出几个 tick：SD 写卡靠 CPU 推进忙等，1 tick 会被本任务饿到秒级 */
        TickType_t yield_ticks = task_sd_photo_is_busy() ? 5U : 1U;
        vTaskDelay(time_till_next > 0U ? (TickType_t)time_till_next : yield_ticks);
    }
}
