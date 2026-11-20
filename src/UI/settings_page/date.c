#include "lvgl.h"
#include "rtc.h"
#include "date.h"
#include "bezier3.h"
#include "i18n.h"
#include "ui_theme.h"
#include "log.h"
#include <stdio.h>
#include <stdbool.h>


static void init_styles();
static void apply_roller_styles(lv_obj_t *roller);
static void apply_button_styles(lv_obj_t *btn, lv_obj_t *label, bool is_confirm);
static void cancel_event_cb(lv_event_t * e);
static void confirm_event_cb(lv_event_t *e);
static void root_delete_event_cb(lv_event_t * e);
static void roller_value_changed_event_cb(lv_event_t * e);

static char* generate_day_options(uint8_t max_day, char *buffer, size_t buffer_size);
static bool is_leap_year(int year);
static uint8_t get_days_in_month(int year, int month);
static void update_day_options();
static void refresh_preview();

static void anim_y_cb(void * var, int32_t v);


static lv_obj_t *root;
static lv_obj_t * roller_year = NULL;
static lv_obj_t * roller_month = NULL;
static lv_obj_t * roller_day = NULL;
static lv_obj_t * label_preview = NULL;
static lv_group_t *group;
static lv_group_t *last_group = NULL;

static lv_style_t style_root;
static lv_style_t style_container;
static lv_style_t style_sel;
static lv_style_t style_roller_focus;
static lv_style_t style_roller_edit;
static lv_style_t style_roller_selected;



