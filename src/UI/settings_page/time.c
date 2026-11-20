#include "time.h"
#include "lvgl.h"
#include "rtc.h"
#include "bezier3.h"
#include "i18n.h"
#include "ui_theme.h"
#include "log.h"
#include <stdio.h>
#include <stdbool.h>


static void init_styles(void);
static void apply_roller_styles(lv_obj_t *roller);
static void apply_button_styles(lv_obj_t *btn, lv_obj_t *label, bool is_confirm);
static void cancel_event_cb(lv_event_t *e);
static void confirm_event_cb(lv_event_t *e);
static void root_delete_event_cb(lv_event_t *e);
static void roller_value_changed_event_cb(lv_event_t *e);
static void update_time_preview(void);

static void anim_y_cb(void *var, int32_t v);


static lv_obj_t *root = NULL;
static lv_obj_t *roller_hour = NULL;
static lv_obj_t *roller_minute = NULL;
static lv_obj_t *label_preview = NULL;
static lv_group_t *group = NULL;
static lv_group_t *last_group = NULL;

static lv_style_t style_root;
static lv_style_t style_container;
static lv_style_t style_sel;
static lv_style_t style_roller_focus;
static lv_style_t style_roller_edit;
static lv_style_t style_roller_selected;


void show_setting_time_window(lv_obj_t *parent) {
    lv_obj_t *button;
    lv_obj_t *label;

    if (root != NULL) return;

    init_styles();

    rtc_time_t time = rtc_get_time();

    root = lv_obj_create(parent);
    lv_obj_null_on_delete(&root);
    lv_obj_add_event_cb(root, root_delete_event_cb, LV_EVENT_DELETE, NULL);
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_remove_style_all(root);
    lv_obj_add_style(root, &style_root, LV_STATE_DEFAULT);

    lv_obj_t *window = lv_obj_create(root);
    lv_obj_align(window, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_size(window, lv_pct(80), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(window, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(window, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(window, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(window, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(window, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(window, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(window, 14, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(window, 10, LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(window, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(window, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(window, LV_SCROLLBAR_MODE_OFF);

    group = lv_group_create();
    lv_group_set_default(group);
    extern lv_indev_t * indev;
    last_group = lv_indev_get_group(indev);
    lv_indev_set_group(indev, group);

    lv_obj_t *header_row = lv_obj_create(window);
    lv_obj_remove_style_all(header_row);
    lv_obj_set_size(header_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(header_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(header_row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(header_row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *label_title = lv_label_create(header_row);
    lv_label_set_text(label_title, i18n_get(I18N_STR_SETTINGS_TIME));
    lv_obj_set_style_text_font(label_title, LV_FONT_DEFAULT, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label_title, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);

    lv_obj_t *badge = lv_obj_create(header_row);
    lv_obj_set_size(badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(badge, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(badge, UI_RADIUS_CHIP, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(badge, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(badge, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_pad_hor(badge, 8, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_ver(badge, 2, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(badge, 0, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(badge, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(badge, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    label_preview = lv_label_create(badge);
    lv_obj_set_style_text_font(label_preview, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label_preview, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);
    lv_obj_center(label_preview);

    char preview_text[16];
    snprintf(preview_text, sizeof(preview_text), "%02u:%02u", (unsigned)time.hour, (unsigned)time.min);
    lv_label_set_text(label_preview, preview_text);

    lv_obj_t *roller_container = lv_obj_create(window);
    lv_obj_add_style(roller_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(roller_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(roller_container, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_ver(roller_container, 2, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(roller_container, 10, LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(roller_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(roller_container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(roller_container, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(roller_container, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    roller_hour = lv_roller_create(roller_container);
    lv_roller_set_options(roller_hour, "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23",
                          LV_ROLLER_MODE_INFINITE);
    apply_roller_styles(roller_hour);
    lv_obj_set_width(roller_hour, 78);
    lv_roller_set_visible_row_count(roller_hour, 3);
    lv_obj_add_event_cb(roller_hour, roller_value_changed_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *colon_label = lv_label_create(roller_container);
    lv_label_set_text(colon_label, ":");
    lv_obj_set_style_text_font(colon_label, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(colon_label, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);

    roller_minute = lv_roller_create(roller_container);
    lv_roller_set_options(roller_minute, "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23\n24\n25\n26\n27\n28\n29\n30\n31\n32\n33\n34\n35\n36\n37\n38\n39\n40\n41\n42\n43\n44\n45\n46\n47\n48\n49\n50\n51\n52\n53\n54\n55\n56\n57\n58\n59",
                          LV_ROLLER_MODE_INFINITE);
    apply_roller_styles(roller_minute);
    lv_obj_set_width(roller_minute, 78);
    lv_roller_set_visible_row_count(roller_minute, 3);
    lv_obj_add_event_cb(roller_minute, roller_value_changed_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_roller_set_selected(roller_hour, time.hour, LV_ANIM_OFF);
    lv_roller_set_selected(roller_minute, time.min, LV_ANIM_OFF);
    update_time_preview();

    lv_obj_t *button_container = lv_obj_create(window);
    lv_obj_add_style(button_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(button_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(button_container, 2, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(button_container, 10, LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(button_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button_container, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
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

static void update_time_preview(void) {
    char text[16];
    snprintf(text, sizeof(text), "%02u:%02u",
             (unsigned)lv_roller_get_selected(roller_hour),
             (unsigned)lv_roller_get_selected(roller_minute));
    lv_label_set_text(label_preview, text);
}

static void roller_value_changed_event_cb(lv_event_t *e) {
    (void)e;
    update_time_preview();
}

static void apply_roller_styles(lv_obj_t *roller) {
    lv_obj_add_style(roller, &style_sel, LV_STATE_DEFAULT);
    lv_obj_add_style(roller, &style_roller_focus, LV_STATE_FOCUSED);
    lv_obj_add_style(roller, &style_roller_focus, LV_STATE_FOCUS_KEY);
    lv_obj_add_style(roller, &style_roller_edit, LV_STATE_EDITED);
    lv_obj_add_style(roller, &style_roller_selected, LV_PART_SELECTED | LV_STATE_DEFAULT);
}

static void apply_button_styles(lv_obj_t *btn, lv_obj_t *label, bool is_confirm) {
    lv_obj_set_style_radius(btn, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_opa(btn, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_width(btn, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(btn, 2, LV_STATE_FOCUS_KEY);

    if (is_confirm) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(btn, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_TEXT), LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_TEXT), LV_STATE_FOCUS_KEY);
        lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_ON_ACCENT), LV_STATE_DEFAULT);
    } else {
        lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(btn, 1, LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUS_KEY);
        lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    }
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
    lv_style_set_pad_all(&style_container, 4);

    lv_style_init(&style_sel);
    lv_style_set_bg_color(&style_sel, lv_color_hex(UI_COLOR_SURFACE_2));
    lv_style_set_bg_opa(&style_sel, LV_OPA_COVER);
    lv_style_set_border_width(&style_sel, 1);
    lv_style_set_border_color(&style_sel, lv_color_hex(UI_COLOR_DIVIDER));
    lv_style_set_border_opa(&style_sel, LV_OPA_COVER);
    lv_style_set_radius(&style_sel, UI_RADIUS_ROW);
    lv_style_set_text_color(&style_sel, lv_color_hex(UI_COLOR_TEXT_2));
    lv_style_set_text_font(&style_sel, &ui_font_mono_14);
    lv_style_set_text_line_space(&style_sel, 6);

    lv_style_init(&style_roller_focus);
    lv_style_set_border_width(&style_roller_focus, 2);
    lv_style_set_border_color(&style_roller_focus, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_border_opa(&style_roller_focus, LV_OPA_COVER);
    lv_style_set_outline_width(&style_roller_focus, 0);
    lv_style_set_outline_opa(&style_roller_focus, LV_OPA_TRANSP);

    lv_style_init(&style_roller_edit);
    lv_style_set_border_width(&style_roller_edit, 2);
    lv_style_set_border_color(&style_roller_edit, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_border_opa(&style_roller_edit, LV_OPA_COVER);
    lv_style_set_outline_width(&style_roller_edit, 2);
    lv_style_set_outline_pad(&style_roller_edit, 1);
    lv_style_set_outline_color(&style_roller_edit, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_outline_opa(&style_roller_edit, LV_OPA_COVER);

    lv_style_init(&style_roller_selected);
    lv_style_set_bg_color(&style_roller_selected, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_bg_opa(&style_roller_selected, LV_OPA_COVER);
    lv_style_set_text_color(&style_roller_selected, lv_color_hex(UI_COLOR_ON_ACCENT));
    lv_style_set_text_font(&style_roller_selected, &ui_font_mono_14);

    is_style_inited = true;
}

static void root_delete_event_cb(lv_event_t *e) {
    (void)e;
    if (group != NULL) {
        lv_group_delete(group);
        group = NULL;
    }
    roller_hour = NULL;
    roller_minute = NULL;
    label_preview = NULL;
    root = NULL;
}

static void cancel_event_cb(lv_event_t *e) {
    (void)e;
    extern lv_indev_t * indev;
    lv_indev_set_group(indev, last_group);
    lv_obj_delete(root);
}

static void confirm_event_cb(lv_event_t *e) {
    (void)e;
    uint8_t hour = (uint8_t)lv_roller_get_selected(roller_hour);
    uint8_t minute = (uint8_t)lv_roller_get_selected(roller_minute);

    rtc_set_time(hour, minute);

    lv_obj_t *parent = lv_obj_get_parent(root);
    lv_result_t res = lv_obj_send_event(parent, LV_EVENT_REFRESH, NULL);
    if (res != LV_RESULT_OK) {
        log_error("发送刷新事件失败\r\n");
    }

    extern lv_indev_t * indev;
    lv_indev_set_group(indev, last_group);
    lv_obj_delete(root);
}


static void anim_y_cb(void *var, int32_t v) {
    lv_obj_set_y(var, v);
}
