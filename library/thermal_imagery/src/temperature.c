/**
 * @author penC_QuQ
 * @date 2025.9.2
 */

#include "temperature.h"
#include "stdlib.h"
#include "scale.h"


/**
 * @brief 从温度数组中获取最小值、最大值和中心点温度值
 * @param p_temp 指向温度数据数组的指针
 * @param num    温度数据数组的元素个数
 * @return temp_t 包含最小值、最大值和中心点温度值的结构体
 */
temp_t temperature_get(float *p_temp,  uint16_t num)
{
    temp_t temp = {0.0f, 0.0f, 0.0f}; // 初始化返回值
    
    // 参数有效性检查
    if (p_temp == NULL || num == 0) {
        return temp;
    }
    
    // 初始化最大值和最小值
    temp.min = p_temp[0];
    temp.max = p_temp[0];
    
    // 一次遍历同时寻找最大值和最小值
    for(uint32_t i=1; i<num; i++){
        if(p_temp[i] < temp.min){
            temp.min = p_temp[i];
        } else if(p_temp[i] > temp.max){
            temp.max = p_temp[i];
        }
    }

    temp.center = p_temp[num/2];

    return temp;
}



temp_pos_t temperature_get_pos(uint16_t (*img_data)[320])
{
    temp_pos_t pos;
    uint8_t r;
    uint8_t r_max;
    uint8_t r_min;

    r_max = ((RGB565_t*)(&img_data[0][0]))->r;
    r_min = ((RGB565_t*)(&img_data[0][0]))->r;

    for(uint32_t y=0; y<240; y++)
    {
        for(uint32_t x=0; x<320; x++){
            r = ((RGB565_t*)(&img_data[y][x]))->r;
            if(r > r_max){
                r_max = r;
                pos.max_x = x;
                pos.max_y = y;
            }else if(r < r_min){
                r_min = r;
                pos.min_x = x;
                pos.min_y = y;
            }
        }
    }

    return pos;
}