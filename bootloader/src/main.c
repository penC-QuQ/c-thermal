#include "board_api.h"
#include "boot_entry.h"
#include "boot_flag.h"
#include "boot_keys.h"
#include "boot_lcd.h"
#include "boot_ui.h"
#include "bootuf2.h"
#include "bootuf2_desc.h"
#include "at32f435_437.h"
#include "usbd_core.h"

#define UF2_IDLE_RESET_MS   120000u
#define UF2_DONE_DELAY_MS   800u
#define UI_ACTION_DELAY_MS  300u

static void uf2_mode_run(void) {
    bool app_valid = board_app_valid();

    boot_ui_init(app_valid);
    boot_keys_init();
    board_flash_init();
    board_dfu_init();

    while (1) {
        boot_key_event_t ev;
        boot_ui_action_t action;

        board_wdt_feed();
        usbd_msc_polling(0);
        boot_keys_poll();

        while ((ev = boot_keys_get_event()) != BOOT_KEY_NONE) {
            action = boot_ui_handle_key(ev, app_valid);
            if (action == BOOT_UI_ACTION_POWER_OFF) {
                boot_ui_show_poweroff();
                board_delay_ms(UI_ACTION_DELAY_MS);
                board_power_off();
            }
            if (action == BOOT_UI_ACTION_BOOT) {
                boot_ui_show_booting();
                board_delay_ms(UI_ACTION_DELAY_MS);
                boot_lcd_fill_screen(0x0000);
                boot_lcd_set_backlight(0);
                board_app_jump();
            }
        }

        boot_ui_update();

        if (bootuf2_is_write_done() && !board_flash_has_error()) {
            boot_entry_clear_wdt_streak();
            boot_ui_show_done();
            board_delay_ms(UF2_DONE_DELAY_MS);
            NVIC_SystemReset();
        }

        if (boot_ui_can_idle_reset() && ((board_millis() - bootuf2_last_write_ms) >= UF2_IDLE_RESET_MS)) {
            boot_ui_show_booting();
            board_delay_ms(UI_ACTION_DELAY_MS);
            NVIC_SystemReset();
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
