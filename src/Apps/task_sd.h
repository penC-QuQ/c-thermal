#ifndef __TASK_SD_H_
#define __TASK_SD_H_

#include <stdbool.h>
#include <stdint.h>
#include "colour.h"
#include "image.h"
#include "rtc.h"

void task_sd_premount(void);
void task_sd_request_format(void);
bool task_sd_is_mounted();
uint64_t task_sd_get_capacity(void);

bool task_sd_photo_enqueue(const RGB888_t *rgb, const int16_t *temps, const image_tail_t *tail, const rtc_time_t *capture_time);
bool task_sd_photo_is_busy(void);

#endif