#include "histogram.h"
#include <stdint.h>
#include <stddef.h>
#include <math.h>

static struct min_max {
    float max_val;
    float min_val;
};

inline static struct min_max find_max_min(const float *values,  uint16_t num) {
    struct min_max result = {0};

    if(num == 0 || values == NULL) return result;

    result.max_val = values[0];
    result.min_val = values[0];

    for(uint16_t i=1; i<num; i++) {
        if(values[i] > result.max_val) result.max_val = values[i];
        if(values[i] < result.min_val) result.min_val = values[i];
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
    uint8_t pos;
    int32_t values_q; //Q.8

    result = find_max_min(p_temp, num);

    in_max = result.max_val * (1<<8);
    in_min = result.min_val * (1<<8);

    for(uint16_t i=0; i<num; i++) {
        values_q = p_temp[i] * (1<<8);
        pos = map_int32(values_q, in_min, in_max, 0, sizeof(histogram->bins)/sizeof(histogram->bins[0]) - 1);
        histogram->bins[pos]++;
    }
}