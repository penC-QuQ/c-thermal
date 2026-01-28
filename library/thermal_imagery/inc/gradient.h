#ifndef __RGB_GRADIENT_H_
#define __RGB_GRADIENT_H_

#include "colour.h"



typedef enum gradient_style_t {
    GRADIENT_STYLE_IRON = 0,
    GRADIENT_STYLE_RAINBOW,
    GRADIENT_STYLE_WHITE_HOT,
    GRADIENT_STYLE_BLACK_HOT
} gradient_style_t;



RGB888_t Gradient_Ramp_Pixel(uint16_t gray_16bit,  gradient_style_t style);
void Map_Gradient_Ramp(uint16_t *gray_16bit,  RGB888_t *rgb_24bit,  gradient_style_t style);



#endif