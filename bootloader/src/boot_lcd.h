#ifndef __BOOT_LCD_H_
#define __BOOT_LCD_H_

#include <stdint.h>

#define BOOT_LCD_WIDTH  320
#define BOOT_LCD_HEIGHT 240

/* RGB565 高字节先写，与 App 的 LV_COLOR_16_SWAP=1 保持一致 */
#define RGB565(r, g, b) \
    ((uint16_t)(((uint16_t)((r) & 0xF8u) << 8) | ((uint16_t)((g) & 0xFCu) << 3) | ((uint16_t)((b) & 0xF8u) >> 3)))

void boot_lcd_init(void);
void boot_lcd_set_backlight(uint16_t brightness);
void boot_lcd_fill_rect(int x, int y, int w, int h, uint16_t color);
void boot_lcd_fill_screen(uint16_t color);
void boot_lcd_write_line(int x, int y, const uint16_t *buf, int w);

#endif
