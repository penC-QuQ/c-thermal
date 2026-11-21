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
#include "soft_renderer.h"
#include "bocchi_model.h"
#include <stdio.h>
#include <math.h>

static void layer_delete_event_cb(lv_event_t *e);
static void back_btn_event_cb(lv_event_t *e);
static void anim_y_cb(void *var, int32_t v);
static void about_3d_timer_cb(lv_timer_t *t);

#define ABOUT_3D_PERIOD_MS     33
#define ABOUT_3D_PHASE_STEP    0.023f

static lv_obj_t *layer;
static lv_group_t *layer_group;
static lv_timer_t *about_3d_timer;
static lv_obj_t *about_3d_canvas;
static float about_3d_phase;
__attribute__((aligned(4))) static uint16_t about_3d_fb[SOFT_RENDER_W * SOFT_RENDER_H];

/* 顶部 hero 卡片：左侧标题/版本/作者，右侧 96x96 软件渲染头像 */
static void create_about_hero(lv_obj_t *parent)
{
    lv_obj_t *hero;
    lv_obj_t *info;
    lv_obj_t *label;
    lv_obj_t *frame;
    char buffer[16];

    hero = lv_obj_create(parent);
    lv_obj_set_size(hero, LV_PCT(92), 120);
    lv_obj_set_style_radius(hero, UI_RADIUS_CARD, 0);
    lv_obj_set_style_bg_color(hero, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(hero, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(hero, 0, 0);
    lv_obj_set_style_shadow_width(hero, 0, 0);
    lv_obj_set_style_pad_hor(hero, 12, 0);
    lv_obj_set_style_pad_ver(hero, 8, 0);
    lv_obj_remove_flag(hero, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(hero, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    info = lv_obj_create(hero);
    lv_obj_remove_style_all(info);
    lv_obj_remove_flag(info, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(info, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(info, 1);
    lv_obj_set_flex_flow(info, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(info, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(info, 2, 0);

    label = lv_label_create(info);
    lv_label_set_text(label, "C-thermal");
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), 0);

    snprintf(buffer, sizeof(buffer), "v%u.%u",
             (unsigned)C_THERMAL_VERSION_MAJOR, (unsigned)C_THERMAL_VERSION_MINOR);
    label = lv_label_create(info);
    lv_label_set_text(label, buffer);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT_2), 0);

    label = lv_label_create(info);
    lv_label_set_text(label, "penC_QuQ");
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT_2), 0);

    frame = lv_obj_create(hero);
    lv_obj_set_size(frame, 104, 104);
    lv_obj_set_style_radius(frame, 16, 0);
    lv_obj_set_style_bg_color(frame, lv_color_hex(UI_COLOR_SURFACE_2), 0);
    lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(frame, 0, 0);
    lv_obj_set_style_shadow_width(frame, 0, 0);
    lv_obj_set_style_pad_all(frame, 4, 0);
    lv_obj_set_style_clip_corner(frame, true, 0);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    about_3d_canvas = lv_canvas_create(frame);
    lv_obj_set_style_radius(about_3d_canvas, 12, 0);
    lv_obj_set_style_border_width(about_3d_canvas, 0, 0);
    lv_obj_set_style_pad_all(about_3d_canvas, 0, 0);
    lv_canvas_set_buffer(about_3d_canvas, about_3d_fb, SOFT_RENDER_W, SOFT_RENDER_H, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_align(about_3d_canvas, LV_ALIGN_CENTER);

    soft_renderer_draw(about_3d_fb, &bocchi_mesh, 0.0f);
    lv_obj_invalidate(about_3d_canvas);

    about_3d_phase = 0.0f;
    about_3d_timer = lv_timer_create(about_3d_timer_cb, ABOUT_3D_PERIOD_MS, NULL);
}

void create_about()
{
    lv_obj_t *root;
    lv_obj_t *card;
    char buffer[40];

    if (about_3d_timer != NULL) {
        lv_timer_delete(about_3d_timer);
        about_3d_timer = NULL;
    }
    about_3d_canvas = NULL;
    about_3d_phase = 0.0f;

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
    create_about_hero(root);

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
    if (about_3d_timer) {
        lv_timer_delete(about_3d_timer);
        about_3d_timer = NULL;
    }
    about_3d_canvas = NULL;
    about_3d_phase = 0;
    lv_group_delete(layer_group);
}

static void about_3d_timer_cb(lv_timer_t *t)
{
    float yaw;

    (void)t;
    about_3d_phase += ABOUT_3D_PHASE_STEP;
    yaw = 0.55f * sinf(about_3d_phase);
    soft_renderer_draw(about_3d_fb, &bocchi_mesh, yaw);
    if (about_3d_canvas != NULL) {
        lv_obj_invalidate(about_3d_canvas);
    }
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
