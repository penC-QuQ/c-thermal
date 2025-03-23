#include "Apps.h"

void task_lvgl(){
    while(1){
        lv_task_handler();
        //vTaskDelay(5);
    }
}

