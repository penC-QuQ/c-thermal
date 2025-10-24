#ifndef __SCALE_H_
#define __SCALE_H_

#include "stdint.h"



void Scale_BilinearInterpolation(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor);


#endif