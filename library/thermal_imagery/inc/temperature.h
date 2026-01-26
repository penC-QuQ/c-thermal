#ifndef __TEMPERATURE_H__
#define __TEMPERATURE_H__

#include "stdint.h"
#include "scale.h"

typedef struct 
{
    float max; //最高温度
    float min; //最低温度
    float center; //中心温度
} temp_t;



typedef struct 
{
    int32_t max_x;
    int32_t max_y;
    int32_t min_x;
    int32_t min_y;
} temp_pos_t;



temp_t temperature_get(float *p_temp,  uint16_t num);
temp_t temperature_get_last_temp();
temp_pos_t temperature_get_pos(uint16_t img_data[][320]);


#endif