#include "Apps.h"
#include "battery.h"

void task_battery_monitor(){
    Battery_Init();

    while(1){
        //printf("电压：%0.2f\r\n", Battery_GetV());
        //printf("充电状态：[%d]\r\n",  Battery_GetState());
        vTaskDelay(1000);
    }
}