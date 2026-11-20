#include "Apps.h"
#include "watchdog.h"

void task_lvgl(){
    while(1){
        watchdog_task_alive(WDG_TASK_LVGL);
        uint32_t time_till_next = lv_timer_handler();
        vTaskDelay(time_till_next);
    }
}

