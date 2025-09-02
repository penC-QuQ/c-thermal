/**
 * @author penC_QuQ
 * @date 2025.9.2
 */

#include "temperature.h"
#include "stdlib.h"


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