#include "brightness.h"
#include "bezier3.h"
#include "settings.h"
#include "i18n.h"
#include "ui_theme.h"
#include "xmc_lcd.h"
#include "log.h"
#include <stdio.h>
#include <stdbool.h>
#include <math.h>

#define BRIGHTNESS_STEP_PWM         50U
#define BRIGHTNESS_SLIDER_MIN       2
#define BRIGHTNESS_SLIDER_MAX       20
#define BRIGHTNESS_SPRING_PERIOD_MS LV_DEF_REFR_PERIOD
#define BRIGHTNESS_SPRING_OMEGA     32.0f
#define BRIGHTNESS_SPRING_MAX_SPEED 3.75f
#define BRIGHTNESS_SPRING_MAX_ACCEL 25.0f
#define BRIGHTNESS_SPRING_MAX_BRAKE 62.5f

#ifndef LV_ATTRIBUTE_MEM_ALIGN
#define LV_ATTRIBUTE_MEM_ALIGN
#endif

#ifndef LV_ATTRIBUTE_LARGE_CONST
#define LV_ATTRIBUTE_LARGE_CONST
#endif

static const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST uint8_t icon_sun_low_map[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x54, 0xDF, 0x54, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x5C, 0x04, 0x00, 0x48, 0xBF, 0x48, 0x00, 0x04, 0x5C, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x5C, 0xFF, 0x78, 0x00, 0x00, 0x00, 0x00, 0x00, 0x78, 0xFF, 0x5C, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x04, 0x78, 0x04, 0x5C, 0xD7, 0xFF, 0xD7, 0x5C, 0x04, 0x78, 0x04, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x5C, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x5C, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x54, 0x48, 0x00, 0xD7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xD7, 0x00, 0x48, 0x54, 0x00, 0x00,
    0x00, 0xDF, 0xBF, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0xBF, 0xDF, 0x00, 0x00,
    0x00, 0x54, 0x48, 0x00, 0xD7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xD7, 0x00, 0x48, 0x54, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x5C, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x5C, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x04, 0x78, 0x04, 0x5C, 0xD7, 0xFF, 0xD7, 0x5C, 0x04, 0x78, 0x04, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x5C, 0xFF, 0x78, 0x00, 0x00, 0x00, 0x00, 0x00, 0x78, 0xFF, 0x5C, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x5C, 0x04, 0x00, 0x48, 0xBF, 0x48, 0x00, 0x04, 0x5C, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x54, 0xDF, 0x54, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_sun_low = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 16,
    .header.h = 16,
    .header.stride = 16,
    .data_size = sizeof(icon_sun_low_map),
    .data = icon_sun_low_map,
};

static const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST uint8_t icon_sun_high_map[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x8B, 0xDF, 0x8B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x18, 0x24, 0x00, 0x00, 0x58, 0x80, 0x58, 0x00, 0x00, 0x24, 0x18, 0x00, 0x00, 0x00,
    0x00, 0x18, 0xD7, 0xCF, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0xCF, 0xD7, 0x18, 0x00, 0x00,
    0x00, 0x24, 0xCF, 0x28, 0x00, 0x4C, 0xAB, 0xBF, 0xAB, 0x4C, 0x00, 0x28, 0xCF, 0x24, 0x00, 0x00,
    0x00, 0x00, 0x04, 0x00, 0x8F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x8F, 0x00, 0x04, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x4C, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x4C, 0x00, 0x00, 0x00, 0x00,
    0x8B, 0x58, 0x00, 0xAB, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xAB, 0x00, 0x58, 0x8B, 0x00,
    0xDF, 0x80, 0x00, 0xBF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xBF, 0x00, 0x80, 0xDF, 0x00,
    0x8B, 0x58, 0x00, 0xAB, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xAB, 0x00, 0x58, 0x8B, 0x00,
    0x00, 0x00, 0x00, 0x4C, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x4C, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x04, 0x00, 0x8F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x8F, 0x00, 0x04, 0x00, 0x00, 0x00,
    0x00, 0x24, 0xCF, 0x28, 0x00, 0x4C, 0xAB, 0xBF, 0xAB, 0x4C, 0x00, 0x28, 0xCF, 0x24, 0x00, 0x00,
    0x00, 0x18, 0xD7, 0xCF, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0xCF, 0xD7, 0x18, 0x00, 0x00,
    0x00, 0x00, 0x18, 0x24, 0x00, 0x00, 0x58, 0x80, 0x58, 0x00, 0x00, 0x24, 0x18, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x8B, 0xDF, 0x8B, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_sun_high = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 16,
    .header.h = 16,
    .header.stride = 16,
    .data_size = sizeof(icon_sun_high_map),
    .data = icon_sun_high_map,
};

