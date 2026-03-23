#ifndef __BEZIER3_H_
#define __BEZIER3_H_

#include <stdint.h>
#include "lvgl.h"

struct bezier
{
    int32_t x1;
    int32_t y1;
    int32_t x2;
    int32_t y2;
};

struct bezier* anim_path_bezier3_create(lv_anim_t *a,  int32_t x1, int32_t y1, int32_t x2, int32_t y2);
int32_t anim_path_bezier3_cb(const lv_anim_t * a);

#endif