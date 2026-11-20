#include "lvgl.h"
#include "bezier3.h"
#include "menu.h"
#include "status_bar.h"
#include "thermal_page.h"
#include "settings_page.h"
#include "photo_page.h"
#include "task_thermal.h"
#include "i18n.h"
#include "ui_theme.h"

#ifndef LV_ATTRIBUTE_MEM_ALIGN
#define LV_ATTRIBUTE_MEM_ALIGN
#endif

#ifndef LV_ATTRIBUTE_LARGE_CONST
#define LV_ATTRIBUTE_LARGE_CONST
#endif

static const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST uint8_t icon_menu_thermal_map[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x6d, 0xff, 0xff, 0xff, 0xff, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x38, 0x76, 0x77, 0xff, 0xdd, 0xc4, 0xc4, 0xff, 0xd2, 0x76, 0x6c, 0x07, 0x00, 0x00,
    0x00, 0x15, 0xff, 0xa9, 0xab, 0xfd, 0xfd, 0xfd, 0xfd, 0xfd, 0xd9, 0xa5, 0xef, 0xc1, 0x00, 0x00,
    0x00, 0x29, 0xfc, 0x00, 0x00, 0x00, 0x22, 0x84, 0x61, 0x01, 0x00, 0x00, 0x3e, 0xe7, 0x00, 0x00,
    0x00, 0x29, 0xfc, 0x00, 0x00, 0x51, 0xff, 0xa1, 0xdc, 0xee, 0x00, 0x00, 0x3e, 0xe7, 0x00, 0x00,
    0x00, 0x29, 0xfc, 0x00, 0x00, 0xff, 0x35, 0x00, 0x00, 0xe3, 0x54, 0x00, 0x3e, 0xe7, 0x00, 0x00,
    0x00, 0x29, 0xfc, 0x00, 0x00, 0xff, 0x08, 0x00, 0x00, 0xb6, 0x74, 0x00, 0x3e, 0xe7, 0x00, 0x00,
    0x00, 0x29, 0xfc, 0x00, 0x00, 0xae, 0xce, 0x0e, 0x47, 0xff, 0x19, 0x00, 0x3e, 0xe7, 0x00, 0x00,
    0x00, 0x29, 0xfc, 0x00, 0x00, 0x03, 0xa9, 0xff, 0xf6, 0x43, 0x00, 0x00, 0x3e, 0xe7, 0x00, 0x00,
    0x00, 0x26, 0xff, 0x16, 0x16, 0x16, 0x16, 0x16, 0x16, 0x16, 0x16, 0x16, 0x61, 0xe3, 0x00, 0x00,
    0x00, 0x00, 0xbe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfc, 0x47, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_menu_thermal = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 16,
    .header.h = 16,
    .header.stride = 16,
    .data_size = sizeof(icon_menu_thermal_map),
    .data = icon_menu_thermal_map,
};

static const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST uint8_t icon_menu_settings_map[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x68, 0xd2, 0x0d, 0x0d, 0xcf, 0x65, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x0a, 0xf9, 0xe0, 0xa4, 0xff, 0xff, 0xa1, 0xe4, 0xf5, 0x08, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x0f, 0xff, 0x00, 0x00, 0x04, 0x03, 0x00, 0x00, 0xff, 0x0b, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x06, 0x77, 0xed, 0x00, 0x01, 0x54, 0x50, 0x00, 0x00, 0xf4, 0x71, 0x06, 0x00, 0x00,
    0x00, 0x00, 0xf4, 0xe8, 0x1d, 0x03, 0xfd, 0xe3, 0xe4, 0xf8, 0x01, 0x22, 0xeb, 0xf6, 0x00, 0x00,
    0x00, 0x00, 0xff, 0x01, 0x00, 0x5b, 0xd9, 0x00, 0x00, 0xe3, 0x51, 0x00, 0x00, 0xff, 0x00, 0x00,
    0x00, 0x00, 0xff, 0x31, 0x00, 0x62, 0xd1, 0x00, 0x00, 0xd9, 0x5a, 0x00, 0x32, 0xff, 0x00, 0x00,
    0x00, 0x00, 0x7a, 0xff, 0x7d, 0x06, 0xff, 0xcf, 0xd1, 0xff, 0x04, 0x85, 0xff, 0x8b, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x14, 0xff, 0x00, 0x07, 0x63, 0x63, 0x04, 0x00, 0xff, 0x11, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x4c, 0xff, 0x00, 0x00, 0x42, 0x3e, 0x00, 0x00, 0xfb, 0x46, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x1c, 0xff, 0xc1, 0xd3, 0xfb, 0xfd, 0xcf, 0xc4, 0xff, 0x16, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x03, 0x88, 0xc8, 0x00, 0x00, 0xca, 0x84, 0x04, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_menu_settings = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 16,
    .header.h = 16,
    .header.stride = 16,
    .data_size = sizeof(icon_menu_settings_map),
    .data = icon_menu_settings_map,
};

