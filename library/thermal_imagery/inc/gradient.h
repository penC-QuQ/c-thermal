#ifndef __RGB_GRADIENT_H_
#define __RGB_GRADIENT_H_

#include "colour.h"

typedef struct RGB_gradient_stop_t{
    float position;
    RGB888_t color;
} RGB_gradient_stop_t;


void HLS_Gradient_Ramp(uint16_t *gray_16bit,  RGB888_t *rgb_24bit);
void Map_Gradient_Ramp(uint16_t *gray_16bit,RGB888_t *rgb_24bit);



#endif