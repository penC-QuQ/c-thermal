#include "boot_ui.h"
#include "board_api.h"
#include "boot_flag.h"
#include "boot_font.h"
#include "boot_lcd.h"
#include "bootuf2.h"
#include "bootuf2_config.h"
#include "bootuf2_desc.h"
#include "settings.h"

#include <string.h>

#define UI_MARGIN        12
#define UI_TOP_HEIGHT    20
#define UI_TITLE_Y       21
#define UI_DESC1_Y       42
#define UI_USB_Y         82
#define UI_STATUS_Y      102
#define UI_SUB_Y         122
#define UI_BAR_X         12
#define UI_BAR_Y         144
#define UI_BAR_W         296
#define UI_BAR_H         12
#define UI_MENU_Y        157
#define UI_MENU_ROW_H    21
#define UI_MENU_ROW_INNER 20
#define UI_HINT_Y        220

#define UI_COUNTDOWN_MS  120000u
#define UI_TEMP_NOTE_MS  1500u

/* 与 src/settings.c 的 SETTINGS_MAGIC 保持一致，用于判断设置区是否已初始化 */
#define UI_SETTINGS_MAGIC 0xAABBCC67u

#define UI_COLOR_BG       RGB565(0x0E, 0x11, 0x16)
#define UI_COLOR_SURFACE  RGB565(0x1A, 0x1F, 0x27)
#define UI_COLOR_SURFACE2 RGB565(0x26, 0x2D, 0x38)
#define UI_COLOR_DIVIDER  RGB565(0x2E, 0x36, 0x42)
#define UI_COLOR_TEXT     RGB565(0xE8, 0xEC, 0xF1)
#define UI_COLOR_TEXT2    RGB565(0x8A, 0x94, 0xA3)
#define UI_COLOR_TEXT3    RGB565(0x5A, 0x64, 0x72)
#define UI_COLOR_ACCENT   RGB565(0xFF, 0x8A, 0x00)
#define UI_COLOR_ON_ACCENT RGB565(0x14, 0x10, 0x0A)
#define UI_COLOR_OK       RGB565(0x3D, 0xDC, 0x84)
#define UI_COLOR_HOT      RGB565(0xFF, 0x4D, 0x4F)

typedef enum {
    UI_WAIT_USB = 0,
    UI_IDLE,
    UI_WRITING,
    UI_DONE,
    UI_ERROR,
    UI_BOOTING,
    UI_POWEROFF
} boot_ui_state_t;

typedef enum {
    UI_RIGHT_NONE = 0,
    UI_RIGHT_OFF,
    UI_RIGHT_COUNTDOWN
} boot_ui_right_t;

typedef enum {
    UI_LOWER_NONE = 0,
    UI_LOWER_MENU,
    UI_LOWER_WRITING
} boot_ui_lower_t;

static uint16_t strip_buf[BOOT_LCD_WIDTH];

static boot_ui_state_t ui_state;
static bool app_is_valid;
static bool stay_in_uf2;
static uint8_t menu_index;

static const char *temp_note_text;
static uint16_t temp_note_color;
static uint32_t temp_note_until;

static uint8_t lower_mode;
static bool lower_needs_draw;
static uint8_t lower_menu_index;
static uint8_t lower_menu_mask;

static int8_t usb_drawn;
static const char *status_drawn_text;
static uint16_t status_drawn_color;
static int status_drawn_percent;
static bool sub_drawn_no_firmware;
static uint8_t sub_drawn_right;
static int sub_drawn_seconds;
static int bar_drawn_percent;
static uint16_t bar_drawn_color;
static bool bar_drawn_visible;

static uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t alpha) {
    uint32_t a = alpha;
    uint32_t inv = 15u - a;
    uint32_t r = ((((fg >> 11) & 0x1Fu) * a) + (((bg >> 11) & 0x1Fu) * inv)) / 15u;
    uint32_t g = ((((fg >> 5) & 0x3Fu) * a) + (((bg >> 5) & 0x3Fu) * inv)) / 15u;
    uint32_t b = (((fg & 0x1Fu) * a) + ((bg & 0x1Fu) * inv)) / 15u;

    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void strip_fill(uint16_t color) {
    for (int i = 0; i < BOOT_LCD_WIDTH; i++) {
        strip_buf[i] = color;
    }
}

static void strip_rect(int x, int w, uint16_t color) {
    if (w <= 0) {
        return;
    }
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (x >= BOOT_LCD_WIDTH) {
        return;
    }
    if ((x + w) > BOOT_LCD_WIDTH) {
        w = BOOT_LCD_WIDTH - x;
    }
    for (int i = 0; i < w; i++) {
        strip_buf[x + i] = color;
    }
}

/* 只把文字在某一行上的像素渲染进整行缓冲，背景由调用者预先铺好 */
static void render_text_row(int x, int y, int row, const char *text,
                            uint16_t fg, uint16_t bg, uint16_t *buf) {
    int rel = row - y;
    int pen = x;

    if ((text == NULL) || (rel < 0) || (rel >= BOOT_FONT_LINE_HEIGHT)) {
        return;
    }

    while (*text != '\0') {
        const boot_font_glyph_t *glyph = boot_font_find(*text);

        if ((glyph != NULL) && (glyph->width != 0)) {
            int top = BOOT_FONT_ASCENT - glyph->bearing_y;

            if ((rel >= top) && (rel < (top + glyph->height))) {
                int gy = rel - top;

                for (int gx = 0; gx < glyph->width; gx++) {
                    int index = (gy * glyph->width) + gx;
                    uint8_t packed = boot_font_bitmap[glyph->offset + (index >> 1)];
                    uint8_t alpha = (index & 1) ? (packed & 0x0Fu) : (packed >> 4);
                    int px;

                    if (alpha == 0) {
                        continue;
                    }
                    px = pen + glyph->bearing_x + gx;
                    if ((px >= 0) && (px < BOOT_LCD_WIDTH)) {
                        buf[px] = (alpha == 15) ? fg : blend565(fg, bg, alpha);
                    }
                }
            }
        }
        if (glyph != NULL) {
            pen += glyph->advance;
        }
        text++;
    }
}

static void draw_text(int x, int y, const char *text, uint16_t fg, uint16_t bg) {
    if ((text == NULL) || (*text == '\0')) {
        return;
    }

    for (int row = 0; row < BOOT_FONT_LINE_HEIGHT; row++) {
        int sy = y + row;

        if ((sy < 0) || (sy >= BOOT_LCD_HEIGHT)) {
            continue;
        }
        strip_fill(bg);
        render_text_row(x, y, sy, text, fg, bg, strip_buf);
        boot_lcd_write_line(0, sy, strip_buf, BOOT_LCD_WIDTH);
    }
}

static void draw_text_center(int y, const char *text, uint16_t fg, uint16_t bg) {
    int width = (int)boot_font_text_width(text);

    draw_text((BOOT_LCD_WIDTH - width) / 2, y, text, fg, bg);
}

static char *append_uint(char *out, uint32_t value) {
    char digits[10];
    int count = 0;

    if (value == 0) {
        *out++ = '0';
        return out;
    }
    while ((value != 0) && (count < (int)sizeof(digits))) {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (count > 0) {
        *out++ = digits[--count];
    }
    return out;
}

static void draw_static_layout(void) {
    const char *version = CONFIG_VERSION;
    int version_x = BOOT_LCD_WIDTH - UI_MARGIN - (int)boot_font_text_width(version);

    for (int row = 0; row < UI_TOP_HEIGHT; row++) {
        strip_fill(UI_COLOR_SURFACE);
        render_text_row(UI_MARGIN, 0, row, "C-THERMAL", UI_COLOR_TEXT, UI_COLOR_SURFACE, strip_buf);
        render_text_row(version_x, 0, row, version, UI_COLOR_TEXT2, UI_COLOR_SURFACE, strip_buf);
        boot_lcd_write_line(0, row, strip_buf, BOOT_LCD_WIDTH);
    }
    boot_lcd_fill_rect(0, UI_TOP_HEIGHT, BOOT_LCD_WIDTH, 1, UI_COLOR_DIVIDER);

    draw_text(UI_MARGIN, UI_TITLE_Y, "Firmware Update", UI_COLOR_ACCENT, UI_COLOR_BG);
    draw_text_center(UI_DESC1_Y, "Copy .uf2 to C-THERMAL drive", UI_COLOR_TEXT2, UI_COLOR_BG);
}

static void draw_usb_status(bool connected) {
    const char *text = connected ? "USB connected" : "USB not connected";
    uint16_t dot_color = connected ? UI_COLOR_OK : UI_COLOR_TEXT3;

    for (int row = 0; row < BOOT_FONT_LINE_HEIGHT; row++) {
        int sy = UI_USB_Y + row;

        strip_fill(UI_COLOR_BG);
        if ((row >= 7) && (row < 13)) {
            strip_rect(UI_MARGIN, 6, dot_color);
        }
        render_text_row(UI_MARGIN + 12, UI_USB_Y, sy, text, UI_COLOR_TEXT2, UI_COLOR_BG, strip_buf);
        boot_lcd_write_line(0, sy, strip_buf, BOOT_LCD_WIDTH);
    }
}

static void draw_status_line(const char *text, uint16_t color, int percent) {
    char buf[8];
    int percent_x = 0;

    if (percent >= 0) {
        char *p = append_uint(buf, (uint32_t)percent);

        *p++ = '%';
        *p = '\0';
        percent_x = BOOT_LCD_WIDTH - UI_MARGIN - (int)boot_font_text_width(buf);
    }

    for (int row = 0; row < BOOT_FONT_LINE_HEIGHT; row++) {
        int sy = UI_STATUS_Y + row;

        strip_fill(UI_COLOR_BG);
        render_text_row(UI_MARGIN, UI_STATUS_Y, sy, text, color, UI_COLOR_BG, strip_buf);
        if (percent >= 0) {
            render_text_row(percent_x, UI_STATUS_Y, sy, buf, UI_COLOR_TEXT, UI_COLOR_BG, strip_buf);
        }
        boot_lcd_write_line(0, sy, strip_buf, BOOT_LCD_WIDTH);
    }
}

static void draw_sub_line(bool show_no_firmware, uint8_t right_kind, int seconds) {
    char buf[32];
    const char *right_text = NULL;
    int right_x = 0;

    if (right_kind == (uint8_t)UI_RIGHT_OFF) {
        right_text = "Auto start off";
    } else if (right_kind == (uint8_t)UI_RIGHT_COUNTDOWN) {
        char *p = buf;

        memcpy(p, "Auto start in ", 14);
        p += 14;
        p = append_uint(p, (uint32_t)seconds);
        *p++ = 's';
        *p = '\0';
        right_text = buf;
    }

    if (right_text != NULL) {
        right_x = BOOT_LCD_WIDTH - UI_MARGIN - (int)boot_font_text_width(right_text);
    }

    for (int row = 0; row < BOOT_FONT_LINE_HEIGHT; row++) {
        int sy = UI_SUB_Y + row;

        strip_fill(UI_COLOR_BG);
        if (show_no_firmware) {
            render_text_row(UI_MARGIN, UI_SUB_Y, sy, "No firmware", UI_COLOR_HOT, UI_COLOR_BG, strip_buf);
        }
        if (right_text != NULL) {
            render_text_row(right_x, UI_SUB_Y, sy, right_text, UI_COLOR_TEXT2, UI_COLOR_BG, strip_buf);
        }
        boot_lcd_write_line(0, sy, strip_buf, BOOT_LCD_WIDTH);
    }
}

static void draw_progress_bar(int percent, uint16_t color) {
    int fill;

    if (percent < 0) {
        percent = 0;
    }
    if (percent > 100) {
        percent = 100;
    }
    fill = (UI_BAR_W * percent) / 100;

    for (int row = 0; row < UI_BAR_H; row++) {
        int sy = UI_BAR_Y + row;

        strip_fill(UI_COLOR_BG);
        strip_rect(UI_BAR_X, UI_BAR_W, UI_COLOR_SURFACE2);
        if (fill > 0) {
            strip_rect(UI_BAR_X, fill, color);
        }
        boot_lcd_write_line(0, sy, strip_buf, BOOT_LCD_WIDTH);
    }
}

static bool menu_item_enabled(uint8_t index) {
    if (index == 1) {
        return boot_ui_can_boot();
    }
    return true;
}

static uint8_t menu_enabled_mask(void) {
    uint8_t mask = 0x05u;

    if (boot_ui_can_boot()) {
        mask |= 0x02u;
    }
    return mask;
}

static void draw_menu(void) {
    static const char *const labels[3] = {
        "Wait for update",
        "Start firmware",
        "Power off"
    };
    const char *hint = "Rotate: select   Press: OK";
    int hint_x = (BOOT_LCD_WIDTH - (int)boot_font_text_width(hint)) / 2;

    for (uint8_t i = 0; i < 3u; i++) {
        int y = UI_MENU_Y + ((int)i * UI_MENU_ROW_H);
        bool enabled = menu_item_enabled(i);
        uint16_t bg;
        uint16_t fg;

        if ((i == menu_index) && enabled) {
            bg = UI_COLOR_ACCENT;
            fg = UI_COLOR_ON_ACCENT;
        } else if (i == menu_index) {
            bg = UI_COLOR_SURFACE2;
            fg = UI_COLOR_TEXT3;
        } else {
            bg = UI_COLOR_SURFACE;
            fg = enabled ? UI_COLOR_TEXT : UI_COLOR_TEXT3;
        }

        for (int row = 0; row < UI_MENU_ROW_INNER; row++) {
            int sy = y + row;

            strip_fill(UI_COLOR_BG);
            strip_rect(UI_MARGIN, UI_BAR_W, bg);
            render_text_row(UI_MARGIN + 10, y, sy, labels[i], fg, bg, strip_buf);
            boot_lcd_write_line(0, sy, strip_buf, BOOT_LCD_WIDTH);
        }
    }

    for (int row = 0; row < BOOT_FONT_LINE_HEIGHT; row++) {
        int sy = UI_HINT_Y + row;

        strip_fill(UI_COLOR_BG);
        render_text_row(hint_x, UI_HINT_Y, sy, hint, UI_COLOR_TEXT3, UI_COLOR_BG, strip_buf);
        boot_lcd_write_line(0, sy, strip_buf, BOOT_LCD_WIDTH);
    }
}

static void clear_lower_area(void) {
    boot_lcd_fill_rect(0, UI_MENU_Y, BOOT_LCD_WIDTH, BOOT_LCD_HEIGHT - UI_MENU_Y, UI_COLOR_BG);
}

static void refresh_lower_area(void) {
    uint8_t mode;

    if ((ui_state == UI_WAIT_USB) || (ui_state == UI_IDLE) || (ui_state == UI_ERROR)) {
        mode = (uint8_t)UI_LOWER_MENU;
    } else if (ui_state == UI_WRITING) {
        mode = (uint8_t)UI_LOWER_WRITING;
    } else {
        mode = (uint8_t)UI_LOWER_NONE;
    }

    if (mode != lower_mode) {
        if (mode == (uint8_t)UI_LOWER_WRITING) {
            boot_lcd_fill_rect(0, UI_MENU_Y, BOOT_LCD_WIDTH, UI_HINT_Y - UI_MENU_Y, UI_COLOR_BG);
        } else if (mode == (uint8_t)UI_LOWER_NONE) {
            clear_lower_area();
        }
        lower_mode = mode;
        lower_needs_draw = true;
    }

    if (mode == (uint8_t)UI_LOWER_MENU) {
        uint8_t mask = menu_enabled_mask();

        if (lower_needs_draw || (menu_index != lower_menu_index) || (mask != lower_menu_mask)) {
            draw_menu();
            lower_menu_index = menu_index;
            lower_menu_mask = mask;
            lower_needs_draw = false;
        }
    } else if (mode == (uint8_t)UI_LOWER_WRITING) {
        if (lower_needs_draw) {
            draw_text_center(UI_HINT_Y, "Do not unplug", UI_COLOR_ACCENT, UI_COLOR_BG);
            lower_needs_draw = false;
        }
    }
}

static bool write_started(void) {
    return bootuf2_get_write_done() > 0;
}

static int write_percent(void) {
    uint32_t total = bootuf2_get_write_total();
    uint32_t done = bootuf2_get_write_done();
    uint32_t percent;

    if (total == 0) {
        total = BOOTUF2_BLOCKSMAX;
    }
    if (total == 0) {
        return 0;
    }
    percent = (done * 100u) / total;
    return (percent > 100u) ? 100 : (int)percent;
}

static int idle_seconds_left(void) {
    uint32_t elapsed = board_millis() - bootuf2_last_write_ms;

    if (elapsed >= UI_COUNTDOWN_MS) {
        return 0;
    }
    return (int)((UI_COUNTDOWN_MS - elapsed) / 1000u);
}

static bool countdown_active(void) {
    if ((ui_state != UI_WAIT_USB) && (ui_state != UI_IDLE)) {
        return false;
    }
    return app_is_valid && !write_started() && !board_flash_has_error() && !stay_in_uf2;
}

static bool temp_note_active(void) {
    return (temp_note_text != NULL) &&
           ((int32_t)(board_millis() - temp_note_until) < 0);
}

static const char *status_text(void) {
    if (temp_note_active()) {
        return temp_note_text;
    }

    switch (ui_state) {
        case UI_WAIT_USB:
            return "Connect USB cable";
        case UI_IDLE:
            return "Waiting for file...";
        case UI_WRITING:
            return "Updating...";
        case UI_DONE:
            return "Update complete. Restarting...";
        case UI_ERROR:
            return "Update failed. Try again.";
        case UI_BOOTING:
            return "Starting...";
        case UI_POWEROFF:
            return "Power off...";
        default:
            return "";
    }
}

static uint16_t status_color(void) {
    if (temp_note_active()) {
        return temp_note_color;
    }

    switch (ui_state) {
        case UI_DONE:
            return UI_COLOR_OK;
        case UI_ERROR:
            return UI_COLOR_HOT;
        case UI_BOOTING:
            return UI_COLOR_ACCENT;
        case UI_POWEROFF:
            return UI_COLOR_TEXT2;
        default:
            return UI_COLOR_TEXT;
    }
}

static void refresh_dynamic(void) {
    bool connected = board_usb_configured();
    const char *text = status_text();
    uint16_t color = status_color();
    int percent = (ui_state == UI_WRITING) ? write_percent() : -1;
    bool subline_visible = (ui_state == UI_WAIT_USB) || (ui_state == UI_IDLE) ||
                           (ui_state == UI_ERROR);
    bool show_no_firmware = subline_visible && !app_is_valid;
    uint8_t right_kind = (uint8_t)UI_RIGHT_NONE;
    int seconds = -1;
    int bar_percent;
    uint16_t bar_color;

    if ((int8_t)connected != usb_drawn) {
        draw_usb_status(connected);
        usb_drawn = (int8_t)connected;
    }

    if ((text != status_drawn_text) || (percent != status_drawn_percent) ||
        (color != status_drawn_color)) {
        draw_status_line(text, color, percent);
        status_drawn_text = text;
        status_drawn_percent = percent;
        status_drawn_color = color;
    }

    if (subline_visible) {
        if (stay_in_uf2 || (ui_state == UI_ERROR)) {
            right_kind = (uint8_t)UI_RIGHT_OFF;
        } else if (countdown_active()) {
            right_kind = (uint8_t)UI_RIGHT_COUNTDOWN;
            seconds = idle_seconds_left();
        }
    }

    if ((show_no_firmware != sub_drawn_no_firmware) ||
        (right_kind != sub_drawn_right) || (seconds != sub_drawn_seconds)) {
        draw_sub_line(show_no_firmware, right_kind, seconds);
        sub_drawn_no_firmware = show_no_firmware;
        sub_drawn_right = right_kind;
        sub_drawn_seconds = seconds;
    }

    if ((ui_state == UI_WRITING) || (ui_state == UI_DONE) || (ui_state == UI_ERROR)) {
        if (ui_state == UI_DONE) {
            bar_percent = 100;
            bar_color = UI_COLOR_OK;
        } else if (ui_state == UI_ERROR) {
            bar_percent = 100;
            bar_color = UI_COLOR_HOT;
        } else {
            bar_percent = write_percent();
            bar_color = UI_COLOR_ACCENT;
        }

        if (!bar_drawn_visible || (bar_percent != bar_drawn_percent) ||
            (bar_color != bar_drawn_color)) {
            draw_progress_bar(bar_percent, bar_color);
            bar_drawn_visible = true;
            bar_drawn_percent = bar_percent;
            bar_drawn_color = bar_color;
        }
    } else if (bar_drawn_visible) {
        boot_lcd_fill_rect(UI_BAR_X, UI_BAR_Y, UI_BAR_W, UI_BAR_H, UI_COLOR_BG);
        bar_drawn_visible = false;
    }

    refresh_lower_area();
}

static uint16_t read_brightness(void) {
    const volatile settings_t *config = (const volatile settings_t *)SETTINGS_ADDR;
    uint32_t brightness;

    if (config->magic != UI_SETTINGS_MAGIC) {
        return 500;
    }
    brightness = config->brightness;
    if (brightness < 100u) {
        brightness = 100u;
    }
    if (brightness > 1000u) {
        brightness = 1000u;
    }
    return (uint16_t)brightness;
}

void boot_ui_init(bool app_valid) {
    app_is_valid = app_valid;
    ui_state = UI_WAIT_USB;
    stay_in_uf2 = false;
    menu_index = 0;
    temp_note_text = NULL;
    temp_note_until = 0;
    temp_note_color = UI_COLOR_TEXT2;
    lower_mode = 0xFFu;
    lower_needs_draw = true;
    lower_menu_index = 0xFFu;
    lower_menu_mask = 0;
    usb_drawn = -1;
    status_drawn_text = NULL;
    status_drawn_color = 0;
    status_drawn_percent = -2;
    sub_drawn_no_firmware = false;
    sub_drawn_right = 0xFFu;
    sub_drawn_seconds = -1;
    bar_drawn_percent = -1;
    bar_drawn_color = 0;
    bar_drawn_visible = false;

    board_peripheral_power_enable();
    board_delay_ms(50);
    boot_lcd_init();
    boot_lcd_fill_screen(UI_COLOR_BG);

    draw_static_layout();
    refresh_dynamic();
    boot_lcd_set_backlight(read_brightness());
}

void boot_ui_update(void) {
    boot_ui_state_t next;

    if ((temp_note_text != NULL) && ((int32_t)(board_millis() - temp_note_until) >= 0)) {
        temp_note_text = NULL;
    }

    if ((ui_state == UI_DONE) || (ui_state == UI_BOOTING) || (ui_state == UI_POWEROFF)) {
        refresh_dynamic();
        return;
    }

    if (board_flash_has_error()) {
        next = UI_ERROR;
    } else if (write_started()) {
        next = UI_WRITING;
    } else if (board_usb_configured()) {
        next = UI_IDLE;
    } else {
        next = UI_WAIT_USB;
    }

    if (next != ui_state) {
        if (next == UI_ERROR) {
            menu_index = 0;
            temp_note_text = NULL;
        }
        ui_state = next;
    }

    refresh_dynamic();
}

boot_ui_action_t boot_ui_handle_key(boot_key_event_t ev, bool app_valid) {
    app_is_valid = app_valid;

    if (ev == BOOT_KEY_NONE) {
        return BOOT_UI_ACTION_NONE;
    }
    bootuf2_note_activity();

    if (ev == BOOT_KEY_POWER_LONG) {
        if ((ui_state == UI_DONE) || (ui_state == UI_BOOTING) || (ui_state == UI_POWEROFF)) {
            return BOOT_UI_ACTION_NONE;
        }
        return BOOT_UI_ACTION_POWER_OFF;
    }

    if ((ui_state == UI_WRITING) || (ui_state == UI_DONE) ||
        (ui_state == UI_BOOTING) || (ui_state == UI_POWEROFF)) {
        return BOOT_UI_ACTION_NONE;
    }

    if (ev == BOOT_KEY_POWER_CLICK) {
        menu_index = 0;
        temp_note_text = NULL;
        refresh_dynamic();
        return BOOT_UI_ACTION_NONE;
    }

    if ((ui_state != UI_WAIT_USB) && (ui_state != UI_IDLE) && (ui_state != UI_ERROR)) {
        return BOOT_UI_ACTION_NONE;
    }

    if (ev == BOOT_KEY_LEFT) {
        menu_index = (uint8_t)((menu_index + 2u) % 3u);
        refresh_dynamic();
    } else if (ev == BOOT_KEY_RIGHT) {
        menu_index = (uint8_t)((menu_index + 1u) % 3u);
        refresh_dynamic();
    } else if (ev == BOOT_KEY_MIDDLE) {
        if (menu_index == 0) {
            stay_in_uf2 = true;
            temp_note_text = NULL;
            bootuf2_note_activity();
            refresh_dynamic();
        } else if (menu_index == 1) {
            if (boot_ui_can_boot()) {
                return BOOT_UI_ACTION_BOOT;
            }
            if (board_flash_has_error()) {
                temp_note_text = "Update failed";
                temp_note_color = UI_COLOR_HOT;
            } else if (!app_is_valid) {
                temp_note_text = "No firmware";
                temp_note_color = UI_COLOR_HOT;
            } else {
                temp_note_text = "Update in progress";
                temp_note_color = UI_COLOR_TEXT2;
            }
            temp_note_until = board_millis() + UI_TEMP_NOTE_MS;
            refresh_dynamic();
        } else {
            return BOOT_UI_ACTION_POWER_OFF;
        }
    }

    return BOOT_UI_ACTION_NONE;
}

void boot_ui_show_booting(void) {
    ui_state = UI_BOOTING;
    temp_note_text = NULL;
    refresh_dynamic();
}

void boot_ui_show_poweroff(void) {
    ui_state = UI_POWEROFF;
    temp_note_text = NULL;
    refresh_dynamic();
}

void boot_ui_show_done(void) {
    ui_state = UI_DONE;
    temp_note_text = NULL;
    refresh_dynamic();
}

bool boot_ui_can_idle_reset(void) {
    return boot_ui_can_boot() && !stay_in_uf2;
}

bool boot_ui_can_boot(void) {
    return app_is_valid && !write_started() && !board_flash_has_error();
}
