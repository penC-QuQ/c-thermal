#ifndef __SCALE_H_
#define __SCALE_H_

#include "stdint.h"

typedef struct RGB888 {
	uint8_t data[3];
} RGB888_t;

typedef struct RGB565 {
	uint16_t b:5;
	uint16_t g:6;
	uint16_t r:5;
} RGB565_t;

void Scale_BilinearInterpolation(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor);


#endif