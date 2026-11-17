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


inline static int32_t map_int32(int32_t x, int32_t in_min, int32_t in_max, int32_t out_min, int32_t out_max) {
    int64_t range_in  = (int64_t)in_max  - in_min;
    int64_t range_out = (int64_t)out_max - out_min;

    if (range_in == 0) return out_min;

    int64_t tmp = (int64_t)(x - in_min) * range_out;

    if (tmp >= 0)
        return (int32_t)(out_min + (tmp + range_in / 2) / range_in);
    else
        return (int32_t)(out_min + (tmp - range_in / 2) / range_in);
}



/**
 * @brief 计算直方图
 * 
 * @param histogram 直方图输出
 * @param p_temp    温度数组
 * @param num       温度数组的数量
 */
void histogram_compute(histogram_t *histogram, float *p_temp,  uint16_t num) {
    struct min_max result;
    int32_t in_max, in_min; //Q.8
    int32_t bin_max;
    int32_t pos;
    int32_t values_q; //Q.8

    if (histogram == NULL || p_temp == NULL || num == 0) return;

    result = find_max_min(p_temp, num);

    in_max = (int32_t)(result.max_val * (1<<8));
    in_min = (int32_t)(result.min_val * (1<<8));
    bin_max = (int32_t)(sizeof(histogram->bins)/sizeof(histogram->bins[0])) - 1;

    for(uint16_t i=0; i<num; i++) {
        float temp_val = p_temp[i];
        if (!is_finite_f32(temp_val)) continue;
        values_q = (int32_t)(temp_val * (1<<8));
        pos = map_int32(values_q, in_min, in_max, 0, bin_max);
        if (pos < 0) pos = 0;
        else if (pos > bin_max) pos = bin_max;
        histogram->bins[pos]++;
    }
}