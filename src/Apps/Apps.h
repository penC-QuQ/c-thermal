#ifndef _APPS_H_
#define _APPS_H_

#include "main.h"
#include "task_indev.h"

void task_print_sys_status();
void task_lvgl();
void task_thermal();
void task_indev();
void task_battery_monitor();
void task_usb();
void task_sd();
void task_watchdog();

#endif