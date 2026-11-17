#include "lvgl.h"
#include "rtc.h"
#include "bezier3.h"
#include "i18n.h"


static void init_styles();
static void cancel_event_cb(lv_event_t * e);
static void confirm_event_cb(lv_event_t *e);
static void root_delete_event_cb(lv_event_t * e);

static void anim_y_cb(void * var, int32_t v);


static lv_obj_t *root;
static lv_obj_t * roller_hour = NULL;
static lv_obj_t * roller_minute = NULL;
static lv_group_t *group;
static lv_group_t *last_group = NULL;

static lv_style_t style_root;
static lv_style_t style_container;
static lv_style_t style_sel;



void show_setting_time_window(lv_obj_t *parent) {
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
    lv_obj_set_size(window, lv_pct(70), lv_pct(80));
    lv_obj_set_style_radius(window, 20, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(window, lv_color_hsv_to_rgb(0,0,90), LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(window, LV_SCROLLBAR_MODE_OFF);

    group = lv_group_create();
    lv_group_set_default(group);
    extern lv_indev_t * indev;
    last_group = lv_indev_get_group(indev);
    lv_indev_set_group(indev,  group);

    lv_obj_t *date_container = lv_obj_create(window);
    lv_obj_align(date_container, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_flex_flow(date_container,  LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(date_container,  LV_FLEX_ALIGN_SPACE_EVENLY,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(date_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(date_container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollbar_mode(date_container, LV_SCROLLBAR_MODE_OFF);

    roller_hour = lv_roller_create(date_container);
    lv_roller_set_options(roller_hour, "0\n1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23", 
                            LV_ROLLER_MODE_INFINITE);
    lv_roller_set_visible_row_count(roller_hour, 2);
    lv_obj_center(roller_hour);
    lv_obj_add_style(roller_hour, &style_sel, LV_STATE_DEFAULT);

    roller_minute = lv_roller_create(date_container);
    lv_roller_set_options(roller_minute, "0\n1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23\n24\n25\n26\n27\n28\n29\n30\n31\n32\n33\n34\n35\n36\n37\n38\n39\n40\n41\n42\n43\n44\n45\n46\n47\n48\n49\n50\n51\n52\n53\n54\n55\n56\n57\n58\n59",
                            LV_ROLLER_MODE_INFINITE);
    lv_roller_set_visible_row_count(roller_minute, 2);
    lv_obj_center(roller_minute);
    lv_obj_add_style(roller_minute, &style_sel, LV_STATE_DEFAULT);

    rtc_time_t time = rtc_get_time();
    lv_roller_set_selected(roller_hour, time.hour, LV_ANIM_ON);
    lv_roller_set_selected(roller_minute, time.min, LV_ANIM_ON);

    lv_obj_t *button_container = lv_obj_create(window);
    lv_obj_align(button_container, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_flex_flow(button_container,  LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button_container,  LV_FLEX_ALIGN_SPACE_EVENLY,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(button_container, &style_container, LV_STATE_DEFAULT);
    lv_obj_set_size(button_container, lv_pct(105), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(button_container, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(button_container, 5, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(button_container, LV_SCROLLBAR_MODE_OFF);

    button = lv_button_create(button_container);
    lv_obj_set_style_radius(button, 20, LV_ALIGN_DEFAULT);
    lv_obj_set_style_shadow_opa(button, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hsv_to_rgb(0,0,80), LV_STATE_DEFAULT);
    lv_obj_add_event_cb(button, cancel_event_cb, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CANCEL));

    button = lv_button_create(button_container);
    lv_obj_set_style_radius(button, 20, LV_ALIGN_DEFAULT);
    lv_obj_set_style_shadow_opa(button, LV_OPA_0, LV_STATE_DEFAULT);
    lv_obj_add_event_cb(button, confirm_event_cb, LV_EVENT_CLICKED, NULL);
    label = lv_label_create(button);
    lv_label_set_text(label, i18n_get(I18N_STR_CONFIRM));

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



static void init_styles() {
    static bool is_style_inited = false;

    if (is_style_inited) return;
    
    lv_style_init(&style_root);
    lv_style_set_bg_color(&style_root, lv_color_hsv_to_rgb(0,0,0));
    lv_style_set_bg_opa(&style_root, LV_OPA_40);
    lv_style_set_size(&style_root, lv_pct(100), lv_pct(100));

    lv_style_init(&style_container);
    lv_style_set_radius(&style_container, 20);
    lv_style_set_bg_color(&style_container, lv_color_hsv_to_rgb(0,0,100));
    lv_style_set_border_opa(&style_container, LV_OPA_0);

    lv_style_init(&style_sel);
    lv_style_set_border_opa(&style_sel, LV_OPA_0);
    
    is_style_inited = true;
}

static void root_delete_event_cb(lv_event_t * e) {
    (void)e;
    if (group != NULL) {
        lv_group_delete(group);
        group = NULL;
    }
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
    uint16_t hour = lv_roller_get_selected(roller_hour);
    uint16_t minute = lv_roller_get_selected(roller_minute);

    rtc_set_time(hour, minute);

    lv_obj_t *parent = lv_obj_get_parent(root);
    lv_result_t res = lv_obj_send_event(parent, LV_EVENT_REFRESH, NULL);
    if(res != LV_RESULT_OK) {
        log_error("发送刷新事件失败\r\n");
    }

    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  last_group);
    lv_obj_delete(root);
}


static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}
