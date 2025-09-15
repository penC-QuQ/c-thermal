#include "Apps.h"

void task_lvgl(){
    while(1){
        uint32_t time_till_next = lv_timer_handler();
        vTaskDelay(time_till_next);
    }
}