static const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST uint8_t icon_menu_photos_map[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x6c, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x53, 0x00, 0x00,
    0x00, 0x00, 0xe7, 0x55, 0x16, 0x16, 0x16, 0x16, 0x16, 0x16, 0x16, 0x16, 0x69, 0xd1, 0x00, 0x00,
    0x00, 0x00, 0xe7, 0x3e, 0x5a, 0xff, 0x12, 0x00, 0x00, 0x00, 0x00, 0x00, 0x53, 0xd2, 0x00, 0x00,
    0x00, 0x00, 0xe7, 0x3e, 0x5c, 0xff, 0x15, 0x00, 0x18, 0x00, 0x00, 0x00, 0x53, 0xd2, 0x00, 0x00,
    0x00, 0x00, 0xe7, 0x3e, 0x00, 0x50, 0x00, 0x4c, 0xff, 0xae, 0x01, 0x00, 0x53, 0xd2, 0x00, 0x00,
    0x00, 0x00, 0xe7, 0x3e, 0xa0, 0xff, 0xf2, 0xff, 0x2a, 0xb6, 0xff, 0x1c, 0x53, 0xd2, 0x00, 0x00,
    0x00, 0x00, 0xe7, 0xc0, 0xf4, 0x07, 0x82, 0x3c, 0x00, 0x00, 0x63, 0xff, 0x93, 0xd2, 0x00, 0x00,
    0x00, 0x00, 0xff, 0xff, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x29, 0xff, 0xff, 0x00, 0x00,
    0x00, 0x00, 0xff, 0x71, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x92, 0xff, 0x00, 0x00,
    0x00, 0x00, 0xcc, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xbc, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_menu_photos = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 16,
    .header.h = 16,
    .header.stride = 16,
    .data_size = sizeof(icon_menu_photos_map),
    .data = icon_menu_photos_map,
};

#define MENU_ITEM_COUNT            3
#define MENU_ITEM_INSET            10
#define MENU_ITEM_WIDTH            (STATUS_BAR_EXPANDED_WIDTH - MENU_ITEM_INSET * 2)
#define MENU_ITEM_RADIUS           13
#define MENU_ROW_SHIFT_PX          6

#define MENU_ROW_FADE_DELAY_MS      170U
#define MENU_ROW_FADE_STAGGER_MS    55U
#define MENU_ROW_FADE_DURATION_MS   170U
#define MENU_HIGHLIGHT_DELAY_MS     230U
#define MENU_HIGHLIGHT_DURATION_MS  140U
#define MENU_CLOSE_ROW_DURATION_MS  90U
#define MENU_CLOSE_ROW_STAGGER_MS   30U
#define MENU_FOCUS_DURATION_MS      180U
/* 收起动画（高度 40+200 / 宽度 120+160）全部结束所需时间，到点后再释放菜单行 */
#define MENU_CLOSE_TOTAL_MS         300U

#define MENU_ROW_FADE_BEZIER        STATUS_BAR_BEZIER_F(0.00f, 0.00f, 0.20f, 1.00f)
#define MENU_CLOSE_BEZIER           STATUS_BAR_BEZIER_F(0.40f, 0.00f, 0.20f, 1.00f)
#define MENU_FOCUS_BEZIER           STATUS_BAR_BEZIER_F(0.25f, 0.10f, 0.25f, 1.00f)

typedef enum {
    MENU_INDEX_THERMAL = 0,
    MENU_INDEX_SETTINGS,
    MENU_INDEX_PHOTOS,
} menu_index_t;

