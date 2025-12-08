#ifndef __UI_H_
#define __UI_H_

#include "temperature.h"
#include "colour.h"

void create_task_thermal_UI();
void updata_task_thermal_UI(temp_pos_t temp_pos,  temp_t temp);
void show_photo_result_window(RGB888_t* picture_data,  char state);
void show_format_SDcard_dialog();

#endif