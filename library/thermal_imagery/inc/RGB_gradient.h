#ifndef __RGB_GRADIENT_H_
#define __RGB_GRADIENT_H_

#include "colour.h"

typedef struct RGB_gradient_color_t{
    RGB888_t color;
    uint32_t postion;
} RGB_gradient_color_t;

typedef struct {
    RGB_gradient_color_t color;
} RGB_gradient_t;



#endif