static void menu_create_items(void);
static void menu_destroy_items(void);
static void menu_set_focus(uint8_t index, bool animate);
static void menu_highlight_move(int32_t y, bool animate);
static void menu_update_label_colors(void);
static void menu_start_row_fade(bool show);
static void menu_open(void);
static void menu_close(bool restore_group, void (*page_action)(void));
static void menu_open_settings_page(void);
static void menu_open_photo_page(void);
static void menu_close_finish_cb(lv_timer_t * t);
static void row_focused_cb(lv_event_t * e);
static void row_clicked_cb(lv_event_t * e);
static void start_bg_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                              const struct bezier * bz);
static void start_text_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                                const struct bezier * bz);
static void start_image_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                                 const struct bezier * bz);
static void start_y_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                         const struct bezier * bz);
static void anim_bg_opa_cb(void * var, int32_t v);
static void anim_text_opa_cb(void * var, int32_t v);
static void anim_image_opa_cb(void * var, int32_t v);
static void anim_row_y_cb(void * var, int32_t v);
static void anim_highlight_y_cb(void * var, int32_t v);

static const struct bezier fade_bezier = MENU_ROW_FADE_BEZIER;
static const struct bezier close_bezier = MENU_CLOSE_BEZIER;
static const struct bezier focus_bezier = MENU_FOCUS_BEZIER;

static const lv_image_dsc_t * const menu_icons[MENU_ITEM_COUNT] = {
    &icon_menu_thermal,
    &icon_menu_settings,
    &icon_menu_photos,
};

static lv_obj_t * rows[MENU_ITEM_COUNT];
static lv_obj_t * icons[MENU_ITEM_COUNT];
static lv_obj_t * labels[MENU_ITEM_COUNT];
static lv_obj_t * highlight = NULL;
static lv_group_t * group = NULL;
static lv_group_t * last_group = NULL;
static lv_timer_t * close_timer = NULL;
static bool is_open = false;
static bool is_closing = false;
static uint8_t focus_index = 0;

void create_menu()
{
    menu_open();
}

/* 菜单是否处于收起过渡期：切页动作可能已提交但收起动画还没结束 */
bool menu_is_closing(void)
{
    return is_closing;
}

