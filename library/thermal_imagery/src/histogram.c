#include "histogram.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

struct min_max {
    float max_val;
    float min_val;
};

// 使用位模式判断有限浮点数，避免开启快速浮点优化时 isfinite() 及 NaN 比较被优化失效
static inline bool is_finite_f32(float v) {
    uint32_t bits;
    memcpy(&bits, &v, sizeof(bits));
    return (bits & 0x7F800000U) != 0x7F800000U;
}

inline static struct min_max find_max_min(const float *values,  uint16_t num) {
    struct min_max result = {0};
    bool initialized = false;

    if(num == 0 || values == NULL) return result;

    for(uint16_t i=0; i<num; i++) {
        float v = values[i];
        if (!is_finite_f32(v)) continue;
        if (!initialized) {
            result.max_val = v;
            result.min_val = v;
            initialized = true;
        } else {
            if(v > result.max_val) result.max_val = v;
            if(v < result.min_val) result.min_val = v;
        }
    }

    return result;
}


/**
 * @brief 用 Q16 缩放因子把 Q.8 温度值映射到 bin 下标，避免逐像素 64 位除法
 *
 * @param range_in 温度量程(Q.8)，调用方保证 > 0
 * @param scale_q16 (bin_max<<16)/range_in
 */
inline static int32_t map_bin(int32_t x, int32_t in_min, int32_t range_in, int32_t scale_q16, int32_t bin_max) {
    int32_t delta = x - in_min;
    int32_t pos;

    if (delta <= 0) return 0;
    if (delta >= range_in) return bin_max;

    //delta < range_in 且 scale_q16 = (bin_max<<16)/range_in，乘积恒小于 bin_max<<16
    pos = (int32_t)((delta * scale_q16 + (1 << 15)) >> 16);
    if (pos < 0) pos = 0;
    else if (pos > bin_max) pos = bin_max;

    return pos;
}



/**
 * @brief 计算直方图
 * 
 * @param histogram 直方图输出
 * @param p_temp    温度数组
 * @param num       温度数组的数量
 */
void histogram_compute_range(histogram_t *histogram, float *p_temp, uint16_t num, float min, float max) {
    int32_t in_max, in_min; //Q.8
    int32_t range_in;
    int32_t scale_q16;
    int32_t bin_max;
    int32_t pos;
    int32_t values_q; //Q.8

    if (histogram == NULL || p_temp == NULL || num == 0) return;

    in_max = (int32_t)(max * (1<<8));
    in_min = (int32_t)(min * (1<<8));
    range_in = in_max - in_min;
    bin_max = (int32_t)(sizeof(histogram->bins)/sizeof(histogram->bins[0])) - 1;

    //量程为 0 或非法时全部并入首 bin，避免除零
    if (range_in <= 0) {
        scale_q16 = 0;
        range_in = 1;
    } else {
        scale_q16 = (int32_t)((bin_max << 16) / range_in);
        if (scale_q16 < 0) scale_q16 = 0;
    }

    for(uint16_t i=0; i<num; i++) {
        float temp_val = p_temp[i];
        if (!is_finite_f32(temp_val)) continue;
        values_q = (int32_t)(temp_val * (1<<8));
        pos = map_bin(values_q, in_min, range_in, scale_q16, bin_max);
        histogram->bins[pos]++;
    }
}


void histogram_compute(histogram_t *histogram, float *p_temp,  uint16_t num) {
    struct min_max result;

    if (histogram == NULL || p_temp == NULL || num == 0) return;

    result = find_max_min(p_temp, num);
    histogram_compute_range(histogram, p_temp, num, result.min_val, result.max_val);
}