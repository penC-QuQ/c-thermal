#include "dialog.h"
#include "lvgl.h"
#include "i18n.h"
#include <stdbool.h>

static lv_obj_t* root;
static lv_obj_t* button;
static lv_obj_t* label;
static lv_group_t* group;
static lv_group_t* previous_group;

static lv_style_t style_root;
static lv_style_t style_container;

static void init_styles();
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
    lv_obj_set_size(window, lv_pct(70), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(window, 20, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(window, lv_color_hsv_to_rgb(0,0,90), LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(window, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t *text_container = lv_obj_create(window);
    lv_obj_align(text_container, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_flex_flow(text_container,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(text_container,  LV_FLEX_ALIGN_SPACE_EVENLY,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(text_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(text_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollbar_mode(text_container, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t* label_title = lv_label_create(text_container);
    lv_label_set_text(label_title,  title);

    lv_obj_t* label_text = lv_label_create(text_container);
    lv_obj_set_width(label_text,  lv_pct(100));
    lv_label_set_text(label_text,  message);

    lv_obj_t *button_container = lv_obj_create(window);
    lv_obj_align(button_container, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_flex_flow(button_container,  LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button_container,  LV_FLEX_ALIGN_SPACE_EVENLY,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(button_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(button_container, lv_pct(105), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(button_container, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(button_container, 3, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(button_container, LV_SCROLLBAR_MODE_OFF);

    button = lv_button_create(button_container);
    lv_obj_set_style_radius(button, 20, LV_ALIGN_DEFAULT);
    lv_obj_set_style_shadow_opa(button, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hsv_to_rgb(0,0,80), LV_STATE_DEFAULT);
    lv_obj_add_event_cb(button, button_click_cb, LV_EVENT_CLICKED, cancel_cb);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CANCEL));

    button = lv_button_create(button_container);
    lv_obj_set_style_radius(button, 20, LV_ALIGN_DEFAULT);
    lv_obj_set_style_shadow_opa(button, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_add_event_cb(button, button_click_cb, LV_EVENT_CLICKED, confirm_cb);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CONFIRM));

    
}

static void init_styles() {
    static bool styles_initialized = false;


    if(styles_initialized)return;


    lv_style_init(&style_root);
    lv_style_set_bg_color(&style_root, lv_color_hsv_to_rgb(0,0,0));
    lv_style_set_bg_opa(&style_root, LV_OPA_40);
    lv_style_set_size(&style_root, lv_pct(100), lv_pct(100));

    lv_style_init(&style_container);
    lv_style_set_radius(&style_container, 20);
    lv_style_set_bg_color(&style_container, lv_color_hsv_to_rgb(0,0,100));
    lv_style_set_border_opa(&style_container, LV_OPA_0);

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




