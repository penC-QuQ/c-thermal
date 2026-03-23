#ifndef __MAIN_H_
#define __MAIN_H_

#include "at32f435_437_board.h"
#include "at32f435_437_clock.h"
#include "power.h"
#include "log.h"
#include "settings.h"
#include "xmc_lcd.h"
#include "encoder.h"
#include "i2c_application.h"
#include "soft_i2c.h"
#include "at32_sdio.h"
#include "usbd.h"
#include "rtc.h"

#include "FreeRTOS.h"
#include "task.h"

#include "lvgl.h"
#include "lv_port_disp.h"

#include "ff.h"

#include "Apps.h"

extern lv_event_code_t LV_EVENT_POWER_KEY_CLICKED;

#endif 