static void init_styles(void);
static void update_value_label(uint16_t percent);
static void apply_button_styles(lv_obj_t *button, lv_obj_t *label, bool is_confirm);
static void slider_value_changed_event_cb(lv_event_t *e);
static void cancel_event_cb(lv_event_t *e);
static void confirm_event_cb(lv_event_t *e);
static void root_delete_event_cb(lv_event_t *e);
static void anim_y_cb(void *var, int32_t v);
static void brightness_spring_timer_cb(lv_timer_t *t);
static void brightness_spring_stop(void);

static lv_obj_t *root = NULL;
static lv_obj_t *slider_brightness = NULL;
static lv_obj_t *label_value = NULL;
static lv_group_t *group = NULL;
static lv_group_t *last_group = NULL;
static uint16_t original_brightness = 500;
static lv_timer_t *spring_timer = NULL;
static uint32_t spring_last_tick;
static float spring_pos;
static float spring_vel;
static float spring_last_drawn = -1.0f;
static uint16_t spring_last_percent = 0xFFFFU;

static lv_style_t style_root;
static lv_style_t style_container;

void show_setting_brightness_window(lv_obj_t *parent) {
    lv_obj_t *button;
    lv_obj_t *label;

    if (root != NULL) return;

    init_styles();

    root = lv_obj_create(parent);
    lv_obj_null_on_delete(&root);
    lv_obj_add_event_cb(root, root_delete_event_cb, LV_EVENT_DELETE, NULL);
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_remove_style_all(root);
    lv_obj_add_style(root, &style_root, LV_STATE_DEFAULT);

    lv_obj_t *window = lv_obj_create(root);
    lv_obj_align(window, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_size(window, 262, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(window, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(window, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(window, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(window, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(window, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(window, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(window, 14, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(window, 12, LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(window, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(window, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(window, LV_SCROLLBAR_MODE_OFF);

    group = lv_group_create();
    lv_group_set_default(group);
    extern lv_indev_t *indev;
    last_group = lv_indev_get_group(indev);
    lv_indev_set_group(indev, group);

    lv_obj_t *header_row = lv_obj_create(window);
    lv_obj_remove_style_all(header_row);
    lv_obj_set_size(header_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(header_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(header_row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *label_title = lv_label_create(header_row);
    lv_label_set_text(label_title, i18n_get(I18N_STR_SETTINGS_BRIGHTNESS));
    lv_obj_set_style_text_font(label_title, LV_FONT_DEFAULT, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label_title, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);

    lv_obj_t *badge = lv_obj_create(header_row);
    lv_obj_set_size(badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(badge, UI_RADIUS_CHIP, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(badge, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(badge, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(badge, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_pad_hor(badge, 8, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_ver(badge, 2, LV_STATE_DEFAULT);
    lv_obj_remove_flag(badge, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    label_value = lv_label_create(badge);
    lv_obj_set_style_text_font(label_value, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label_value, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);

    lv_obj_t *slider_card = lv_obj_create(window);
    lv_obj_set_size(slider_card, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(slider_card, UI_RADIUS_ROW, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(slider_card, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider_card, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(slider_card, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(slider_card, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(slider_card, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_hor(slider_card, 12, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_ver(slider_card, 10, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(slider_card, 8, LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(slider_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(slider_card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(slider_card, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(slider_card, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *slider_row = lv_obj_create(slider_card);
    lv_obj_remove_style_all(slider_row);
    lv_obj_set_size(slider_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(slider_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(slider_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(slider_row, 10, LV_STATE_DEFAULT);
    lv_obj_remove_flag(slider_row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(slider_row, LV_OBJ_FLAG_OVERFLOW_VISIBLE);

    original_brightness = (uint16_t)settings_get_config(SETTINGS_CONFIG_U32_BRIGHTNESS);
    int32_t init_step = (int32_t)((original_brightness + (BRIGHTNESS_STEP_PWM / 2U)) / BRIGHTNESS_STEP_PWM);
    if (init_step < BRIGHTNESS_SLIDER_MIN) {
        init_step = BRIGHTNESS_SLIDER_MIN;
    } else if (init_step > BRIGHTNESS_SLIDER_MAX) {
        init_step = BRIGHTNESS_SLIDER_MAX;
    }

    spring_pos = (float)(init_step - BRIGHTNESS_SLIDER_MIN)
                 / (float)(BRIGHTNESS_SLIDER_MAX - BRIGHTNESS_SLIDER_MIN);
    spring_vel = 0.0f;
    spring_last_drawn = spring_pos;
    spring_last_percent = (uint16_t)(init_step * 5);

    lv_obj_t *icon_low = lv_image_create(slider_row);
    lv_image_set_src(icon_low, &icon_sun_low);
    lv_obj_set_style_image_recolor(icon_low, lv_color_hex(UI_COLOR_TEXT_3), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(icon_low, LV_OPA_COVER, LV_STATE_DEFAULT);

    slider_brightness = lv_slider_create(slider_row);
    lv_obj_set_flex_grow(slider_brightness, 1);
    lv_obj_set_height(slider_brightness, 8);
    lv_obj_set_style_bg_color(slider_brightness, lv_color_hex(UI_COLOR_BG), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider_brightness, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(slider_brightness, LV_RADIUS_CIRCLE, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(slider_brightness, lv_color_hex(UI_COLOR_ACCENT), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider_brightness, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(slider_brightness, LV_RADIUS_CIRCLE, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(slider_brightness, lv_color_hex(UI_COLOR_ACCENT), LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider_brightness, LV_OPA_COVER, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(slider_brightness, LV_RADIUS_CIRCLE, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(slider_brightness, 2, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(slider_brightness, lv_color_hex(UI_COLOR_TEXT), LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(slider_brightness, 3, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_outline_color(slider_brightness, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(slider_brightness, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_pad(slider_brightness, 3, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_opa(slider_brightness, LV_OPA_70, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_color(slider_brightness, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(slider_brightness, 2, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_pad(slider_brightness, 3, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_opa(slider_brightness, LV_OPA_70, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_color(slider_brightness, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_EDITED);
    lv_obj_set_style_outline_width(slider_brightness, 2, LV_STATE_EDITED);
    lv_obj_set_style_outline_pad(slider_brightness, 3, LV_STATE_EDITED);
    lv_obj_set_style_outline_opa(slider_brightness, LV_OPA_COVER, LV_STATE_EDITED);
    lv_slider_set_range(slider_brightness, BRIGHTNESS_SLIDER_MIN, BRIGHTNESS_SLIDER_MAX);
    lv_slider_set_value(slider_brightness, init_step, LV_ANIM_OFF);
    lv_bar_set_display_value(slider_brightness, (float)init_step);
    lv_obj_add_event_cb(slider_brightness, slider_value_changed_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *icon_high = lv_image_create(slider_row);
    lv_image_set_src(icon_high, &icon_sun_high);
    lv_obj_set_style_image_recolor(icon_high, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(icon_high, LV_OPA_COVER, LV_STATE_DEFAULT);

    update_value_label(spring_last_percent);

    spring_last_tick = lv_tick_get();
    spring_timer = lv_timer_create(brightness_spring_timer_cb, BRIGHTNESS_SPRING_PERIOD_MS, NULL);

    lv_obj_t *ticks_row = lv_obj_create(slider_card);
    lv_obj_remove_style_all(ticks_row);
    lv_obj_set_size(ticks_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(ticks_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ticks_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(ticks_row, 18, LV_STATE_DEFAULT);
    lv_obj_remove_flag(ticks_row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    static const char *const tick_texts[] = {"10%", "50%", "100%"};
    for (uint32_t i = 0; i < 3U; i++) {
        lv_obj_t *tick = lv_label_create(ticks_row);
        lv_label_set_text(tick, tick_texts[i]);
        lv_obj_set_style_text_font(tick, &ui_font_mono_14, LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(tick, lv_color_hex(UI_COLOR_TEXT_3), LV_STATE_DEFAULT);
    }

    lv_obj_t *button_container = lv_obj_create(window);
    lv_obj_set_flex_flow(button_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button_container, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(button_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(button_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(button_container, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(button_container, 2, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(button_container, 10, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(button_container, LV_SCROLLBAR_MODE_OFF);

    button = lv_button_create(button_container);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 32);
    lv_obj_add_event_cb(button, cancel_event_cb, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CANCEL));
    lv_obj_center(label);
    apply_button_styles(button, label, false);

    button = lv_button_create(button_container);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 32);
    lv_obj_add_event_cb(button, confirm_event_cb, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CONFIRM));
    lv_obj_center(label);
    apply_button_styles(button, label, true);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, window);
    lv_anim_set_values(&a, 240, 0);
    lv_anim_set_duration(&a, 500);
    lv_anim_set_delay(&a, 100);
    anim_path_bezier3_create(&a, 0, 1600, 300, 1024);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_start(&a);
}

static void init_styles(void) {
    static bool is_style_inited = false;

    if (is_style_inited) return;

    lv_style_init(&style_root);
    lv_style_set_bg_color(&style_root, lv_color_hex(0x000000));
    lv_style_set_bg_opa(&style_root, UI_OVERLAY_OPA);
    lv_style_set_size(&style_root, lv_pct(100), lv_pct(100));

    lv_style_init(&style_container);
    lv_style_set_radius(&style_container, UI_RADIUS_CARD);
    lv_style_set_bg_color(&style_container, lv_color_hex(UI_COLOR_SURFACE));
    lv_style_set_bg_opa(&style_container, LV_OPA_0);
    lv_style_set_border_opa(&style_container, LV_OPA_0);
    lv_style_set_shadow_width(&style_container, 0);

    is_style_inited = true;
}

static void apply_button_styles(lv_obj_t *button, lv_obj_t *label, bool is_confirm) {
    lv_obj_set_style_radius(button, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_opa(button, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(button, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(button, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_width(button, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(button, 2, LV_STATE_FOCUS_KEY);

    if (is_confirm) {
        lv_obj_set_style_bg_color(button, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(button, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_TEXT), LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_TEXT), LV_STATE_FOCUS_KEY);
        lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_ON_ACCENT), LV_STATE_DEFAULT);
    } else {
        lv_obj_set_style_bg_color(button, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(button, 1, LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUS_KEY);
        lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    }
}

static void update_value_label(uint16_t percent) {
    char buf[8] = {0};
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)percent);
    lv_label_set_text(label_value, buf);
}

static float brightness_display_step(void) {
    return (float)BRIGHTNESS_SLIDER_MIN
           + spring_pos * (float)(BRIGHTNESS_SLIDER_MAX - BRIGHTNESS_SLIDER_MIN);
}

static void slider_value_changed_event_cb(lv_event_t *e) {
    (void)e;
    /* 逻辑值立即变为目标，显示继续从弹簧当前位置推进，避免闪到目标 */
    lv_bar_set_display_value(slider_brightness, brightness_display_step());
}

/* 与温度指针相同的临界阻尼弹簧，单位归一化到滑块量程 */
static void brightness_spring_step(uint32_t dt_ms) {
    float dt = (float)dt_ms / 1000.0f;
    int32_t target_step = lv_slider_get_value(slider_brightness);
    float target = (float)(target_step - BRIGHTNESS_SLIDER_MIN)
                   / (float)(BRIGHTNESS_SLIDER_MAX - BRIGHTNESS_SLIDER_MIN);
    float a = BRIGHTNESS_SPRING_OMEGA * BRIGHTNESS_SPRING_OMEGA * (target - spring_pos)
              - 2.0f * BRIGHTNESS_SPRING_OMEGA * spring_vel;
    float a_cap = ((a * spring_vel) >= 0.0f)
                  ? BRIGHTNESS_SPRING_MAX_ACCEL : BRIGHTNESS_SPRING_MAX_BRAKE;

    if (a > a_cap) a = a_cap;
    else if (a < -a_cap) a = -a_cap;

    spring_vel += a * dt;
    if (spring_vel > BRIGHTNESS_SPRING_MAX_SPEED) {
        spring_vel = BRIGHTNESS_SPRING_MAX_SPEED;
    } else if (spring_vel < -BRIGHTNESS_SPRING_MAX_SPEED) {
        spring_vel = -BRIGHTNESS_SPRING_MAX_SPEED;
    }

    spring_pos += spring_vel * dt;
    if (spring_pos < 0.0f) {
        spring_pos = 0.0f;
        spring_vel = 0.0f;
    } else if (spring_pos > 1.0f) {
        spring_pos = 1.0f;
        spring_vel = 0.0f;
    }

    if (fabsf(target - spring_pos) < 0.0016f && fabsf(spring_vel) < 0.06f) {
        spring_pos = target;
        spring_vel = 0.0f;
    }
}

static void brightness_spring_timer_cb(lv_timer_t *t) {
    uint32_t now = lv_tick_get();
    uint32_t dt = now - spring_last_tick;
    uint32_t steps;
    float step;
    uint16_t pwm;
    uint16_t percent;

    (void)t;
    if (dt < BRIGHTNESS_SPRING_PERIOD_MS) return;
    spring_last_tick = now - (dt % BRIGHTNESS_SPRING_PERIOD_MS);

    steps = dt / BRIGHTNESS_SPRING_PERIOD_MS;
    if (steps > 4U) steps = 4U;
    while (steps-- > 0U) {
        brightness_spring_step(BRIGHTNESS_SPRING_PERIOD_MS);
    }

    if (spring_pos == spring_last_drawn) return;
    spring_last_drawn = spring_pos;

    step = brightness_display_step();
    pwm = (uint16_t)(step * (float)BRIGHTNESS_STEP_PWM + 0.5f);
    lv_bar_set_display_value(slider_brightness, step);
    lcd_backlight_set_brightness_silent(pwm);

    percent = (uint16_t)(step * 5.0f + 0.5f);
    if (percent != spring_last_percent) {
        spring_last_percent = percent;
        update_value_label(percent);
    }
}

static void brightness_spring_stop(void) {
    if (spring_timer != NULL) {
        lv_timer_delete(spring_timer);
        spring_timer = NULL;
    }
}

static void root_delete_event_cb(lv_event_t *e) {
    (void)e;
    brightness_spring_stop();
    if (group != NULL) {
        lv_group_delete(group);
        group = NULL;
    }
    slider_brightness = NULL;
    label_value = NULL;
    root = NULL;
}

static void cancel_event_cb(lv_event_t *e) {
    (void)e;
    brightness_spring_stop();
    lcd_backlight_set_brightness(original_brightness);

    extern lv_indev_t *indev;
    lv_indev_set_group(indev, last_group);
    lv_obj_delete(root);
}

static void confirm_event_cb(lv_event_t *e) {
    (void)e;
    int32_t step = lv_slider_get_value(slider_brightness);
    uint16_t pwm = (uint16_t)(step * BRIGHTNESS_STEP_PWM);

    brightness_spring_stop();
    settings_set_config(SETTINGS_CONFIG_U32_BRIGHTNESS, (settings_u32_t)pwm);
    lcd_backlight_set_brightness(pwm);

    lv_obj_t *parent = lv_obj_get_parent(root);
    lv_result_t res = lv_obj_send_event(parent, LV_EVENT_REFRESH, NULL);
    if (res != LV_RESULT_OK) {
        log_error("发送刷新事件失败\r\n");
    }

    extern lv_indev_t *indev;
    lv_indev_set_group(indev, last_group);
    lv_obj_delete(root);
}

static void anim_y_cb(void *var, int32_t v) {
    lv_obj_set_y(var, v);
}
