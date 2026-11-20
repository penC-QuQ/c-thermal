#include "watchdog.h"
#include "at32f435_437.h"
#include "log.h"

/* LICK 40kHz / 128 = 312.5Hz，2499 约 8 秒 */
#define WATCHDOG_RELOAD_VALUE 2499u

static volatile uint32_t watchdog_counters[WDG_TASK_COUNT];

static void watchdog_wait_update(uint16_t flag) {
    uint32_t timeout = 400000u;

    while ((wdt_flag_get(flag) != SET) && (timeout != 0u)) {
        timeout--;
    }
}

void watchdog_start(void) {
    if ((CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) != 0u) {
        log_warning("调试器已连接，跳过 IWDG 启动\r\n");
        return;
    }

    crm_clock_source_enable(CRM_CLOCK_SOURCE_LICK, TRUE);
    while (crm_flag_get(CRM_LICK_STABLE_FLAG) != SET) {
    }

    wdt_register_write_enable(TRUE);
    wdt_divider_set(WDT_CLK_DIV_128);
    watchdog_wait_update(WDT_DIVF_UPDATE_FLAG);
    wdt_reload_value_set(WATCHDOG_RELOAD_VALUE);
    watchdog_wait_update(WDT_RLDF_UPDATE_FLAG);
    wdt_window_counter_set(0x0FFF);
    wdt_register_write_enable(FALSE);
    wdt_enable();

    log_info("IWDG 已启动，超时约 8 秒\r\n");
}

void watchdog_feed(void) {
    wdt_counter_reload();
}

void watchdog_task_alive(wdg_task_t task) {
    if ((uint32_t)task < (uint32_t)WDG_TASK_COUNT) {
        watchdog_counters[task]++;
    }
}

uint32_t watchdog_task_counter(wdg_task_t task) {
    if ((uint32_t)task >= (uint32_t)WDG_TASK_COUNT) {
        return 0;
    }
    return watchdog_counters[task];
}
