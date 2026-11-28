#include "lvgl.h"
#include "settings.h"
#include "boot_flag.h"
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
#include "status_bar.h"
#include "menu.h"
#include "thermal_overlay.h"
#include "gradient.h"
#include "dialog.h"
#include "i18n.h"
#include "ui_theme.h"
#include "about.h"
#include "scale.h"


static void layer_delete_event_cb(lv_event_t * e);
static void refresh_list_item_status_text();
static void back_btn_event_cb(lv_event_t * e);
static void thermal_overlay_btn_event_cb(lv_event_t * e);
static void style_btn_event_cb(lv_event_t *e);
static void scale_btn_event_cb(lv_event_t *e);
static void fps_btn_event_cb(lv_event_t *e);
static void brightness_btn_event_cb(lv_event_t *e);
static void date_btn_event_cb(lv_event_t *e);
static void time_btn_event_cb(lv_event_t *e);
static void language_btn_event_cb(lv_event_t *e);
static void firmware_btn_event_cb(lv_event_t *e);
static void about_btn_event_cb(lv_event_t *e);
static void reset_btn_event_cb(lv_event_t *e);

static void anim_y_cb(void * var, int32_t v);



static lv_obj_t *layer;
static lv_group_t *layer_group;

static lv_obj_t *list_item_back, *list_item_thermal_overlay, *list_item_style, *list_item_fps, *list_item_brightness, *list_item_time, *list_item_date, *list_item_language, *list_item_firmware, *list_item_reset;
static lv_obj_t *list_item_about;
static lv_obj_t *list_item_scale;
static lv_obj_t *sec_image, *sec_sys;

void create_settings()
{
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

    list_item_back = create_page_header(root, i18n_get(I18N_STR_MENU_SETTINGS), "12:00", back_btn_event_cb);

    sec_image = create_section_header(root, i18n_get(I18N_STR_SEC_IMAGE));
    card = create_card(root);
    list_item_thermal_overlay = create_list_item(card, i18n_get(I18N_STR_SETTINGS_OVERLAY), NULL, LIST_ITEM_MODE_ARROW, thermal_overlay_btn_event_cb); 
    list_item_style = create_list_item(card, i18n_get(I18N_STR_SETTINGS_STYLE), i18n_get_style_name(0), LIST_ITEM_MODE_ARROW, style_btn_event_cb);
    list_item_scale = create_list_item(card, i18n_get(I18N_STR_SETTINGS_SCALE), i18n_get(I18N_STR_SCALE_BILINEAR), LIST_ITEM_MODE_ARROW, scale_btn_event_cb);
    list_item_fps = create_list_item(card, i18n_get(I18N_STR_SETTINGS_FPS), "8 Hz", LIST_ITEM_MODE_ARROW, fps_btn_event_cb);

    sec_sys = create_section_header(root, i18n_get(I18N_STR_SEC_SYSTEM));
    card = create_card(root);
    list_item_brightness = create_list_item(card, i18n_get(I18N_STR_SETTINGS_BRIGHTNESS), "50%", LIST_ITEM_MODE_ARROW, brightness_btn_event_cb);
    list_item_time = create_list_item(card, i18n_get(I18N_STR_SETTINGS_TIME), "12:00", LIST_ITEM_MODE_ARROW, time_btn_event_cb);
    list_item_date = create_list_item(card, i18n_get(I18N_STR_SETTINGS_DATE), "2026.03.01", LIST_ITEM_MODE_ARROW, date_btn_event_cb);
    list_item_language = create_list_item(card, i18n_get(I18N_STR_SETTINGS_LANGUAGE), i18n_get_lang_name(i18n_get_lang()), LIST_ITEM_MODE_ARROW, language_btn_event_cb);

    card = create_card(root);
    lv_obj_set_style_margin_top(card, 6, 0);
    list_item_firmware = create_list_item(card, i18n_get(I18N_STR_SETTINGS_FIRMWARE), NULL, LIST_ITEM_MODE_PLAIN, firmware_btn_event_cb);
    list_item_about = create_list_item(card, i18n_get(I18N_STR_SETTINGS_ABOUT), NULL, LIST_ITEM_MODE_ARROW, about_btn_event_cb);

    card = create_card(root);
    lv_obj_set_style_margin_top(card, 6, 0);
    list_item_reset = create_list_item(card, i18n_get(I18N_STR_SETTINGS_RESET), NULL, LIST_ITEM_MODE_PLAIN, reset_btn_event_cb);
    list_item_set_text_color(list_item_reset, lv_color_hex(UI_COLOR_HOT));

    refresh_list_item_status_text();

    list_item_sync_focus_view(layer_group);

    /* 菜单收起过程中切页：状态栏留给收起收尾统一同步，避免顶层菜单瞬间消失 */
    if (!menu_is_closing()) {
        status_bar_set_visible(false);
    }

    lv_obj_set_y(layer, -240);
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


static const char * const fps_options   = "0.5\n1\n2\n4\n8\n16\n32\n64";

static void on_style_selected(uint32_t index, const char *text) {
    log_info("设置热成像显示风格 [%s]\r\n", text);
    settings_set_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE, (settings_u32_t)index);
    list_item_set_status_text(list_item_style, text);
}

