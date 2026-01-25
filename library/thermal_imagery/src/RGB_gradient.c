#include "RGB_gradient.h"


static inline uint8_t lerp(uint8_t start,  uint8_t end,  float t);


RGB888_t  RGB_gradient_get_color(RGB_gradient_stop_t *stops,  uint32_t stop_count,  float t) {
    RGB888_t RGB = {0};

    if(stop_count == 0) return (RGB888_t){0,0,0};

    if(t <= stops[0].position) return stops[0].color;

    if(t >= stops[stop_count-1].position) return stops[stop_count-1].color;

    for(uint32_t i=0;  i<stop_count-1;  i++) {
        RGB_gradient_stop_t current_stop = stops[i];
        RGB_gradient_stop_t next_stop = stops[i+1];

        if( !(t >= current_stop.position && t <= next_stop.position) ) continue;

        float local_t = (t - current_stop.position) / (next_stop.position - current_stop.position);
        RGB.r = lerp(current_stop.color.r,  next_stop.color.r,  local_t);
        RGB.g = lerp(current_stop.color.g,  next_stop.color.g,  local_t);
        RGB.b = lerp(current_stop.color.b,  next_stop.color.b,  local_t);
        return RGB;
    }

    return (RGB888_t){0,0,0};
}

static inline uint8_t lerp(uint8_t start,  uint8_t end,  float t) {
    return (uint8_t)(start + (end - start) * t);
}