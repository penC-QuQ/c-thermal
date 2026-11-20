#ifndef __WATCHDOG_H_
#define __WATCHDOG_H_

#include <stdint.h>

typedef enum {
    WDG_TASK_USB = 0,
    WDG_TASK_INDEV,
    WDG_TASK_THERMAL,
    WDG_TASK_LVGL,
    WDG_TASK_COUNT
} wdg_task_t;

void watchdog_start(void);
void watchdog_feed(void);
void watchdog_task_alive(wdg_task_t task);
uint32_t watchdog_task_counter(wdg_task_t task);

#endif