void show_setting_date_window(lv_obj_t *parent) {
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
    lv_obj_set_size(window, 276, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(window, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(window, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_radius(window, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(window, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(window, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(window, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(window, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(window, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(window, 14, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(window, 10, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(window, LV_SCROLLBAR_MODE_OFF);

    group = lv_group_create();
    lv_group_set_default(group);
    extern lv_indev_t * indev;
    last_group = lv_indev_get_group(indev);
    lv_indev_set_group(indev,  group);

    lv_obj_t *header_row = lv_obj_create(window);
    lv_obj_remove_style_all(header_row);
    lv_obj_set_size(header_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(header_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(header_row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(header_row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *label_title = lv_label_create(header_row);
    lv_label_set_text(label_title, i18n_get(I18N_STR_SETTINGS_DATE));
    lv_obj_set_style_text_font(label_title, LV_FONT_DEFAULT, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label_title, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);

    lv_obj_t *badge = lv_obj_create(header_row);
    lv_obj_set_size(badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(badge, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(badge, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(badge, UI_RADIUS_CHIP, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(badge, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(badge, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_pad_hor(badge, 8, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_ver(badge, 2, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(badge, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(badge, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    label_preview = lv_label_create(badge);
    lv_label_set_text(label_preview, "");
    lv_obj_set_style_text_font(label_preview, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(label_preview, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);

    lv_obj_t *date_container = lv_obj_create(window);
    lv_obj_set_size(date_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(date_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(date_container, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(date_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_hor(date_container, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_ver(date_container, 2, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(date_container, LV_SCROLLBAR_MODE_OFF);

    roller_year = lv_roller_create(date_container);
    lv_roller_set_options(roller_year, "2000\n2001\n2002\n2003\n2004\n2005\n2006\n2007\n2008\n2009\n2010\n2011\n2012\n2013\n2014\n2015\n2016\n2017\n2018\n2019\n2020\n2021\n2022\n2023\n2024\n2025\n2026\n2027\n2028\n2029\n2030\n2031\n2032\n2033\n2034\n2035\n2036\n2037\n2038\n2039\n2040\n2041\n2042\n2043\n2044\n2045\n2046\n2047\n2048\n2049\n2050\n2051\n2052\n2053\n2054\n2055\n2056\n2057\n2058\n2059\n2060\n2061\n2062\n2063\n2064\n2065\n2066\n2067\n2068\n2069\n2070\n2071\n2072\n2073\n2074\n2075\n2076\n2077\n2078\n2079\n2080\n2081\n2082\n2083\n2084\n2085\n2086\n2087\n2088\n2089\n2090\n2091\n2092\n2093\n2094\n2095\n2096\n2097\n2098\n2099",
                            LV_ROLLER_MODE_INFINITE);
    apply_roller_styles(roller_year);
    lv_roller_set_visible_row_count(roller_year, 3);
    lv_obj_set_width(roller_year, 84);
    lv_obj_add_event_cb(roller_year, roller_value_changed_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *sep_year = lv_label_create(date_container);
    lv_label_set_text(sep_year, "-");
    lv_obj_set_style_text_font(sep_year, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(sep_year, lv_color_hex(UI_COLOR_TEXT_3), LV_STATE_DEFAULT);

    roller_month = lv_roller_create(date_container);
    lv_roller_set_options(roller_month, "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12", LV_ROLLER_MODE_INFINITE);
    apply_roller_styles(roller_month);
    lv_roller_set_visible_row_count(roller_month, 3);
    lv_obj_set_width(roller_month, 66);
    lv_obj_add_event_cb(roller_month, roller_value_changed_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *sep_month = lv_label_create(date_container);
    lv_label_set_text(sep_month, "-");
    lv_obj_set_style_text_font(sep_month, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(sep_month, lv_color_hex(UI_COLOR_TEXT_3), LV_STATE_DEFAULT);

    roller_day = lv_roller_create(date_container);
    lv_roller_set_options(roller_day, "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23\n24\n25\n26\n27\n28\n29\n30\n31", LV_ROLLER_MODE_INFINITE);
    apply_roller_styles(roller_day);
    lv_roller_set_visible_row_count(roller_day, 3);
    lv_obj_set_width(roller_day, 66);
    lv_obj_add_event_cb(roller_day, roller_value_changed_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    rtc_time_t time = rtc_get_time();
    lv_roller_set_selected(roller_year, time.year, LV_ANIM_OFF);
    lv_roller_set_selected(roller_month, time.month > 0 ? time.month - 1 : 0, LV_ANIM_OFF);
    update_day_options();

    uint8_t max_days = get_days_in_month(time.year + 2000, time.month);
    uint16_t day_idx = time.day > 0 ? time.day - 1 : 0;
    if (day_idx >= max_days) day_idx = max_days - 1;
    lv_roller_set_selected(roller_day, day_idx, LV_ANIM_OFF);
    refresh_preview();

    lv_obj_t *button_container = lv_obj_create(window);
    lv_obj_set_size(button_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(button_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button_container, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(button_container, &style_container, LV_STATE_DEFAULT);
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
    lv_anim_set_var(&a,  window );
    lv_anim_set_values(&a,  240,  0);
    lv_anim_set_duration(&a, 500);
    lv_anim_set_delay(&a, 100);
    anim_path_bezier3_create(&a, 0,1600,300,1024);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_y_cb);
    lv_anim_start(&a);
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

static void init_styles() {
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

static void root_delete_event_cb(lv_event_t * e) {
    (void)e;
    if (group != NULL) {
        lv_group_delete(group);
        group = NULL;
    }
    label_preview = NULL;
    root = NULL;
}

static void cancel_event_cb(lv_event_t * e) {
    (void)e;
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  last_group);
    lv_obj_delete(root);
}

static void confirm_event_cb(lv_event_t *e) {
    (void)e;
    uint16_t year = lv_roller_get_selected(roller_year);
    uint16_t month = lv_roller_get_selected(roller_month) + 1;
    uint16_t day = lv_roller_get_selected(roller_day) + 1;

    rtc_set_date(year, month, day);

    lv_obj_t *parent = lv_obj_get_parent(root);
    lv_result_t res = lv_obj_send_event(parent, LV_EVENT_REFRESH, NULL);
    if(res != LV_RESULT_OK) {
        log_error("发送刷新事件失败\r\n");
    }

    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  last_group);
    lv_obj_delete(root);
}


static char* generate_day_options(uint8_t max_day, char *buffer, size_t buffer_size) {
    size_t offset = 0;
    for (uint8_t i = 1; i <= max_day; i++) {
        int len = snprintf(buffer + offset, buffer_size - offset, "%02d\n", i);
        offset += len;
        if (offset >= buffer_size - 1) break;
    }
    // 移除最后一个换行符
    if (offset > 0) {
        buffer[offset - 1] = '\0';
    }
    return buffer;
}

static bool is_leap_year(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static uint8_t get_days_in_month(int year, int month) {
    static const uint8_t days_in_month[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    
    if (month < 1 || month > 12) {
        return 31;
    }
    
    // 2月需要判断闰年
    if (month == 2 && is_leap_year(year)) {
        return 29;
    }
    
    return days_in_month[month - 1];
}

static void update_day_options() {
    uint16_t year = lv_roller_get_selected(roller_year) + 2000;
    uint16_t month = lv_roller_get_selected(roller_month) + 1;
    
    uint8_t max_days = get_days_in_month(year, month);

    static char day_options[200];  
    generate_day_options(max_days, day_options, sizeof(day_options));

    uint16_t old_day_idx = lv_roller_get_selected(roller_day);
    lv_roller_set_options(roller_day, day_options, LV_ROLLER_MODE_INFINITE);
    if (old_day_idx >= max_days) {
        old_day_idx = max_days - 1;
    }
    lv_roller_set_selected(roller_day, old_day_idx, LV_ANIM_OFF);
}

static void refresh_preview() {
    if (label_preview == NULL) return;

    uint16_t year = lv_roller_get_selected(roller_year);
    uint16_t month = lv_roller_get_selected(roller_month) + 1;
    uint16_t day = lv_roller_get_selected(roller_day) + 1;

    char buffer[16];
    snprintf(buffer, sizeof(buffer), "20%02u.%02u.%02u", (unsigned)year, (unsigned)month, (unsigned)day);
    lv_label_set_text(label_preview, buffer);
}

static void roller_value_changed_event_cb(lv_event_t * e) {
    lv_obj_t * roller = lv_event_get_target(e);
    
    // 当年或月改变时，更新日的选项
    if (roller == roller_year || roller == roller_month) {
        update_day_options();
    }

    refresh_preview();
}


static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}
