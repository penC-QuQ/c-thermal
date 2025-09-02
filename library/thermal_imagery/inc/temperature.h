#ifndef __TEMPERATURE_H__
#define __TEMPERATURE_H__

#include "stdint.h"

typedef struct 
{
    float max; //最高温度
    float min; //最低温度
    float center; //中心温度
} temp_t;


temp_t temperature_get(float *p_temp,  uint16_t num);

#endif