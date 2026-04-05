#ifndef __CAROUSEL_H_
#define __CAROUSEL_H_

#include "lvgl.h"

lv_obj_t * carousel_creat(lv_obj_t* parent);
void carousel_next();
void carousel_last();

#endif