#ifndef __STATUS_BAR_H_
#define __STATUS_BAR_H_

#include "lvgl.h"
#include "battery.h"

void status_bar_create();
void status_bar_updata_battery_ico(float battery_voltage,  battery_state_t battery_state);
void status_bar_updata_sd_card_ico(bool inserted);
void status_bar_refresh_text(void);


#endif