#include "dialog.h"
#include "lvgl.h"
#include "i18n.h"
#include "ui_theme.h"
#include <stdbool.h>

static lv_obj_t* root;
static lv_obj_t* button;
static lv_obj_t* label;
static lv_group_t* group;
static lv_group_t* previous_group;

static lv_style_t style_root;
static lv_style_t style_container;

#ifndef LV_ATTRIBUTE_MEM_ALIGN
#define LV_ATTRIBUTE_MEM_ALIGN
#endif

#ifndef LV_ATTRIBUTE_LARGE_CONST
#define LV_ATTRIBUTE_LARGE_CONST
#endif

static const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST uint8_t icon_dialog_warn_map[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x83, 0x90, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0xff, 0xff, 0x2b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xb5, 0xc8, 0xbe, 0xc1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x37, 0xff, 0x25, 0x17, 0xff, 0x42, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xd1, 0xad, 0x2f, 0x34, 0xa2, 0xda, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x53, 0xff, 0x12, 0xa7, 0xc3, 0x0e, 0xff, 0x5d, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xe7, 0x9c, 0x00, 0x9e, 0xc2, 0x00, 0x92, 0xed, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x71, 0xfc, 0x14, 0x00, 0xb2, 0xcd, 0x00, 0x0f, 0xf8, 0x79, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x0e, 0xf8, 0x79, 0x00, 0x00, 0x2a, 0x2f, 0x00, 0x00, 0x71, 0xfc, 0x11, 0x00, 0x00,
    0x00, 0x00, 0x93, 0xec, 0x00, 0x00, 0x00, 0x72, 0x72, 0x00, 0x00, 0x00, 0xe8, 0x98, 0x00, 0x00,
    0x00, 0x1f, 0xff, 0x56, 0x00, 0x00, 0x00, 0xb0, 0xb0, 0x00, 0x00, 0x00, 0x52, 0xff, 0x21, 0x00,
    0x00, 0xab, 0xd1, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xcf, 0xad, 0x00,
    0x32, 0xff, 0xfc, 0xf3, 0xf3, 0xf3, 0xf3, 0xf3, 0xf3, 0xf3, 0xf3, 0xf3, 0xf3, 0xfc, 0xff, 0x32,
    0x10, 0x51, 0x53, 0x56, 0x56, 0x56, 0x56, 0x56, 0x56, 0x56, 0x56, 0x56, 0x56, 0x53, 0x51, 0x10,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_dialog_warn = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 16,
    .header.h = 16,
    .header.stride = 16,
    .data_size = sizeof(icon_dialog_warn_map),
    .data = icon_dialog_warn_map,
};

static void init_styles();
static void apply_button_styles(lv_obj_t *btn, lv_obj_t *lbl, bool is_danger);
static void dialog_delete_event_cb(lv_event_t * e);
static void button_click_cb(lv_event_t * e);


void confirm_dialog_show(const char *title, const char *message,  void (*confirm_cb)(void),  void (*cancel_cb)(void)) {
    if(root != NULL)return;

    init_styles();

    group = lv_group_create();
    extern lv_indev_t * indev;
    previous_group = lv_indev_get_group(indev);
    lv_indev_set_group(indev,  group);
    lv_group_set_default(group);

    /* 挂到顶层图层：遮罩要能盖住常驻在顶层状态栏上 */
    root = lv_obj_create(lv_layer_top());
    lv_obj_null_on_delete(&root);
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_remove_style_all(root);
    lv_obj_add_style(root, &style_root, LV_STATE_DEFAULT);
    lv_obj_add_event_cb(root, dialog_delete_event_cb, LV_EVENT_DELETE, NULL);

    lv_obj_t *window = lv_obj_create(root);
    lv_obj_align(window, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_flex_flow(window,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(window,  LV_FLEX_ALIGN_SPACE_EVENLY,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(window, lv_pct(82), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(window, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(window, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(window, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(window, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(window, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(window, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(window, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(window, 12, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(window, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *text_container = lv_obj_create(window);
    lv_obj_align(text_container, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_flex_flow(text_container,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(text_container,  LV_FLEX_ALIGN_START,  LV_FLEX_ALIGN_START,  LV_FLEX_ALIGN_START);
    lv_obj_add_style(text_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(text_container, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(text_container, 8, LV_STATE_DEFAULT);
    lv_obj_set_size(text_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollbar_mode(text_container, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *title_row = lv_obj_create(text_container);
    lv_obj_remove_style_all(title_row);
    lv_obj_set_size(title_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(title_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(title_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(title_row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(title_row, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t* label_title = lv_label_create(title_row);
    lv_label_set_text(label_title,  title);
    lv_obj_set_style_text_color(label_title, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    lv_obj_set_flex_grow(label_title, 1);
    lv_obj_set_style_pad_right(label_title, 8, LV_STATE_DEFAULT);

    lv_obj_t *warn_icon = lv_image_create(title_row);
    lv_image_set_src(warn_icon, &icon_dialog_warn);
    lv_obj_set_style_image_recolor(warn_icon, lv_color_hex(UI_COLOR_HOT), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(warn_icon, LV_OPA_COVER, LV_STATE_DEFAULT);

    lv_obj_t* label_text = lv_label_create(text_container);
    lv_obj_set_width(label_text,  lv_pct(100));
    lv_label_set_text(label_text,  message);
    lv_obj_set_style_text_color(label_text, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);

    lv_obj_t *button_container = lv_obj_create(window);
    lv_obj_align(button_container, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_flex_flow(button_container,  LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button_container,  LV_FLEX_ALIGN_SPACE_BETWEEN,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(button_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(button_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(button_container, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(button_container, 2, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(button_container, 10, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(button_container, LV_SCROLLBAR_MODE_OFF);

    button = lv_button_create(button_container);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 32);
    lv_obj_add_event_cb(button, button_click_cb, LV_EVENT_CLICKED, cancel_cb);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CANCEL));
    lv_obj_center(label);
    apply_button_styles(button, label, false);

    button = lv_button_create(button_container);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 32);
    lv_obj_add_event_cb(button, button_click_cb, LV_EVENT_CLICKED, confirm_cb);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CONFIRM));
    lv_obj_center(label);
    apply_button_styles(button, label, true);

    
}

static void apply_button_styles(lv_obj_t *btn, lv_obj_t *lbl, bool is_danger) {
    lv_obj_set_style_radius(btn, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_opa(btn, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_border_width(btn, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(btn, 2, LV_STATE_FOCUS_KEY);

    if (is_danger) {
        lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COLOR_HOT), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(btn, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_TEXT), LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_TEXT), LV_STATE_FOCUS_KEY);
        lv_obj_set_style_text_color(lbl, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    } else {
        lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(btn, 1, LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUSED);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_FOCUS_KEY);
        lv_obj_set_style_text_color(lbl, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    }
}

static void init_styles() {
    static bool styles_initialized = false;


    if(styles_initialized)return;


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

    styles_initialized = true;
}

static void dialog_delete_event_cb(lv_event_t * e) {
    (void)e;
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  previous_group);
    lv_group_delete(group);
}

static void button_click_cb(lv_event_t * e) {
    void (*func)() = lv_event_get_user_data(e);

    if(func != NULL) {
        func();
    }

    lv_obj_delete(root);
}




