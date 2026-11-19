#ifndef __HISTOGRAM_UI_H__
#define __HISTOGRAM_UI_H__

#include "lvgl.h"
#include "histogram.h"
#include <stdbool.h>

void histogram_ui_create(lv_obj_t *parent);
void histogram_ui_destroy(void);
void histogram_ui_update(histogram_t *histogram);
bool histogram_ui_is_active(void);

#endif
