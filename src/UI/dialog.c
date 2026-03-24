#include "dialog.h"
#include "lvgl.h"
#include <stdbool.h>

static lv_obj_t* dialog;
static lv_group_t* group;
static lv_group_t* previous_group;

static lv_style_t style_dialog;
static lv_style_t style_title_layer;

static void init_styles();
static void dialog_delete_event_cb(lv_event_t * e);
static void button_click_cb(lv_event_t * e);


void confirm_dialog_show(const char *title, const char *message,  void (*confirm_cb)(void),  void (*cancel_cb)(void)) {
    if(dialog != NULL)return;

    init_styles();

    group = lv_group_create();
    extern lv_indev_t * indev;
    previous_group = lv_indev_get_group(indev);
    lv_indev_set_group(indev,  group);
    lv_group_set_default(group);

    dialog = lv_obj_create(lv_screen_active());
    lv_obj_null_on_delete(&dialog);
    lv_obj_add_style(dialog,  &style_dialog,  LV_STATE_DEFAULT);
    lv_obj_add_event_cb(dialog, dialog_delete_event_cb, LV_EVENT_DELETE, NULL);

    lv_obj_t* title_layer = lv_obj_create(dialog);
    lv_obj_set_scrollbar_mode(title_layer,  LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(title_layer,  &style_title_layer,  LV_STATE_DEFAULT);

    lv_obj_t* label_title = lv_label_create(title_layer);
    lv_obj_set_width(label_title,  lv_pct(100));
    lv_obj_set_style_text_color(label_title,  lv_color_hsv_to_rgb(90,  0,  100),  LV_STATE_DEFAULT);
    lv_obj_align(label_title, LV_ALIGN_LEFT_MID,  lv_pct(5),  0);
    lv_label_set_text(label_title,  title);
    lv_label_set_long_mode(label_title,  LV_LABEL_LONG_SCROLL);

    lv_obj_t* label_text = lv_label_create(dialog);
    lv_obj_set_align(label_text,  LV_ALIGN_CENTER);
    lv_obj_set_style_text_color(label_text,  lv_color_hsv_to_rgb(90,  0,  100),  LV_STATE_DEFAULT);
    lv_label_set_text(label_text,  message);

    lv_obj_t* button_row_container = lv_obj_create(dialog);
    lv_obj_set_style_align(button_row_container,  LV_ALIGN_BOTTOM_MID,  LV_STATE_DEFAULT);
    lv_obj_set_width(button_row_container,  lv_pct(100));
    lv_obj_set_height(button_row_container,  LV_SIZE_CONTENT);
    lv_obj_set_layout(button_row_container,  LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(button_row_container,  LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button_row_container,  LV_FLEX_ALIGN_SPACE_AROUND,  LV_FLEX_ALIGN_SPACE_AROUND,  LV_FLEX_ALIGN_SPACE_AROUND);

    lv_obj_t* button_confirm = lv_button_create(button_row_container);
    lv_obj_add_event_cb(button_confirm,  (lv_event_cb_t)button_click_cb,  LV_EVENT_CLICKED,  confirm_cb);
    lv_obj_t* label_confirm = lv_label_create(button_confirm);
    lv_label_set_text(label_confirm,  "confirm");

    lv_obj_t* button_cancel = lv_button_create(button_row_container);
    lv_obj_add_event_cb(button_cancel,  (lv_event_cb_t)button_click_cb,  LV_EVENT_CLICKED,  cancel_cb);
    lv_obj_t* label_cancel = lv_label_create(button_cancel);
    lv_label_set_text(label_cancel,  "cancel");

    
}

static void init_styles() {
    static bool styles_initialized = false;


    if(styles_initialized)return;


    static lv_color_t colors[2];
    colors[0] = lv_color_hsv_to_rgb(90,  74,  100);
    colors[1] = lv_color_hsv_to_rgb(90,  0,  10);

    const uint8_t fracs[2] = {19,20};

    static lv_grad_dsc_t grad;
    lv_gradient_init_stops(&grad,  colors,  NULL,  fracs,  2);
    lv_grad_linear_init(&grad,  lv_pct(0),  lv_pct(50),  lv_pct(100),  lv_pct(50),  LV_GRAD_EXTEND_PAD);

    lv_style_init(&style_dialog);
    lv_style_set_radius(&style_dialog,  10);
    lv_style_set_clip_corner(&style_dialog,  true);
    lv_style_set_border_width(&style_dialog,  0);
    lv_style_set_pad_all(&style_dialog,  0);
    lv_style_set_bg_color(&style_dialog,  lv_color_hsv_to_rgb(90,  0,  10));
    lv_style_set_align(&style_dialog,  LV_ALIGN_CENTER);
    lv_style_set_height(&style_dialog,  lv_pct(80));
    lv_style_set_width(&style_dialog,  lv_pct(80));

    lv_style_init(&style_title_layer);
    lv_style_set_radius(&style_title_layer,  0);
    lv_style_set_border_width(&style_title_layer,  0);
    lv_style_set_bg_grad(&style_title_layer,  &grad);
    lv_style_set_height(&style_title_layer,  LV_SIZE_CONTENT);
    lv_style_set_width(&style_title_layer,  lv_pct(100));
    lv_style_set_align(&style_title_layer,  LV_ALIGN_TOP_MID);

    styles_initialized = true;
}

static void dialog_delete_event_cb(lv_event_t * e) {
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  previous_group);
    lv_group_delete(group);
}

static void button_click_cb(lv_event_t * e) {
    void (*func)() = lv_event_get_user_data(e);

    if(func != NULL) {
        func();
    }

    lv_obj_delete(dialog);
}




