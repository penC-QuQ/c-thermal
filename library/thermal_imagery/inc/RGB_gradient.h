#ifndef __RGB_GRADIENT_H_
#define __RGB_GRADIENT_H_

#include "colour.h"

typedef struct RGB_gradient_stop_t{
    float position;
    RGB888_t color;
} RGB_gradient_stop_t;


RGB888_t  RGB_gradient_get_color(RGB_gradient_stop_t *stops,  uint32_t stop_count,  float t);

#endif