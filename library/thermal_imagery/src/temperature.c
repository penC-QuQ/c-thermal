/**
 * @author penC_QuQ
 * @date 2025.9.2
 */

#include "temperature.h"
#include "stdlib.h"

static inline uint16_t get_hue(uint16_t pixel);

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

    temp.center = p_temp[367];
    
    // 更新全局变量
    temp_data = temp;

    return temp;
}


temp_t temperature_get_last_temp() {
    return temp_data;
}



temp_pos_t temperature_get_pos(uint16_t img_data[][320])
{
    temp_pos_t pos;
    uint16_t h;
    uint16_t h_max;
    uint16_t h_min;


    h_max = get_hue(img_data[0][0]);
    h_min = get_hue(img_data[0][0]);


    for(uint32_t y=0; y<240; y++)
    {
        for(uint32_t x=0; x<320; x++){
            h = get_hue(img_data[y][x]);
            if(h > h_max){
                h_max = h;
                pos.min_x = x;
                pos.min_y = y;
            }else if(h < h_min){
                h_min = h;
                pos.max_x = x;
                pos.max_y = y;
            }
        }
    }

    return pos;
}



// 预计算RGB565到8位RGB的转换表
static const uint8_t R8_table[32] = {
    0, 8, 16, 24, 33, 41, 49, 57,
    66, 74, 82, 90, 99, 107, 115, 123,
    132, 140, 148, 156, 165, 173, 181, 189,
    198, 206, 214, 222, 231, 239, 247, 255
};

static const uint8_t G6_table[64] = {
    0, 4, 8, 12, 16, 20, 24, 28,
    32, 36, 40, 44, 48, 52, 56, 60,
    65, 69, 73, 77, 81, 85, 89, 93,
    97, 101, 105, 109, 113, 117, 121, 125,
    130, 134, 138, 142, 146, 150, 154, 158,
    162, 166, 170, 174, 178, 182, 186, 190,
    195, 199, 203, 207, 211, 215, 219, 223,
    227, 231, 235, 239, 244, 248, 252, 255
};

static const uint8_t B5_table[32] = {
    0, 8, 16, 24, 33, 41, 49, 57,
    66, 74, 82, 90, 99, 107, 115, 123,
    132, 140, 148, 156, 165, 173, 181, 189,
    198, 206, 214, 222, 231, 239, 247, 255
};

static inline uint16_t get_hue(uint16_t pixel) {
    // 提取RGB565分量
    uint8_t R5 = (pixel >> 11) & 0x1F;
    uint8_t G6 = (pixel >> 5) & 0x3F;
    uint8_t B5 = pixel & 0x1F;

    // 通过查表快速转换为8位RGB
    uint8_t R8 = R8_table[R5];
    uint8_t G8 = G6_table[G6];
    uint8_t B8 = B5_table[B5];

    // 计算最大值和最小值（使用条件移动指令避免分支）
    uint8_t max = (R8 > G8) ? ((R8 > B8) ? R8 : B8) : ((G8 > B8) ? G8 : B8);
    uint8_t min = (R8 < G8) ? ((R8 < B8) ? R8 : B8) : ((G8 < B8) ? G8 : B8);

    uint8_t delta = max - min;
    if (delta == 0) return 0; // 灰色直接返回0

    // 确定主导通道并计算差值
    int index = (max == R8) ? 0 : (max == G8 ? 1 : 2);
    int diff = (index == 0) ? (G8 - B8) : (index == 1 ? (B8 - R8) : (R8 - G8));

    // 计算色相值（整数运算）
    int hue = (diff * 60) / delta + index * 120;

    // 归一化到[0, 359]范围
    hue %= 360;
    if (hue < 0) hue += 360;
    return (uint16_t)hue;
}