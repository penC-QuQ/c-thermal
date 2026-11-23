#ifndef __SCALE_H_
#define __SCALE_H_

#include "stdint.h"
#include "colour.h"

typedef enum {
    SCALE_ALGORITHM_NEAREST_NEIGHBOR = 0,  // 最近邻插值
    SCALE_ALGORITHM_BILINEAR_FAST,         // 双线性插值(增量坐标加速)
} scale_algorithm_t;

typedef struct {
    int32_t x1, y1, x2, y2;
} scale_area_t;

typedef struct {
    const uint16_t *src;
    int32_t src_w, src_h;
    const RGB565_t *palette;
    uint16_t *dst;
    int32_t dst_stride;
    int32_t dst_w, dst_h;
    scale_area_t clip;
} scale_gray_cfg_t;

void Scale_Gray16_To_RGB565(const scale_gray_cfg_t *cfg, scale_algorithm_t algorithm);
void Scale_Gray16_Reset(void);

#endif
