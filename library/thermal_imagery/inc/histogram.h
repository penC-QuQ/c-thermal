#ifndef __HISTOGRAM_H_
#define __HISTOGRAM_H_

#include <stdint.h>

typedef struct {
    uint16_t bins[128];
} histogram_t;


void histogram_compute(histogram_t *histogram, float *p_temp,  uint16_t num);

#endif