static void style_btn_event_cb(lv_event_t *e) {
    lv_obj_t *parent = lv_event_get_target_obj(e);
    uint32_t cur = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);
    dropdown_select_show(parent, i18n_get(I18N_STR_STYLE_OPTIONS), cur, on_style_selected);
}

static void on_scale_selected(uint32_t index, const char *text) {
    log_info("设置缩放插值方式 [%s]\r\n", text);
    uint32_t value = (index == 1U) ? SCALE_ALGORITHM_BILINEAR_FAST : SCALE_ALGORITHM_NEAREST_NEIGHBOR;
    settings_set_config(SETTINGS_CONFIG_U32_SCALE_ALGORITHM, (settings_u32_t)value);
    list_item_set_status_text(list_item_scale, i18n_get_scale_name(value));
}

static void scale_btn_event_cb(lv_event_t *e) {
    lv_obj_t *parent = lv_event_get_target_obj(e);
    uint32_t cur = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_SCALE_ALGORITHM);
    uint32_t selected = (cur == SCALE_ALGORITHM_BILINEAR_FAST) ? 1U : 0U;
    dropdown_select_show(parent, i18n_get(I18N_STR_SCALE_OPTIONS), selected, on_scale_selected);
}

static void on_language_selected(uint32_t index, const char *text) {
    log_info("设置系统语言 [%s]\r\n", text);
    settings_set_config(SETTINGS_CONFIG_U32_LANGUAGE, (settings_u32_t)index);
    refresh_list_item_status_text();
}

static void language_btn_event_cb(lv_event_t *e) {
    lv_obj_t *parent = lv_event_get_target_obj(e);
    uint32_t cur = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_LANGUAGE);
    dropdown_select_show(parent, i18n_get(I18N_STR_LANG_OPTIONS), cur, on_language_selected);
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



static void firmware_btn_dialog_confirm_cb(void) {
    log_info("进入 Bootloader 进行固件升级\r\n");
    boot_flag_request_uf2();
}

static void firmware_btn_event_cb(lv_event_t *e) {
    (void)e;
    confirm_dialog_show(i18n_get(I18N_STR_FIRMWARE_TITLE), i18n_get(I18N_STR_FIRMWARE_MSG), firmware_btn_dialog_confirm_cb, NULL);
}

static void about_btn_event_cb(lv_event_t *e) {
    (void)e;
    create_about();
}

static void reset_btn_dialog_confirm_cb() {
    settings_reset();
    boot_flag_request_app_reset();
}

static void reset_btn_event_cb(lv_event_t *e) {
    (void)e;
    confirm_dialog_show(i18n_get(I18N_STR_RESET_TITLE), i18n_get(I18N_STR_RESET_MSG), reset_btn_dialog_confirm_cb, NULL);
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
    char buffer[16] = {0};

    if(mlx90640_set_fps_with_retry((uint8_t)index) != 0) {
        log_error("尝试 10 次后仍无法设置刷新率\r\n");
        snackbar_show(i18n_get(I18N_STR_SET_FPS_FAILED), 500);
    }

    log_info("设置刷新率 [%s]\r\n", text);
    settings_set_config(SETTINGS_CONFIG_U32_FPS, (settings_u32_t)index);
    snprintf(buffer, sizeof(buffer), "%s Hz", text);
    list_item_set_status_text(list_item_fps, buffer);
}

