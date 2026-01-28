#include "gradient.h"

typedef RGB888_t (*gradient_ramp_func_t)(uint16_t gray_16bit);

typedef struct RGB_gradient_stop_t{
    float position;
    RGB888_t color;
} RGB_gradient_stop_t;



static inline uint8_t lerp(uint8_t start,  uint8_t end,  float t);
static inline int32_t map(int32_t x, int32_t min_in, int32_t max_in, int32_t min_out, int32_t max_out);
static RGB888_t gradient_ramp_iron(uint16_t gray_16bit);
static RGB888_t gradient_ramp_white_hot(uint16_t gray_16bit);
static RGB888_t gradient_ramp_black_hot(uint16_t gray_16bit);
static RGB888_t gradient_ramp_rainbow(uint16_t gray_16bit);



gradient_ramp_func_t gradient_ramp_func_look_up_table[] = {
    [GRADIENT_STYLE_IRON] = gradient_ramp_iron,
    [GRADIENT_STYLE_RAINBOW] = gradient_ramp_rainbow,
    [GRADIENT_STYLE_WHITE_HOT] = gradient_ramp_white_hot,
    [GRADIENT_STYLE_BLACK_HOT] = gradient_ramp_black_hot,
};



RGB888_t Gradient_Ramp_Pixel(uint16_t gray_16bit,  gradient_style_t style) {
    return gradient_ramp_func_look_up_table[style](gray_16bit);
}





/**
 * @brief …´≤ ”≥…‰
 * 
 * @param gray_16bit  ‰»Î
 * @param rgb_24bit  ‰≥ˆ
 */
void Map_Gradient_Ramp(uint16_t *gray_16bit,  RGB888_t *rgb_24bit,  gradient_style_t style) {
    for(uint32_t i = 0;    i<768;    i++){
        *rgb_24bit = Gradient_Ramp_Pixel(*gray_16bit,  style);
        rgb_24bit++;
        gray_16bit++;
    }
}




static inline uint8_t lerp(uint8_t start,  uint8_t end,  float t) {
    return (uint8_t)(start + (end - start) * t);
}




static inline int32_t map(int32_t x, int32_t min_in, int32_t max_in, int32_t min_out, int32_t max_out)
{
    
    if(max_in >= min_in && x >= max_in) return max_out;
    if(max_in >= min_in && x <= min_in) return min_out;

    if(max_in <= min_in && x <= max_in) return max_out;
    if(max_in <= min_in && x >= min_in) return min_out;

    int32_t delta_in = max_in - min_in;
    int32_t delta_out = max_out - min_out;

    return ((x - min_in) * delta_out) / delta_in + min_out;
}






static RGB888_t  RGB_gradient_get_color(const RGB_gradient_stop_t *stops,  uint32_t stop_count,  float t) {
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










static RGB888_t gradient_ramp_iron(uint16_t gray_16bit) {
    RGB888_t rgb_24bit = {0};

    float h,l,s;
    
    int32_t t = map(gray_16bit,  0,  1<<16,  240<<4,  420<<4);
    h = t / (float)(1<<4);
    l = map(gray_16bit,  0,  1<<16,  0*(1<<16),  1*(1<<16)) / (float)(1<<16);
    s = 1;

    HLS2RGB(&(rgb_24bit.r),	&(rgb_24bit.g),	&(rgb_24bit.b),	h,	l,	s);

    return rgb_24bit;
}



static RGB888_t gradient_ramp_rainbow(uint16_t gray_16bit) {
    RGB888_t rgb_24bit = {0};

    float h,l,s;
    
    int32_t t = map(gray_16bit,  0,  1<<16,  240<<4,  -120*(1<<4));
    h = t / (float)(1<<4);
    l = map(gray_16bit,  0,  1<<16,  0*(1<<16),  1*(1<<16)) / (float)(1<<16);
    s = 1;

    HLS2RGB(&(rgb_24bit.r),	&(rgb_24bit.g),	&(rgb_24bit.b),	h,	l,	s);

    return rgb_24bit;
}




static RGB888_t gradient_ramp_white_hot(uint16_t gray_16bit) {
    static const RGB_gradient_stop_t stops[] = {
        {0.0,(RGB888_t){.r=0,.g=0,.b=0}},
        {1.0,(RGB888_t){.r=255,.g=255,.b=255}},
    };

    RGB888_t rgb_24bit;

    rgb_24bit = RGB_gradient_get_color(stops,  sizeof(stops)/sizeof(RGB_gradient_stop_t), (gray_16bit)/(float)(1<<16));

    return rgb_24bit;
}



static RGB888_t gradient_ramp_black_hot(uint16_t gray_16bit) {
    static const RGB_gradient_stop_t stops[] = {
        {0.0,(RGB888_t){.r=255,.g=255,.b=255}},
        {1.0,(RGB888_t){.r=0,.g=0,.b=0}},
    };

    RGB888_t rgb_24bit;

    rgb_24bit = RGB_gradient_get_color(stops,  sizeof(stops)/sizeof(RGB_gradient_stop_t), (gray_16bit)/(float)(1<<16));

    return rgb_24bit;
}