#include "Apps.h"
#include "watchdog.h"
#include "boot_flag.h"
#include "log.h"

#define WATCHDOG_PERIOD_MS        1000u
#define WATCHDOG_STARTUP_GRACE_MS 10000u
#define WATCHDOG_APP_OK_DELAY_MS  5000u

static const TickType_t watchdog_timeout[WDG_TASK_COUNT] = {
    [WDG_TASK_USB] = pdMS_TO_TICKS(5000),
    [WDG_TASK_INDEV] = pdMS_TO_TICKS(5000),
    [WDG_TASK_THERMAL] = pdMS_TO_TICKS(10000),
    [WDG_TASK_LVGL] = pdMS_TO_TICKS(15000),
};

void task_watchdog() {
    TickType_t start_tick = xTaskGetTickCount();
    TickType_t last_change[WDG_TASK_COUNT];
    uint32_t last_counter[WDG_TASK_COUNT];
    bool heartbeat_seen[WDG_TASK_COUNT];
    bool grace_done = false;
    bool app_ok_marked = false;

    for (uint32_t i = 0; i < (uint32_t)WDG_TASK_COUNT; i++) {
        last_change[i] = start_tick;
        last_counter[i] = 0;
        heartbeat_seen[i] = false;
    }

    while (1) {
        TickType_t now;

        vTaskDelay(pdMS_TO_TICKS(WATCHDOG_PERIOD_MS));
        watchdog_feed();
        now = xTaskGetTickCount();

        for (uint32_t i = 0; i < (uint32_t)WDG_TASK_COUNT; i++) {
            uint32_t counter = watchdog_task_counter((wdg_task_t)i);

            if (counter != last_counter[i]) {
                last_counter[i] = counter;
                last_change[i] = now;
                heartbeat_seen[i] = true;
            }
        }

        if (!app_ok_marked && ((now - start_tick) >= pdMS_TO_TICKS(WATCHDOG_APP_OK_DELAY_MS))) {
            bool all_alive = true;

            for (uint32_t i = 0; i < (uint32_t)WDG_TASK_COUNT; i++) {
                if (!heartbeat_seen[i]) {
                    all_alive = false;
                    break;
                }
            }
            if (all_alive) {
                boot_flag_mark_app_ok();
                app_ok_marked = true;
            }
        }

        if (!grace_done && ((now - start_tick) >= pdMS_TO_TICKS(WATCHDOG_STARTUP_GRACE_MS))) {
            grace_done = true;
            for (uint32_t i = 0; i < (uint32_t)WDG_TASK_COUNT; i++) {
                if (!heartbeat_seen[i]) {
                    last_change[i] = now;
                }
            }
        }
        if (!grace_done) {
            continue;
        }

        for (uint32_t i = 0; i < (uint32_t)WDG_TASK_COUNT; i++) {
            if ((now - last_change[i]) >= watchdog_timeout[i]) {
                log_error("看门狗：任务 %d 无心跳\r\n", (int)i);
                boot_flag_mark_panic_task((uint32_t)i);
                boot_flag_panic();
            }
        }
    }
}