static void fps_btn_event_cb(lv_event_t *e) {
    lv_obj_t *parent = lv_event_get_target_obj(e);
    uint32_t cur = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_FPS);
    dropdown_select_show(parent, fps_options, cur, on_fps_selected);
}

static const char * const fps_names[]   = {"0.5", "1", "2", "4", "8", "16", "32", "64"};

static void refresh_list_item_status_text() {
    list_item_set_text(list_item_back, i18n_get(I18N_STR_MENU_SETTINGS));
    section_header_set_text(sec_image, i18n_get(I18N_STR_SEC_IMAGE));
    section_header_set_text(sec_sys, i18n_get(I18N_STR_SEC_SYSTEM));
    list_item_set_text(list_item_thermal_overlay, i18n_get(I18N_STR_SETTINGS_OVERLAY));
    list_item_set_text(list_item_style, i18n_get(I18N_STR_SETTINGS_STYLE));
    list_item_set_text(list_item_scale, i18n_get(I18N_STR_SETTINGS_SCALE));
    list_item_set_text(list_item_fps, i18n_get(I18N_STR_SETTINGS_FPS));
    list_item_set_text(list_item_brightness, i18n_get(I18N_STR_SETTINGS_BRIGHTNESS));
    list_item_set_text(list_item_time, i18n_get(I18N_STR_SETTINGS_TIME));
    list_item_set_text(list_item_date, i18n_get(I18N_STR_SETTINGS_DATE));
    list_item_set_text(list_item_language, i18n_get(I18N_STR_SETTINGS_LANGUAGE));
    list_item_set_text(list_item_firmware, i18n_get(I18N_STR_SETTINGS_FIRMWARE));
    list_item_set_text(list_item_about, i18n_get(I18N_STR_SETTINGS_ABOUT));
    list_item_set_text(list_item_reset, i18n_get(I18N_STR_SETTINGS_RESET));

    rtc_time_t time = rtc_get_time();
    char buffer[16] = {0};
    snprintf(buffer, sizeof(buffer), "%02d:%02d", time.hour, time.min);
    list_item_set_status_text(list_item_back, buffer);
    list_item_set_status_text(list_item_time, buffer);

    snprintf(buffer, sizeof(buffer), "20%02d.%02d.%02d", time.year, time.month, time.day);
    list_item_set_status_text(list_item_date, buffer);

    /* 刷新 Style 状态文本 */
    uint32_t style_idx = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);
    if(style_idx < 4U) {
        list_item_set_status_text(list_item_style, i18n_get_style_name(style_idx));
    }

    /* 刷新 Scale 状态文本 */
    uint32_t scale_value = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_SCALE_ALGORITHM);
    list_item_set_status_text(list_item_scale, i18n_get_scale_name(scale_value));

    /* 刷新 FPS 状态文本 */
    uint32_t fps_idx = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_FPS);
    if(fps_idx < sizeof(fps_names)/sizeof(fps_names[0])) {
        snprintf(buffer, sizeof(buffer), "%s Hz", fps_names[fps_idx]);
        list_item_set_status_text(list_item_fps, buffer);
    }

    /* 刷新 Brightness 状态文本 */
    uint32_t brightness = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_BRIGHTNESS);
    snprintf(buffer, sizeof(buffer), "%lu%%", (unsigned long)((brightness + 5U) / 10U));
    list_item_set_status_text(list_item_brightness, buffer);

    /* 刷新 Language 状态文本 */
    uint32_t lang_idx = (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_LANGUAGE);
    list_item_set_status_text(list_item_language, i18n_get_lang_name(lang_idx));
}


static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}

lv_group_t* get_settings_layer_group() {
    return layer_group;
}

