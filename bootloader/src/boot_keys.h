#ifndef __BOOT_KEYS_H_
#define __BOOT_KEYS_H_

#include <stdbool.h>

typedef enum {
    BOOT_KEY_NONE = 0,
    BOOT_KEY_LEFT,
    BOOT_KEY_RIGHT,
    BOOT_KEY_MIDDLE,
    BOOT_KEY_POWER_CLICK,
    BOOT_KEY_POWER_LONG
} boot_key_event_t;

void boot_keys_init(void);
void boot_keys_poll(void);
boot_key_event_t boot_keys_get_event(void);

#endif
