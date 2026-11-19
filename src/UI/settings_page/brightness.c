#include "brightness.h"
#include "bezier3.h"
#include "settings.h"
#include "i18n.h"
#include "ui_theme.h"
#include "xmc_lcd.h"
#include "log.h"
#include <stdio.h>
#include <stdbool.h>

#define BRIGHTNESS_STEP_PWM     50U
#define BRIGHTNESS_SLIDER_MIN   2
#define BRIGHTNESS_SLIDER_MAX   20

static void init_styles(void);
static void update_value_label(uint16_t percent);
static void slider_value_changed_event_cb(lv_event_t *e);
static void cancel_event_cb(lv_event_t *e);
static void confirm_event_cb(lv_event_t *e);
static void root_delete_event_cb(lv_event_t *e);
static void anim_y_cb(void *var, int32_t v);

static lv_obj_t *root = NULL;
static lv_obj_t *slider_brightness = NULL;
static lv_obj_t *label_value = NULL;
static lv_group_t *group = NULL;
static lv_group_t *last_group = NULL;
static uint16_t original_brightness = 500;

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
    lv_obj_set_size(window, lv_pct(78), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(window, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(window, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(window, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(window, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(window, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(window, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(window, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(window, 14, LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(window, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(window, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(window, LV_SCROLLBAR_MODE_OFF);

    group = lv_group_create();
    lv_group_set_default(group);
    extern lv_indev_t *indev;
    last_group = lv_indev_get_group(indev);
    lv_indev_set_group(indev, group);

    lv_obj_t *slider_container = lv_obj_create(window);
    lv_obj_add_style(slider_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(slider_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(slider_container, 8, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(slider_container, 16, LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(slider_container, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(slider_container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(slider_container, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *header_row = lv_obj_create(slider_container);
    lv_obj_remove_style_all(header_row);
    lv_obj_set_size(header_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(header_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(header_row, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *label_title = lv_label_create(header_row);
    lv_label_set_text(label_title, i18n_get(I18N_STR_SETTINGS_BRIGHTNESS));
    lv_obj_set_style_text_font(label_title, LV_FONT_DEFAULT, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label_title, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);

    label_value = lv_label_create(header_row);
    lv_obj_set_style_text_font(label_value, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label_value, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);

    original_brightness = (uint16_t)settings_get_config(SETTINGS_CONFIG_U32_BRIGHTNESS);
    int32_t init_step = (int32_t)((original_brightness + (BRIGHTNESS_STEP_PWM / 2U)) / BRIGHTNESS_STEP_PWM);
    if (init_step < BRIGHTNESS_SLIDER_MIN) {
        init_step = BRIGHTNESS_SLIDER_MIN;
    } else if (init_step > BRIGHTNESS_SLIDER_MAX) {
        init_step = BRIGHTNESS_SLIDER_MAX;
    }

    slider_brightness = lv_slider_create(slider_container);
    lv_obj_set_width(slider_brightness, lv_pct(92));
    lv_obj_set_style_bg_color(slider_brightness, lv_color_hex(UI_COLOR_SURFACE_2), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider_brightness, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(slider_brightness, lv_color_hex(UI_COLOR_ACCENT), LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(slider_brightness, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(slider_brightness, lv_color_hex(UI_COLOR_ACCENT), LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(slider_brightness, 2, LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(slider_brightness, lv_color_hex(UI_COLOR_TEXT), LV_PART_KNOB | LV_STATE_DEFAULT);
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
    lv_obj_add_event_cb(slider_brightness, slider_value_changed_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    update_value_label((uint16_t)(init_step * 5));

    lv_obj_t *button_container = lv_obj_create(window);
    lv_obj_set_flex_flow(button_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button_container, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(button_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(button_container, lv_pct(105), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(button_container, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(button_container, 5, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(button_container, LV_SCROLLBAR_MODE_OFF);

    button = lv_button_create(button_container);
    lv_obj_set_style_radius(button, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_opa(button, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(button, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(button, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(button, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_width(button, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(button, 2, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUS_KEY);
    lv_obj_add_event_cb(button, cancel_event_cb, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CANCEL));
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);

    button = lv_button_create(button_container);
    lv_obj_set_style_radius(button, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_opa(button, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(button, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(button, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(button, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_width(button, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_TEXT), LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(button, 2, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_TEXT), LV_STATE_FOCUS_KEY);
    lv_obj_add_event_cb(button, confirm_event_cb, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CONFIRM));
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_ON_ACCENT), LV_STATE_DEFAULT);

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

static void update_value_label(uint16_t percent) {
    char buf[8] = {0};
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)percent);
    lv_label_set_text(label_value, buf);
}

static void slider_value_changed_event_cb(lv_event_t *e) {
    (void)e;
    int32_t step = lv_slider_get_value(slider_brightness);
    uint16_t pwm = (uint16_t)(step * BRIGHTNESS_STEP_PWM);
    update_value_label((uint16_t)(step * 5));
    lcd_backlight_set_brightness(pwm);
}

static void root_delete_event_cb(lv_event_t *e) {
    (void)e;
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
    lcd_backlight_set_brightness(original_brightness);

    extern lv_indev_t *indev;
    lv_indev_set_group(indev, last_group);
    lv_obj_delete(root);
}

static void confirm_event_cb(lv_event_t *e) {
    (void)e;
    int32_t step = lv_slider_get_value(slider_brightness);
    uint16_t pwm = (uint16_t)(step * BRIGHTNESS_STEP_PWM);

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
