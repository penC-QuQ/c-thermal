#ifndef __THERMAL_PAGE_H_
#define __THERMAL_PAGE_H_

#include "lvgl.h"
#include "temperature_scale.h"

void create_task_thermal_UI();
void updata_task_thermal_UI(temp_pos_t temp_pos,  temp_t temp);

lv_obj_t* get_thermal_layer();
lv_group_t* get_thermal_layer_group();



#endif