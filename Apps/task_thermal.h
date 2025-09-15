#ifndef __TASK_THERMAL_H_
#define __TASK_THERMAL_H_

#include "stdint.h"

extern uint16_t amplification_img_data[24*10][32*10];


void task_thermal_suspend();
void task_thermal_resume();



#endif