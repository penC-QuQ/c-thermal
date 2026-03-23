#ifndef __BATTERY_H__
#define __BATTERY_H__

#include "at32f435_437.h"

/******** 宏定义 ********/
#define INTERNAL_REFERENCE_VOLTAGE 1.186 //内部参考电压


typedef enum {
    BATTERY_STATE_CHARGING = 0,   //充电中
    BATTERY_STATE_DISCHARGING,    //放电中
}battery_state_t;

typedef struct {
    battery_state_t state;    //电池状态
    float V;  //电池电压
}battery_t;

void Battery_Init();
float Battery_GetV();
battery_state_t Battery_GetState();

#endif