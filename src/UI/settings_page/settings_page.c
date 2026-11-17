#include "lvgl.h"
#include "settings.h"
#include "bezier3.h"
#include "snackbar.h"
#include "date.h"
#include "time.h"
#include "brightness.h"
#include "rtc.h"
#include "card_list.h"
#include "dropdown_select.h"
#include "MLX90640_API.h"
#include "thermal_page.h"
#include "thermal_overlay.h"
#include "gradient.h"
#include "dialog.h"


static void layer_delete_event_cb(lv_event_t * e);
static void refresh_list_item_status_text();
static void back_btn_event_cb(lv_event_t * e);
static void thermal_overlay_btn_event_cb(lv_event_t * e);
static void style_btn_event_cb(lv_event_t *e);
static void fps_btn_event_cb(lv_event_t *e);
static void brightness_btn_event_cb(lv_event_t *e);
static void date_btn_event_cb(lv_event_t *e);
static void time_btn_event_cb(lv_event_t *e);
static void reset_btn_event_cb(lv_event_t *e);

static void anim_y_cb(void * var, int32_t v);



static lv_obj_t *layer;
static lv_group_t *layer_group;

static lv_obj_t *list_item_back, *list_item_thermal_overlay, *list_item_style, *list_item_fps, *list_item_brightness, *list_item_time, *list_item_date;

void create_settings()
{
    lv_obj_t *root;
    lv_obj_t *card;

    layer = lv_obj_create(NULL);
    lv_obj_add_event_cb(layer, layer_delete_event_cb, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(layer, refresh_list_item_status_text, LV_EVENT_REFRESH, NULL);

    layer_group = lv_group_create();
    lv_group_set_default(layer_group);
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  layer_group);

    root = lv_obj_create(layer);
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_bg_color(root, lv_color_hsv_to_rgb(0,0,90), LV_STATE_DEFAULT);
    lv_obj_set_scroll_snap_y(root, LV_SCROLL_SNAP_CENTER);

    card = create_card(root);
    list_item_back = create_list_item(card, "Back", NULL, LIST_ITEM_MODE_PLAIN, back_btn_event_cb); 

    card = create_card(root);
    list_item_thermal_overlay = create_list_item(card, "Overlay", NULL, LIST_ITEM_MODE_ARROW, thermal_overlay_btn_event_cb); 
    list_item_style = create_list_item(card, "Style", "Iron", LIST_ITEM_MODE_ARROW, style_btn_event_cb);
    list_item_fps = create_list_item(card, "FPS", "8", LIST_ITEM_MODE_ARROW, fps_btn_event_cb);

    card = create_card(root);
    list_item_brightness = create_list_item(card, "Brightness", "50%", LIST_ITEM_MODE_ARROW, brightness_btn_event_cb);
    list_item_time = create_list_item(card, "Time", "12:00", LIST_ITEM_MODE_ARROW, time_btn_event_cb);
    list_item_date = create_list_item(card, "Date", "2026.03.01", LIST_ITEM_MODE_ARROW,  date_btn_event_cb);

    card = create_card(root);
    create_list_item(card, "Reset", NULL, LIST_ITEM_MODE_PLAIN, reset_btn_event_cb);

    refresh_list_item_status_text();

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
    create_task_thermal_UI();
}

static void thermal_overlay_btn_event_cb(lv_event_t * e) {
    (void)e;
    create_thermal_overlay();
}


static const char * const style_options = "Iron\nRainbow\nWhite Hot\nBlack Hot";
static const char * const fps_options   = "0.5\n1\n2\n4\n8\n16\n32\n64";

static void on_style_selected(uint32_t index, const char *text) {
    log_info("设置热成像显示风格 [%s]\r\n", text);
    settings_set_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE, (settings_u32_t)index);
    list_item_set_status_text(list_item_style, text);
}

static void style_btn_event_cb(lv_event_t *e) {
    lv_obj_t *parent = lv_event_get_target_obj(e);
    uint32_t cur = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);
    dropdown_select_show(parent, style_options, cur, on_style_selected);
}

static void brightness_btn_event_cb(lv_event_t *e) {
    (void)e;
    show_setting_brightness_window(layer);
}

static void date_btn_event_cb(lv_event_t *e) {
    (void)e;
    show_setting_date_window(layer);
}

static void time_btn_event_cb(lv_event_t *e) {
    (void)e;
    show_setting_time_window(layer);
}



static void reset_btn_dialog_confirm_cb() {
    settings_reset();
    __NVIC_SystemReset();
}

static void reset_btn_event_cb(lv_event_t *e) {
    (void)e;
    confirm_dialog_show("Reset Settings?", "Your current preferences will be permanently erased and restored to factory defaults.", reset_btn_dialog_confirm_cb, NULL);
}

static int32_t mlx90640_set_fps_with_retry(uint8_t fps_index) {
    int32_t err = -1;
    uint8_t retry_count;

    for(retry_count=1;  retry_count<=10;  retry_count++){
        err = MLX90640_SetRefreshRate(0x66, (settings_u32_t)fps_index);
        if(err == 0) return 0;
        log_error("MLX90640_SetRefreshRate failed, err: %d, retry count: %d/10\r\n", err, retry_count);
    }

    return err;
}

static void on_fps_selected(uint32_t index, const char *text) {
    if(mlx90640_set_fps_with_retry((uint8_t)index) != 0) {
        log_error("尝试 10 次后仍无法设置刷新率\r\n");
        snackbar_show("Failed to set sensor FPS!",  500);
    }

    log_info("设置刷新率 [%s]\r\n", text);
    settings_set_config(SETTINGS_CONFIG_U32_FPS, (settings_u32_t)index);
    list_item_set_status_text(list_item_fps, text);
}

static void fps_btn_event_cb(lv_event_t *e) {
    lv_obj_t *parent = lv_event_get_target_obj(e);
    uint32_t cur = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_FPS);
    dropdown_select_show(parent, fps_options, cur, on_fps_selected);
}

static const char * const style_names[] = {"Iron", "Rainbow", "White Hot", "Black Hot"};
static const char * const fps_names[]   = {"0.5", "1", "2", "4", "8", "16", "32", "64"};

static void refresh_list_item_status_text() {
    rtc_time_t time = rtc_get_time();
    char buffer[12] = {0};
    snprintf(buffer, sizeof(buffer), "%02d:%02d", time.hour, time.min);
    list_item_set_status_text(list_item_time, buffer);

    snprintf(buffer, sizeof(buffer), "20%02d.%02d.%02d", time.year, time.month, time.day);
    list_item_set_status_text(list_item_date, buffer);

    /* 刷新 Style 状态文本 */
    uint32_t style_idx = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);
    if(style_idx < sizeof(style_names)/sizeof(style_names[0])) {
        list_item_set_status_text(list_item_style, style_names[style_idx]);
    }

    /* 刷新 FPS 状态文本 */
    uint32_t fps_idx = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_FPS);
    if(fps_idx < sizeof(fps_names)/sizeof(fps_names[0])) {
        list_item_set_status_text(list_item_fps, fps_names[fps_idx]);
    }

    /* 刷新 Brightness 状态文本 */
    uint32_t brightness = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_BRIGHTNESS);
    snprintf(buffer, sizeof(buffer), "%lu%%", (unsigned long)((brightness + 5U) / 10U));
    list_item_set_status_text(list_item_brightness, buffer);
}


static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}

lv_group_t* get_settings_layer_group() {
    return layer_group;
}

