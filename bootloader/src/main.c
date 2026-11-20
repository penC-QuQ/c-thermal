#include "board_api.h"
#include "boot_entry.h"
#include "boot_flag.h"
#include "bootuf2.h"
#include "bootuf2_desc.h"
#include "at32f435_437.h"
#include "usbd_core.h"

#define UF2_IDLE_RESET_MS   120000u
#define UF2_RESET_DELAY_MS  250u
#define POWER_OFF_HOLD_MS   2000u

static void uf2_mode_run(void) {
    bool app_valid = board_app_valid();
    bool power_key_timing = false;
    uint32_t power_key_start = 0;

    board_flash_init();
    board_dfu_init();

    while (1) {
        board_wdt_feed();
        usbd_msc_polling(0);

        if (bootuf2_is_write_done()) {
            if (!board_flash_has_error()) {
                boot_entry_clear_wdt_streak();
                board_delay_ms(UF2_RESET_DELAY_MS);
                NVIC_SystemReset();
            }
        }

        if (app_valid && ((board_millis() - bootuf2_last_write_ms) >= UF2_IDLE_RESET_MS)) {
            NVIC_SystemReset();
        }

        if (board_power_key_down()) {
            if (!power_key_timing) {
                power_key_timing = true;
                power_key_start = board_millis();
            } else if ((board_millis() - power_key_start) >= POWER_OFF_HOLD_MS) {
                board_power_off();
            }
        } else {
            power_key_timing = false;
        }
    }
}

int main(void) {
    board_init();

    if (!boot_entry_should_enter_uf2()) {
        board_app_jump();
    }

    uf2_mode_run();
    return 0;
}
