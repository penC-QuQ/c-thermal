#include "Apps.h"
#include "battery.h"
#include <stdbool.h>
#include "status_bar.h"
#include "settings.h"

static bool battery_charging_state_changed();

void task_battery_monitor(){
    Battery_Init();

    while(1){
        vTaskDelay(150);

        settings_poll();

        battery_state_t state = Battery_GetState();

        if (battery_charging_state_changed()) {
            if (state != BATTERY_STATE_CHARGING) {
                // log_info("设备停止充电\r\n");
                continue;
            }
            // log_info("设备开始充电\r\n");
            status_bar_updata_battery_ico(NULL,  BATTERY_STATE_CHARGING);
            continue;
        } 

        if (state != BATTERY_STATE_DISCHARGING) continue;

        status_bar_updata_battery_ico(Battery_GetV(),  BATTERY_STATE_DISCHARGING);
    }
}

static bool battery_charging_state_changed() {
    static battery_state_t state = BATTERY_STATE_DISCHARGING;
    battery_state_t new_state;

    new_state = Battery_GetState();
    if (new_state != state) {
        state = new_state;
        return true;
    } else {
        return false;
    }
}