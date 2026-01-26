#ifndef __COLOUR_H_
#define __COLOUR_H_

#include "stdint.h"

typedef struct RGB888 {
	uint8_t b;
    uint8_t g;
    uint8_t r;
} RGB888_t;

typedef struct RGB565 {
	uint16_t b:5;
	uint16_t g:6;
	uint16_t r:5;
} RGB565_t;

typedef struct {
    uint8_t Y0;
    uint8_t U0;
    uint8_t Y1;
    uint8_t V0;
} YUYV_t;

void HLS2RGB( uint8_t *r, uint8_t *g, uint8_t *b, float h, float l, float s);
YUYV_t RGB_To_YUYV(RGB888_t pixel1,  RGB888_t pixel2);
YUYV_t RGB_To_YUYV_Q(RGB888_t pixel1,  RGB888_t pixel2);
RGB565_t RGB888_To_RGB565(RGB888_t pixel);
unsigned long BGR_To_RGB(RGB888_t BGR);

void HLS_Gradient_Ramp(uint16_t *gray_16bit,RGB888_t *rgb_24bit);

void Map_Gradient_Ramp(uint16_t *gray_16bit,RGB888_t *rgb_24bit);
#endif