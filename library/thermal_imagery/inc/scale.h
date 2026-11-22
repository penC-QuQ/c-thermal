#ifndef __SCALE_H_
#define __SCALE_H_

#include "stdint.h"

typedef enum {
    SCALE_ALGORITHM_NEAREST_NEIGHBOR = 0,  // 最近邻插值
    SCALE_ALGORITHM_BILINEAR_FAST,         // 双线性插值(增量坐标加速)
} scale_algorithm_t;


void Scale_Image(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor, scale_algorithm_t algorithm);


#endif