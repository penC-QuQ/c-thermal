#include "lvgl.h"
#include "bezier3.h"
#include "card_list.h"
#include "settings_page.h"
#include "settings.h"
#include "i18n.h"
#include "ui_theme.h"


static void back_btn_event_cb(lv_event_t * e);
static void layer_delete_event_cb(lv_event_t * e);
static void refresh_list_item_status_text();

static void anim_y_cb(void * var, int32_t v);

static void max_switch_event_handler(lv_event_t * e);
static void min_switch_event_handler(lv_event_t * e);
static void center_switch_event_handler(lv_event_t * e);
static void histogram_switch_event_handler(lv_event_t * e);



static lv_obj_t *layer;
static lv_group_t *layer_group;

static lv_obj_t *list_item_back, *list_item_max, *list_item_min, *list_item_center, *list_item_histogram;

void create_thermal_overlay() {
    lv_obj_t *root;
    lv_obj_t *card;

    layer = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(layer, lv_color_hex(UI_COLOR_BG), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_add_event_cb(layer, layer_delete_event_cb, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(layer, refresh_list_item_status_text, LV_EVENT_REFRESH, NULL);

    layer_group = lv_group_create();
    lv_group_set_default(layer_group);
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  layer_group);

    root = lv_obj_create(layer);
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(root, lv_color_hex(UI_COLOR_BG), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(root, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(root, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_hor(root, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_top(root, 4, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_bottom(root, 12, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(root, 4, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(root, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_y(root, LV_SCROLL_SNAP_NONE);

    list_item_back = create_page_header(root, i18n_get(I18N_STR_SETTINGS_OVERLAY), NULL, back_btn_event_cb);

    card = create_card(root);
    list_item_max = create_list_item(card, i18n_get(I18N_STR_OVERLAY_MAX), NULL, LIST_ITEM_MODE_SWITCH, max_switch_event_handler); 
    list_item_min = create_list_item(card, i18n_get(I18N_STR_OVERLAY_MIN), NULL, LIST_ITEM_MODE_SWITCH, min_switch_event_handler);
    list_item_center = create_list_item(card, i18n_get(I18N_STR_OVERLAY_CENTER), NULL, LIST_ITEM_MODE_SWITCH, center_switch_event_handler);

    card = create_card(root);
    list_item_histogram = create_list_item(card, i18n_get(I18N_STR_OVERLAY_HISTOGRAM), NULL, LIST_ITEM_MODE_SWITCH, histogram_switch_event_handler); 

    refresh_list_item_status_text();

    list_item_sync_focus_view(layer_group);

    lv_screen_load_anim(layer,  LV_SCR_LOAD_ANIM_NONE,  0,  0,  true);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  layer);
    lv_anim_set_values(&a,  -240,  0);
    lv_anim_set_duration(&a, 500);
    anim_path_bezier3_create(&a,  0,1024,0,1024);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_y_cb);
    lv_anim_start(&a);
}

static void layer_delete_event_cb(lv_event_t * e) {
    (void)e;
    lv_group_delete(layer_group);
}

static void back_btn_event_cb(lv_event_t * e)
{
    (void)e;
    create_settings();
}


static void refresh_list_item_status_text() {
    list_item_set_text(list_item_back, i18n_get(I18N_STR_SETTINGS_OVERLAY));
    list_item_set_text(list_item_max, i18n_get(I18N_STR_OVERLAY_MAX));
    list_item_set_text(list_item_min, i18n_get(I18N_STR_OVERLAY_MIN));
    list_item_set_text(list_item_center, i18n_get(I18N_STR_OVERLAY_CENTER));
    list_item_set_text(list_item_histogram, i18n_get(I18N_STR_OVERLAY_HISTOGRAM));

    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX) == SETTINGS_SWITCH_STATE_ON){
        list_item_set_switch_state(list_item_max, true);
    } else {
        list_item_set_switch_state(list_item_max, false);
    }

    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN) == SETTINGS_SWITCH_STATE_ON){
        list_item_set_switch_state(list_item_min, true);
    } else {
        list_item_set_switch_state(list_item_min, false);
    }

    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER) == SETTINGS_SWITCH_STATE_ON){
        list_item_set_switch_state(list_item_center, true);
    } else {
        list_item_set_switch_state(list_item_center, false);
    }

    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM) == SETTINGS_SWITCH_STATE_ON){
        list_item_set_switch_state(list_item_histogram, true);
    } else {
        list_item_set_switch_state(list_item_histogram, false);
    }
    
}


static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}

static void max_switch_event_handler(lv_event_t * e)
{
    lv_obj_t *obj = (lv_obj_t*)lv_event_get_target(e);
    bool state = list_item_get_switch_state(obj);
    if(state == true){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX,  (settings_u32_t)SETTINGS_SWITCH_STATE_ON);
    }else if(state == false){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX,  (settings_u32_t)SETTINGS_SWITCH_STATE_OFF);
    }else{
        log_warning("未知状态[%d]\r\n",  state);
    }
}

static void min_switch_event_handler(lv_event_t * e)
{
    lv_obj_t *obj = (lv_obj_t*)lv_event_get_target(e);
    bool state = list_item_get_switch_state(obj);
    if(state == true){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN,  (settings_u32_t)SETTINGS_SWITCH_STATE_ON);
    }else if(state == false){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN,  (settings_u32_t)SETTINGS_SWITCH_STATE_OFF);
    }else{
        log_warning("未知状态[%d]\r\n",  state);
    }
}

static void center_switch_event_handler(lv_event_t * e)
{
    lv_obj_t *obj = (lv_obj_t*)lv_event_get_target(e);
    bool state = list_item_get_switch_state(obj);
    if(state == true){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER,  (settings_u32_t)SETTINGS_SWITCH_STATE_ON);
    }else if(state == false){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER,  (settings_u32_t)SETTINGS_SWITCH_STATE_OFF);
    }else{
        log_warning("未知状态[%d]\r\n",  state);
    }
}

static void histogram_switch_event_handler(lv_event_t * e) {
    lv_obj_t *obj = (lv_obj_t*)lv_event_get_target(e);
    bool state = list_item_get_switch_state(obj);
    if(state == true){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM,  (settings_u32_t)SETTINGS_SWITCH_STATE_ON);
    }else if(state == false){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM,  (settings_u32_t)SETTINGS_SWITCH_STATE_OFF);
    }else{
        log_warning("未知状态[%d]\r\n",  state);
    }
}
