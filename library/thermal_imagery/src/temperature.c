/**
 * @author penC_QuQ
 * @date 2025.9.2
 */

#include "temperature.h"
#include "stdlib.h"
#include <stdbool.h>
#include <string.h>

__attribute__((unused)) static inline uint16_t get_hue(uint16_t pixel);

static inline bool is_finite_f32(float v) {
    uint32_t bits;
    memcpy(&bits, &v, sizeof(bits));
    return (bits & 0x7F800000U) != 0x7F800000U;
}

static temp_t temp_data;

/**
 * @brief 从温度数组中获取最小值、最大值和中心点温度值
 * @param p_temp 指向温度数据数组的指针
 * @param num    温度数据数组的元素个数
 * @return temp_t 包含最小值、最大值和中心点温度值的结构体
 */
temp_t temperature_get(float *p_temp,  uint16_t num)
{
    temp_t temp = {0.0f, 0.0f, 0.0f}; // 初始化返回值
    bool initialized = false;
    
    // 参数有效性检查
    if (p_temp == NULL || num == 0) {
        return temp;
    }
    
    // 一次遍历同时寻找有限浮点值的最大值和最小值，避免 NaN 污染结果
    for(uint32_t i=0; i<num; i++){
        float v = p_temp[i];
        if (!is_finite_f32(v)) continue;
        if (!initialized) {
            temp.min = v;
            temp.max = v;
            initialized = true;
        } else if(v < temp.min){
            temp.min = v;
        } else if(v > temp.max){
            temp.max = v;
        }
    }

    if (num > 367 && is_finite_f32(p_temp[367])) {
        temp.center = p_temp[367];
    } else {
        temp.center = temp.min;
    }
    
    // 更新全局变量
    temp_data = temp;

    return temp;
}


temp_t temperature_get_last_temp() {
    return temp_data;
}



temp_pos_t temperature_get_pos(uint16_t *img_16bit)
{
    temp_pos_t pos = {0};
    uint16_t pixel;
    uint16_t max_pixel;
    uint16_t min_pixel;

    if(img_16bit == NULL) return pos;

    max_pixel = img_16bit[0];
    min_pixel = img_16bit[0];

    for(uint32_t y=0; y<24; y++)
    {
        for(uint32_t x=0; x<32; x++){
            pixel = img_16bit[y*32+x];

            if(pixel > max_pixel) {
                max_pixel = pixel;
                pos.max_x = x * 10;
                pos.max_y = y * 10;
            }else if(pixel < min_pixel) {
                min_pixel = pixel;
                pos.min_x = x * 10;
                pos.min_y = y * 10;
            }
        }
    }

    return pos;
}