/* LVGL 堆只有 44KB，菜单行只在展开期间存在，收起动画结束后立刻释放 */
static void menu_create_items(void)
{
    lv_obj_t * bar = status_bar_menu_area();
    lv_obj_t * row;
    lv_obj_t * icon;
    lv_obj_t * label;
    uint8_t i;

    if (rows[0] != NULL || bar == NULL) return;

    highlight = lv_obj_create(bar);
    lv_obj_null_on_delete(&highlight);
    lv_obj_remove_style_all(highlight);
    lv_obj_remove_flag(highlight, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(highlight, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(highlight, MENU_ITEM_WIDTH, STATUS_BAR_MENU_ITEM_HEIGHT);
    lv_obj_align(highlight, LV_ALIGN_TOP_MID, 0, STATUS_BAR_MENU_TOP);
    lv_obj_set_style_radius(highlight, MENU_ITEM_RADIUS, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(highlight, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(highlight, LV_OPA_TRANSP, LV_STATE_DEFAULT);

    group = lv_group_create();

    for (i = 0; i < MENU_ITEM_COUNT; i++) {
        row = lv_obj_create(bar);
        rows[i] = row;
        lv_obj_null_on_delete(&rows[i]);
        lv_obj_remove_style_all(row);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        /* 不能是滚动对象：编码器上滚动对象会把 ENTER 当成进入编辑模式而不是点击 */
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(row, MENU_ITEM_WIDTH, STATUS_BAR_MENU_ITEM_HEIGHT);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0,
                     STATUS_BAR_MENU_TOP + i * (STATUS_BAR_MENU_ITEM_HEIGHT + STATUS_BAR_MENU_ITEM_GAP));
        lv_obj_set_layout(row, LV_LAYOUT_FLEX);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_left(row, 20, LV_STATE_DEFAULT);
        lv_obj_set_style_pad_column(row, 10, LV_STATE_DEFAULT);
        lv_obj_set_style_opa(row, LV_OPA_COVER, LV_STATE_DEFAULT);
        lv_obj_set_user_data(row, (void *)(uintptr_t)i);

        icon = lv_image_create(row);
        icons[i] = icon;
        lv_obj_null_on_delete(&icons[i]);
        lv_image_set_src(icon, menu_icons[i]);
        lv_obj_set_style_image_recolor(icon, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
        lv_obj_set_style_image_recolor_opa(icon, LV_OPA_COVER, LV_STATE_DEFAULT);
        lv_obj_set_style_image_opa(icon, LV_OPA_TRANSP, LV_STATE_DEFAULT);

        label = lv_label_create(row);
        labels[i] = label;
        lv_obj_null_on_delete(&labels[i]);
        lv_label_set_text(label, i18n_get(i == MENU_INDEX_THERMAL ? I18N_STR_MENU_THERMAL :
                                          (i == MENU_INDEX_SETTINGS ? I18N_STR_MENU_SETTINGS : I18N_STR_MENU_PHOTOS)));
        lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
        lv_obj_set_style_text_opa(label, LV_OPA_TRANSP, LV_STATE_DEFAULT);

        lv_group_add_obj(group, row);
        lv_obj_add_event_cb(row, row_focused_cb, LV_EVENT_FOCUSED, NULL);
        lv_obj_add_event_cb(row, row_clicked_cb, LV_EVENT_CLICKED, NULL);
    }

    menu_update_label_colors();
}

static void menu_destroy_items(void)
{
    uint8_t i;

    /* 先删组：组里还挂着菜单行，反过来删会留下指向已释放对象的节点 */
    if (group != NULL) {
        lv_group_delete(group);
        group = NULL;
    }
    for (i = 0; i < MENU_ITEM_COUNT; i++) {
        icons[i] = NULL;
        labels[i] = NULL;
        if (rows[i] != NULL) {
            lv_obj_delete(rows[i]);
            rows[i] = NULL;
        }
    }
    if (highlight != NULL) {
        lv_obj_delete(highlight);
        highlight = NULL;
    }
    last_group = NULL;
    focus_index = 0;
}

static void menu_open(void)
{
    extern lv_indev_t * indev;

    if (is_open) return;

    /* 上一次收起的延迟释放还没跑：取消它，菜单行原地继续用 */
    if (close_timer != NULL) {
        lv_timer_delete(close_timer);
        close_timer = NULL;
        is_closing = false;
    }

    menu_create_items();
    if (rows[0] == NULL || highlight == NULL) return;

    last_group = lv_indev_get_group(indev);
    focus_index = (lv_screen_active() == get_photo_layer()) ? MENU_INDEX_PHOTOS : MENU_INDEX_THERMAL;

    menu_set_focus(focus_index, false);
    lv_indev_set_group(indev, group);
    lv_group_focus_obj(rows[focus_index]);

    is_open = true;
    menu_start_row_fade(true);
    /* 相册页上状态栏是藏着的，展开菜单要把它带出来 */
    status_bar_set_visible(true);
    status_bar_menu_expand();
}

static void menu_close(bool restore_group, void (*page_action)(void))
{
    extern lv_indev_t * indev;

    if (!is_open) return;
    is_open = false;
    is_closing = true;

    /* 上次收起残留的收尾先清掉，避免两个动作叠加 */
    if (close_timer != NULL) {
        lv_timer_delete(close_timer);
        close_timer = NULL;
    }

    /* 先同步建页再起动画：耗时集中在点击这一拍，收起与新页面入场同帧起步 */
    if (page_action != NULL) {
        last_group = NULL;
        page_action();
    } else {
        if (restore_group && last_group != NULL) {
            lv_indev_set_group(indev, last_group);
        }
        last_group = NULL;
    }

    menu_start_row_fade(false);
    status_bar_menu_collapse();
    close_timer = lv_timer_create(menu_close_finish_cb, MENU_CLOSE_TOTAL_MS, NULL);
}

/* 收起动画结束后统一收尾：释放菜单行，并按最终页面同步状态栏可见性 */
static void menu_close_finish_cb(lv_timer_t * t)
{
    lv_timer_delete(t);
    close_timer = NULL;
    is_closing = false;

    if (!is_open) {
        menu_destroy_items();
        /* 切页与否都按最终页面同步：相册/设置页要藏，热成像页要显示 */
        status_bar_set_visible(lv_screen_active() == get_thermal_layer());
    }
}

static void menu_open_settings_page(void)
{
    task_thermal_suspend();
    create_settings();
}

static void menu_open_photo_page(void)
{
    task_thermal_suspend();
    create_photo();
}

static void menu_set_focus(uint8_t index, bool animate)
{
    if (index >= MENU_ITEM_COUNT || rows[index] == NULL) return;

    focus_index = index;
    menu_highlight_move(STATUS_BAR_MENU_TOP + index * (STATUS_BAR_MENU_ITEM_HEIGHT + STATUS_BAR_MENU_ITEM_GAP),
                        animate);
    menu_update_label_colors();
}

static void menu_highlight_move(int32_t y, bool animate)
{
    if (highlight == NULL) return;

    if (!animate) {
        lv_anim_delete(highlight, anim_highlight_y_cb);
        lv_obj_set_y(highlight, y);
        return;
    }

    start_y_anim(highlight, lv_obj_get_y(highlight), y, MENU_FOCUS_DURATION_MS, 0, &focus_bezier);
}

static void menu_update_label_colors(void)
{
    uint8_t i;

    for (i = 0; i < MENU_ITEM_COUNT; i++) {
        lv_color_t fg = (i == focus_index) ? lv_color_hex(UI_COLOR_ON_ACCENT) : lv_color_hex(UI_COLOR_TEXT);
        if (labels[i] != NULL) {
            lv_obj_set_style_text_color(labels[i], fg, LV_STATE_DEFAULT);
        }
        if (icons[i] != NULL) {
            lv_obj_set_style_image_recolor(icons[i], fg, LV_STATE_DEFAULT);
        }
    }
}

/* 展开时菜单行逐条淡入并轻轻下落到位；收起时自下而上淡出，让面板先"空"再缩。
   淡入用 bg_opa / text_opa：只做混色，不申请图层缓冲（整对象 opa 会按行申请 10KB 级缓冲，
   在 44KB 的 LVGL 堆上必然失败并刷屏日志） */
static void menu_start_row_fade(bool show)
{
    uint8_t i;

    if (highlight == NULL) return;

    if (show) {
        start_bg_opa_anim(highlight, lv_obj_get_style_bg_opa(highlight, LV_STATE_DEFAULT), LV_OPA_COVER,
                          MENU_HIGHLIGHT_DURATION_MS, MENU_HIGHLIGHT_DELAY_MS, &fade_bezier);
    } else {
        start_bg_opa_anim(highlight, lv_obj_get_style_bg_opa(highlight, LV_STATE_DEFAULT), LV_OPA_TRANSP,
                          MENU_CLOSE_ROW_DURATION_MS, 0, &close_bezier);
    }

    for (i = 0; i < MENU_ITEM_COUNT; i++) {
        lv_obj_t * row = rows[i];
        lv_obj_t * icon = icons[i];
        lv_obj_t * label = labels[i];
        int32_t opa;
        int32_t icon_opa;

        if (row == NULL || label == NULL) continue;
        opa = (int32_t)lv_obj_get_style_text_opa(label, LV_STATE_DEFAULT);
        icon_opa = (icon != NULL) ? (int32_t)lv_obj_get_style_image_opa(icon, LV_STATE_DEFAULT) : opa;

        if (show) {
            start_text_opa_anim(label, opa, LV_OPA_COVER, MENU_ROW_FADE_DURATION_MS,
                                MENU_ROW_FADE_DELAY_MS + i * MENU_ROW_FADE_STAGGER_MS, &fade_bezier);
            if (icon != NULL) {
                start_image_opa_anim(icon, icon_opa, LV_OPA_COVER, MENU_ROW_FADE_DURATION_MS,
                                     MENU_ROW_FADE_DELAY_MS + i * MENU_ROW_FADE_STAGGER_MS, &fade_bezier);
            }
            start_y_anim(row, MENU_ROW_SHIFT_PX, 0, MENU_ROW_FADE_DURATION_MS,
                         MENU_ROW_FADE_DELAY_MS + i * MENU_ROW_FADE_STAGGER_MS, &fade_bezier);
        } else {
            start_text_opa_anim(label, opa, LV_OPA_TRANSP, MENU_CLOSE_ROW_DURATION_MS,
                                (MENU_ITEM_COUNT - 1 - i) * MENU_CLOSE_ROW_STAGGER_MS, &close_bezier);
            if (icon != NULL) {
                start_image_opa_anim(icon, icon_opa, LV_OPA_TRANSP, MENU_CLOSE_ROW_DURATION_MS,
                                     (MENU_ITEM_COUNT - 1 - i) * MENU_CLOSE_ROW_STAGGER_MS, &close_bezier);
            }
            lv_obj_set_style_translate_y(row, 0, LV_STATE_DEFAULT);
        }
    }
}

static void row_focused_cb(lv_event_t * e)
{
    uint8_t index;

    if (!is_open) return;

    index = (uint8_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));
    menu_set_focus(index, true);
}

static void row_clicked_cb(lv_event_t * e)
{
    uint8_t index;

    if (!is_open) return;

    index = (uint8_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target_obj(e));

    switch (index) {
    case MENU_INDEX_THERMAL:
        if (lv_screen_active() == get_thermal_layer()) {
            menu_close(true, NULL);
        } else {
            menu_close(false, create_task_thermal_UI);
        }
        break;
    case MENU_INDEX_SETTINGS:
        menu_close(false, menu_open_settings_page);
        break;
    case MENU_INDEX_PHOTOS:
        if (lv_screen_active() == get_photo_layer()) {
            menu_close(true, NULL);
        } else {
            menu_close(false, menu_open_photo_page);
        }
        break;
    default:
        break;
    }
}

static void start_bg_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                              const struct bezier * bz)
{
    lv_anim_t a;

    lv_anim_delete(obj, anim_bg_opa_cb);

    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_delay(&a, delay);
    anim_path_bezier3_create(&a, bz->x1, bz->y1, bz->x2, bz->y2);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_bg_opa_cb);
    lv_anim_start(&a);
}

static void start_text_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                                const struct bezier * bz)
{
    lv_anim_t a;

    lv_anim_delete(obj, anim_text_opa_cb);

    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_delay(&a, delay);
    anim_path_bezier3_create(&a, bz->x1, bz->y1, bz->x2, bz->y2);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_text_opa_cb);
    lv_anim_start(&a);
}

