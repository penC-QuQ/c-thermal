#ifndef __TASK_SD_H_
#define __TASK_SD_H_

#include <stdbool.h>
#include <stdint.h>

void task_sd_premount(void);
void task_sd_request_format(void);
bool task_sd_is_mounted();
uint64_t task_sd_get_capacity(void);

#endif