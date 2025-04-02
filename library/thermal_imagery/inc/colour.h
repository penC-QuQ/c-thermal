#ifndef __COLOUR_H_
#define __COLOUR_H_

#include "stdint.h"

void HLS2RGB( uint8_t *r, uint8_t *g, uint8_t *b, float h, float l, float s);
void Map_Gradient_Ramp(uint16_t *gray_8bit,uint8_t *rgb_24bit);
#endif