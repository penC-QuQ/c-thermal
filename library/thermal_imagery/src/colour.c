#include "colour.h"

uint32_t gradient_ramp[256] = {0};

float HLS2RGBvalue(float n1,float n2, float hue);


void HLS2RGB( uint8_t *r, uint8_t *g, uint8_t *b, float h, float l, float s)
{
    float cmax,cmin;
 
    if(l <= 0.5)
        cmax = l*(1+s);
    else
        cmax = l*(1-s)+s;
    cmin = 2*l-cmax;
 
    if(s == 0){
        *r = *g = *b = l*255;
    }else{
        *r = HLS2RGBvalue(cmin,cmax,h+120)*255;
        *g = HLS2RGBvalue(cmin,cmax,h)*255;
        *b = HLS2RGBvalue(cmin,cmax,h-120)*255;
    }
}
 
float HLS2RGBvalue(float n1,float n2, float hue)
{
    if(hue > 360)
        hue -= 360;
    else if(hue < 0)
        hue += 360;
    if(hue < 60)
        return n1+(n2-n1)*hue/60;
    else if(hue < 180)
        return n2;
    else if(hue < 240)
        return n1+(n2-n1)*(240-hue)/60;
    else
        return n1;
}



void Map_Gradient_Ramp(uint16_t *gray_8bit,uint8_t *rgb_24bit){
    for(uint32_t i = 0;    i<768;    i++){
        HLS2RGB(rgb_24bit+2,	rgb_24bit +1,	rgb_24bit,	((float)((240<<16)-(*gray_8bit)*(240))/(1<<16)),	((float)( (uint32_t)(0.1*(1<<16)) + ( ( (*gray_8bit) * (uint32_t)((0.5-0.1)*(1<<16)) )>>16))/(1<<16)),	1);
        rgb_24bit += 3;
        gray_8bit++;
    }
}