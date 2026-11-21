#include "about.h"
#include "card_list.h"
#include "ui_theme.h"
#include "i18n.h"
#include "settings_page.h"
#include "task_sd.h"
#include "status_bar.h"
#include "menu.h"
#include "bezier3.h"
#include "version.h"
#include <stdio.h>

static void layer_delete_event_cb(lv_event_t *e);
static void back_btn_event_cb(lv_event_t *e);
static void anim_y_cb(void *var, int32_t v);

static lv_obj_t *layer;
static lv_group_t *layer_group;

void create_about()
{
    lv_obj_t *root;
    lv_obj_t *card;
    char buffer[40];

    layer = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(layer, lv_color_hex(UI_COLOR_BG), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_add_event_cb(layer, layer_delete_event_cb, LV_EVENT_DELETE, NULL);

    layer_group = lv_group_create();
    lv_group_set_default(layer_group);
    extern lv_indev_t * indev;
    lv_indev_set_group(indev, layer_group);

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

    create_page_header(root, i18n_get(I18N_STR_SETTINGS_ABOUT), NULL, back_btn_event_cb);

    create_section_header(root, i18n_get(I18N_STR_ABOUT_SEC_DEVICE));
    card = create_card(root);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_MODEL), "C-thermal", LIST_ITEM_MODE_PLAIN, NULL);

    snprintf(buffer, sizeof(buffer), "v%u.%u",
             (unsigned)C_THERMAL_VERSION_MAJOR, (unsigned)C_THERMAL_VERSION_MINOR);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_FIRMWARE), buffer, LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_BUILD), __DATE__ " " __TIME__, LIST_ITEM_MODE_PLAIN, NULL);

    uint32_t uid0 = *(volatile uint32_t *)0x1FFFF7E8;
    uint32_t uid1 = *(volatile uint32_t *)0x1FFFF7EC;
    uint32_t uid2 = *(volatile uint32_t *)0x1FFFF7F0;
    snprintf(buffer, sizeof(buffer), "%08lX%08lX%08lX",
             (unsigned long)uid0, (unsigned long)uid1, (unsigned long)uid2);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_UID), buffer, LIST_ITEM_MODE_PLAIN, NULL);

    create_section_header(root, i18n_get(I18N_STR_ABOUT_SEC_HARDWARE));
    card = create_card(root);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_MCU), "AT32F435RGT7", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_CLOCK), "288 MHz", LIST_ITEM_MODE_PLAIN, NULL);

    uint32_t flash_kb = *(volatile uint16_t *)0x1FFFF7E0;
    snprintf(buffer, sizeof(buffer), "%lu KB", (unsigned long)flash_kb);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_FLASH), buffer, LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_DISPLAY), "320 x 240", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_SENSOR), "MLX90640", LIST_ITEM_MODE_PLAIN, NULL);

    if (task_sd_is_mounted()) {
        uint64_t cap = task_sd_get_capacity();
        uint32_t mb = (uint32_t)(cap / (1024ULL * 1024ULL));
        if (mb >= 1024U) {
            snprintf(buffer, sizeof(buffer), "%lu.%lu GB",
                     (unsigned long)(mb / 1024U),
                     (unsigned long)((mb % 1024U) * 10U / 1024U));
        } else if (mb > 0U) {
            snprintf(buffer, sizeof(buffer), "%lu MB", (unsigned long)mb);
        } else {
            snprintf(buffer, sizeof(buffer), "--");
        }
        create_list_item(card, i18n_get(I18N_STR_ABOUT_SD_CARD), buffer, LIST_ITEM_MODE_PLAIN, NULL);
    } else {
        create_list_item(card, i18n_get(I18N_STR_ABOUT_SD_CARD), i18n_get(I18N_STR_ABOUT_NOT_MOUNTED), LIST_ITEM_MODE_PLAIN, NULL);
    }

    create_section_header(root, i18n_get(I18N_STR_ABOUT_SEC_PROJECT));
    card = create_card(root);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_AUTHOR), "penC_QuQ", LIST_ITEM_MODE_PLAIN, NULL);

    create_section_header(root, i18n_get(I18N_STR_ABOUT_SEC_STACK));
    card = create_card(root);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_GUI), "LVGL 9.2.2", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_RTOS), "FreeRTOS 11.2.0", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_USB), "CherryUSB 1.6.0", LIST_ITEM_MODE_PLAIN, NULL);
    create_list_item(card, i18n_get(I18N_STR_ABOUT_FS), "FatFS R0.16", LIST_ITEM_MODE_PLAIN, NULL);

    list_item_sync_focus_view(layer_group);

    /* 菜单收起过程中切页：状态栏留给收起收尾统一同步，避免顶层菜单瞬间消失 */
    if (!menu_is_closing()) {
        status_bar_set_visible(false);
    }

    lv_obj_set_y(layer, -240);
    lv_screen_load_anim(layer, LV_SCR_LOAD_ANIM_NONE, 0, 0, true);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, layer);
    lv_anim_set_values(&a, -240, 0);
    lv_anim_set_duration(&a, 500);
    anim_path_bezier3_create(&a, 0, 1024, 0, 1024);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_start(&a);
}

static void layer_delete_event_cb(lv_event_t *e) {
    (void)e;
    lv_group_delete(layer_group);
}

static void back_btn_event_cb(lv_event_t *e)
{
    (void)e;
    create_settings();
}

static void anim_y_cb(void *var, int32_t v)
{
    lv_obj_set_y(var, v);
}
