#ifndef __TASK_THERMAL_H_
#define __TASK_THERMAL_H_

#include "stdint.h"
#include <stdbool.h>
#include "lvgl.h"
#include "colour.h"

extern float mlx90640To[768];

#define THERMAL_SNAPSHOT_FLAG_STALE 0x01
#define THERMAL_SNAPSHOT_FLAG_XFLIP 0x02

typedef struct
{
    uint32_t seq;
    int16_t ta_raw;
    int16_t ta_used;
    int16_t tmin;
    int16_t tmax;
    int16_t tcenter;
    uint8_t flags;
    int16_t scale_min;
    int16_t scale_max;
} thermal_snapshot_t;


void task_thermal_suspend();
void task_thermal_resume();
bool task_thermal_is_suspended(void);
uint8_t task_thermal_amplification_img_data_is_busy();
bool task_thermal_snapshot_read(thermal_snapshot_t *info, int16_t *dst, RGB888_t *rgb_dst, uint16_t count);
void task_thermal_draw_layer(lv_layer_t *layer, const lv_area_t *scr);
void task_thermal_commit_frame();



#endif