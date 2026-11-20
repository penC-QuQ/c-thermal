#ifndef __BOOT_UI_H_
#define __BOOT_UI_H_

#include <stdbool.h>

#include "boot_keys.h"

typedef enum {
    BOOT_UI_ACTION_NONE = 0,
    BOOT_UI_ACTION_BOOT,
    BOOT_UI_ACTION_POWER_OFF
} boot_ui_action_t;

void boot_ui_init(bool app_valid);
void boot_ui_update(void);
boot_ui_action_t boot_ui_handle_key(boot_key_event_t ev, bool app_valid);
void boot_ui_show_booting(void);
void boot_ui_show_poweroff(void);
void boot_ui_show_done(void);
bool boot_ui_can_idle_reset(void);
bool boot_ui_can_boot(void);

#endif
