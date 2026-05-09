#ifndef __TASK_THERMAL_H_
#define __TASK_THERMAL_H_

#include "stdint.h"

extern uint16_t amplification_img_data[24*10][32*10];
extern float mlx90640To[768];


void task_thermal_suspend();
void task_thermal_resume();
uint8_t task_thermal_amplification_img_data_is_busy();



#endif