static void start_image_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                                 const struct bezier * bz)
{
    lv_anim_t a;

    lv_anim_delete(obj, anim_image_opa_cb);

    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_delay(&a, delay);
    anim_path_bezier3_create(&a, bz->x1, bz->y1, bz->x2, bz->y2);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_image_opa_cb);
    lv_anim_start(&a);
}

static void start_y_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                         const struct bezier * bz)
{
    lv_anim_t a;

    if (obj == highlight) {
        lv_anim_delete(obj, anim_highlight_y_cb);
    } else {
        lv_anim_delete(obj, anim_row_y_cb);
    }

    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_delay(&a, delay);
    anim_path_bezier3_create(&a, bz->x1, bz->y1, bz->x2, bz->y2);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, (obj == highlight) ? anim_highlight_y_cb : anim_row_y_cb);
    lv_anim_start(&a);
}

static void anim_bg_opa_cb(void * var, int32_t v)
{
    lv_obj_t * obj = (lv_obj_t *)var;
    lv_opa_t opa = (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER);
    lv_obj_set_style_bg_opa(obj, opa, LV_STATE_DEFAULT);
}

static void anim_text_opa_cb(void * var, int32_t v)
{
    lv_obj_t * obj = (lv_obj_t *)var;
    lv_opa_t opa = (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER);
    lv_obj_set_style_text_opa(obj, opa, LV_STATE_DEFAULT);
}

static void anim_image_opa_cb(void * var, int32_t v)
{
    lv_obj_t * obj = (lv_obj_t *)var;
    lv_opa_t opa = (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER);
    lv_obj_set_style_image_opa(obj, opa, LV_STATE_DEFAULT);
}

static void anim_row_y_cb(void * var, int32_t v)
{
    lv_obj_set_style_translate_y((lv_obj_t *)var, v, LV_STATE_DEFAULT);
}

static void anim_highlight_y_cb(void * var, int32_t v)
{
    lv_obj_set_y((lv_obj_t *)var, v);
}
