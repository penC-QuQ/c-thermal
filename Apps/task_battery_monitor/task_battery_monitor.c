#include "Apps.h"
#include "battery.h"

void task_battery_monitor(){
    Battery_Init();

    while(1){
        printf("电压：%0.2f\r\n", Battery_GetV());
        vTaskDelay(1000);
    }
}