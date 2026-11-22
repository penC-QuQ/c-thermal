#ifndef __TEMPERATURE_SCALE_H__
#define __TEMPERATURE_SCALE_H__

#include "lvgl.h"
#include "temperature.h"

void temperature_scale_create(lv_obj_t *parent);
void temperature_scale_update(temp_t temp);
bool temperature_scale_handle_key(lv_key_t key);
void temperature_scale_set_expanded(bool expanded);
bool temperature_scale_is_expanded(void);

#endif
