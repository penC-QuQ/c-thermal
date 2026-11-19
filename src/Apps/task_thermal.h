#ifndef __TASK_THERMAL_H_
#define __TASK_THERMAL_H_

#include "stdint.h"
#include <stdbool.h>
#include "lvgl.h"

extern float mlx90640To[768];


void task_thermal_suspend();
void task_thermal_resume();
bool task_thermal_is_suspended(void);
uint8_t task_thermal_amplification_img_data_is_busy();
void task_thermal_draw_layer(lv_layer_t *layer, const lv_area_t *scr);
void task_thermal_commit_frame();



#endif