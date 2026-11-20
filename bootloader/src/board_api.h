#ifndef BOOTLOADER_BOARD_API_H
#define BOOTLOADER_BOARD_API_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void board_init(void);
void board_dfu_init(void);

uint32_t board_millis(void);
void board_delay_ms(uint32_t ms);

bool board_app_valid(void);
void board_app_jump(void) __attribute__((noreturn));

bool board_flash_has_error(void);
void board_flash_init(void);
int board_flash_write(uint32_t addr, uint8_t const *data, size_t len);

void board_peripheral_power_enable(void);

bool board_encoder_left_down(void);
bool board_encoder_right_down(void);
bool board_encoder_key_down(void);
bool board_power_key_down(void);
void board_power_off(void);

bool board_usb_configured(void);
void board_usb_set_configured(bool configured);

void board_wdt_feed(void);
bool board_reset_from_wdt(void);
bool board_reset_from_power(void);

void usbd_event_handler(uint8_t busid, uint8_t event);

#endif
