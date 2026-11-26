#include "status_bar.h"
#include "thermal_page.h"
#include "ui_theme.h"
#include "rtc.h"
#include "task_sd.h"
#include "task_usb.h"
#include "i18n.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include <string.h>

#define STATUS_BAR_ICON_SIZE      16
#define STATUS_BAR_ICON_TEXT_GAP  4
#define STATUS_BAR_PAD_HOR        8
#define STATUS_BAR_PAD_VER        2

/* 灵动岛通知面板的几何与节奏：消息行在分割线下方，面板底部留 6px */
#define STATUS_BAR_NOTIFY_EDGE_PAD         14
#define STATUS_BAR_NOTIFY_BOTTOM_PAD       6
#define STATUS_BAR_NOTIFY_SPINNER_SIZE     14
#define STATUS_BAR_NOTIFY_SPINNER_GAP      5
#define STATUS_BAR_NOTIFY_ROW_SHIFT        6
#define STATUS_BAR_NOTIFY_FADE_DURATION    170U
#define STATUS_BAR_NOTIFY_FADE_DELAY       170U
#define STATUS_BAR_NOTIFY_TEXT_HIDE        90U
#define STATUS_BAR_NOTIFY_CLOSE_TOTAL      320U
#define STATUS_BAR_NOTIFY_RETRY_INTERVAL   400U
#define STATUS_BAR_NOTIFY_DEFAULT_DURATION 2400U
#define STATUS_BAR_NOTIFY_MIN_DURATION     1500U
#define STATUS_BAR_NOTIFY_MAX_DURATION     8000U
#define STATUS_BAR_NOTIFY_EXPAND_EXTRA     350U
#define STATUS_BAR_NOTIFY_PENDING_SIZE     128
#define STATUS_BAR_NOTIFY_THUMB_W          32
#define STATUS_BAR_NOTIFY_THUMB_H          24
/* 缩略图相框：1px 边框 + 2px 内边距，内区正好 32x24 */
#define STATUS_BAR_NOTIFY_THUMB_FRAME_W    (STATUS_BAR_NOTIFY_THUMB_W + 6)
#define STATUS_BAR_NOTIFY_THUMB_FRAME_H    (STATUS_BAR_NOTIFY_THUMB_H + 6)
#define STATUS_BAR_NOTIFY_STATUS_SLOT      16
/* 卡片有 1px 边框，内容区实际可用宽度比 168-2*14 少 2px */
#define STATUS_BAR_NOTIFY_CONTENT_W        (STATUS_BAR_EXPANDED_WIDTH - STATUS_BAR_NOTIFY_EDGE_PAD * 2 - 2)
#define STATUS_BAR_NOTIFY_PHOTO_TEXT_W     (STATUS_BAR_NOTIFY_CONTENT_W - \
                                            STATUS_BAR_NOTIFY_THUMB_FRAME_W - STATUS_BAR_NOTIFY_STATUS_SLOT - \
                                            STATUS_BAR_NOTIFY_SPINNER_GAP * 2)

/* 保存扫描条：轨道贴内容区左右边距，彗星靠水平渐变做出拖尾 */
#define STATUS_BAR_NOTIFY_SCAN_W           STATUS_BAR_NOTIFY_CONTENT_W
#define STATUS_BAR_NOTIFY_SCAN_H           3
#define STATUS_BAR_NOTIFY_SCAN_GAP         3
#define STATUS_BAR_NOTIFY_SCAN_COMET_W     72
#define STATUS_BAR_NOTIFY_SCAN_DURATION    1050U
#define STATUS_BAR_NOTIFY_SCAN_DELAY       200U
#define STATUS_BAR_NOTIFY_SCAN_FILL_MS     260U
#define STATUS_BAR_NOTIFY_SCAN_FADE_MS     120U
#define STATUS_BAR_NOTIFY_DONE_TEXT_FADE   90U
#define STATUS_BAR_NOTIFY_DONE_SWAP_MS     130U
#define STATUS_BAR_NOTIFY_DONE_TEXT_IN     150U
/* 写卡很快时也至少让扫描条完整跑一段，避免"闪一下就完成" */
#define STATUS_BAR_NOTIFY_PHOTO_MIN_MS     700U

LV_FONT_DECLARE(ui_font_mono_14);

static void init_styles();
__attribute__((unused)) static void updata_time(lv_timer_t * timer);
static void status_bar_delete_event_cb(lv_event_t* e);
static void apply_battery_text(void);
static int32_t calc_bar_width(bool with_sd, bool with_usb);
static void update_bar_width_immediate(void);
static int32_t usb_icon_offset(void);
static void usb_icon_set_x(int32_t x);
static void refresh_icons(lv_obj_t *ico, bool show);
static bool width_anim_running(void);
static void start_width_anim(int32_t to, uint32_t duration, uint32_t delay, bool expand);
static void start_height_anim(int32_t from, int32_t to, uint32_t duration, uint32_t delay, bool expand);
static void start_divider_anim(int32_t to, uint32_t duration, uint32_t delay, bool expand);
static void start_icon_fade(lv_obj_t *ico, bool show);
static void start_usb_x_anim(int32_t to, uint32_t duration, uint32_t delay, bool expand);
static void start_enter_icon_anim(lv_obj_t *ico);
static void anim_bar_width_cb(void * var, int32_t v);
static void anim_bar_width_completed_cb(lv_anim_t * a);
static void anim_bar_height_cb(void * var, int32_t v);
static void anim_divider_width_cb(void * var, int32_t v);
static void anim_icon_opa_cb(void * var, int32_t v);
static void anim_icon_hide_completed_cb(lv_anim_t * a);
static void anim_icon_x_cb(void * var, int32_t v);
static void anim_text_opa_cb(void * var, int32_t v);
static void anim_notify_text_opa_cb(void * var, int32_t v);
static void anim_row_y_cb(void * var, int32_t v);
static void start_enter_anim(void);
static void start_text_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                                const struct bezier * bz);
static void start_y_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                         const struct bezier * bz);
static void status_bar_notify_show_internal(const char *text, uint32_t duration_ms, bool loading, bool allow_short,
                                            bool show_thumb);
static int32_t notify_apply_content(const char *text, bool loading, bool show_thumb);
static void notify_set_thumb(const RGB888_t *rgb);
static void notify_thumb_frame_ensure(void);
static lv_obj_t *notify_status_slot_ensure(void);
static void notify_spinner_create(lv_obj_t *parent);
static void notify_check_ensure(void);
static void notify_scan_create(int32_t y);
static void notify_scan_start(void);
static void notify_scan_stop(void);
static void notify_scan_complete(bool animate);
static void notify_photo_visuals_destroy(void);
static void notify_photo_finish(const char *text, uint32_t duration_ms);
static void notify_start_expand_anim(int32_t target_height);
static void notify_start_collapse(void);
static void notify_destroy_row(void);
static void notify_stop_timers(void);
static void notify_stop_hide_timer(void);
static void notify_stop_teardown_timer(void);
static void notify_stop_finish_timer(void);
static void notify_hide_timer_cb(lv_timer_t * t);
static void notify_teardown_timer_cb(lv_timer_t * t);
static void notify_retry_timer_cb(lv_timer_t * t);
static void notify_finish_timer_cb(lv_timer_t * t);
static void notify_done_delay_timer_cb(lv_timer_t * t);
static void anim_scan_x_cb(void * var, int32_t v);
static void anim_scan_fill_cb(void * var, int32_t v);
static void start_obj_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                               const struct bezier * bz);

static lv_style_t bar_style;
static lv_style_t battery_text_style;
static lv_obj_t* bar = NULL;
static lv_obj_t* status_row = NULL;
static lv_obj_t* divider = NULL;
static lv_obj_t* battery_text = NULL;
static lv_obj_t* time_text = NULL;
/* 电池标签固定宽度（电压与充电文案取较大者），保证状态切换时灵动岛不改变宽度 */
static int32_t battery_text_width = 0;
static lv_obj_t* sd_ico = NULL;
static lv_obj_t* usb_ico = NULL;

static lv_timer_t* updata_time_timer = NULL;
static float last_battery_voltage = 3.2f;
static battery_state_t last_battery_state = BATTERY_STATE_DISCHARGING;
static bool is_sd_inserted = false;
static bool is_usb_connected = false;
/* 菜单展开期间不按内容重算宽度，等收起动画结束后再对齐 */
static bool is_menu_open = false;
/* USB 图标当前相对内容区左边的偏移，供让位/归位动画做起点 */
static int32_t usb_x_offset = 0;

/* 灵动岛通知：消息行挂在状态栏里，同一时刻只存在一份 */
static lv_obj_t * notify_row = NULL;
static lv_obj_t * notify_label = NULL;
static lv_obj_t * notify_spinner = NULL;
static lv_obj_t * notify_thumb_frame = NULL;
static lv_obj_t * notify_thumb = NULL;
static lv_obj_t * notify_status_slot = NULL;
static lv_obj_t * notify_check = NULL;
static uint8_t notify_thumb_buf[STATUS_BAR_NOTIFY_THUMB_W * STATUS_BAR_NOTIFY_THUMB_H * 3];
static lv_image_dsc_t notify_thumb_dsc;
static bool notify_thumb_valid = false;
/* 当前通知是否是拍照通知；loading 为真时扫描条循环，完成后变绿色填充 */
static bool notify_photo_active = false;
static bool notify_photo_loading = false;
static lv_obj_t * notify_scan_track = NULL;
static lv_obj_t * notify_scan_comet = NULL;
static lv_obj_t * notify_scan_fill = NULL;
static lv_timer_t * notify_hide_timer = NULL;
static lv_timer_t * notify_teardown_timer = NULL;
static lv_timer_t * notify_retry_timer = NULL;
static lv_timer_t * notify_finish_timer = NULL;
static bool is_notify_open = false;
static bool notify_is_loading = false;
static char notify_pending_text[STATUS_BAR_NOTIFY_PENDING_SIZE];
static uint32_t notify_pending_duration = 0;
static bool notify_pending_loading = false;
static bool notify_pending_short = false;
static bool notify_pending_thumb = false;
static char notify_finish_text[STATUS_BAR_NOTIFY_PENDING_SIZE];
static uint32_t notify_finish_duration = 0;
static uint32_t notify_photo_loading_tick = 0;

static const struct bezier notify_fade_bezier = STATUS_BAR_BEZIER_F(0.00f, 0.00f, 0.20f, 1.00f);

static status_bar_anim_config_t anim_config = {
    .enter_bezier              = STATUS_BAR_ENTER_BEZIER_DEFAULT,
    .enter_content_bezier      = STATUS_BAR_ENTER_CONTENT_BEZIER_DEFAULT,
    .expand_bezier             = STATUS_BAR_EXPAND_BEZIER_DEFAULT,
    .collapse_bezier           = STATUS_BAR_COLLAPSE_BEZIER_DEFAULT,
    .icon_show_bezier          = STATUS_BAR_ICON_SHOW_BEZIER_DEFAULT,
    .icon_hide_bezier          = STATUS_BAR_ICON_HIDE_BEZIER_DEFAULT,
    .menu_open_bezier          = STATUS_BAR_MENU_OPEN_BEZIER_DEFAULT,
    .menu_open_height_bezier   = STATUS_BAR_MENU_OPEN_HEIGHT_BEZIER_DEFAULT,
    .menu_close_bezier         = STATUS_BAR_MENU_CLOSE_BEZIER_DEFAULT,
    .enter_duration_ms         = STATUS_BAR_ENTER_DURATION_MS,
    .enter_delay_ms            = STATUS_BAR_ENTER_DELAY_MS,
    .enter_content_duration_ms = STATUS_BAR_ENTER_CONTENT_DURATION_MS,
    .enter_content_delay_ms    = STATUS_BAR_ENTER_CONTENT_DELAY_MS,
    .expand_duration_ms        = STATUS_BAR_EXPAND_DURATION_MS,
    .collapse_duration_ms      = STATUS_BAR_COLLAPSE_DURATION_MS,
    .icon_show_duration_ms     = STATUS_BAR_ICON_SHOW_DURATION_MS,
    .icon_show_delay_ms        = STATUS_BAR_ICON_SHOW_DELAY_MS,
    .icon_hide_duration_ms     = STATUS_BAR_ICON_HIDE_DURATION_MS,
    .collapse_delay_ms         = STATUS_BAR_COLLAPSE_DELAY_MS,
    .menu_open_width_duration_ms   = STATUS_BAR_MENU_OPEN_WIDTH_DURATION_MS,
    .menu_open_width_delay_ms      = STATUS_BAR_MENU_OPEN_WIDTH_DELAY_MS,
    .menu_open_height_duration_ms  = STATUS_BAR_MENU_OPEN_HEIGHT_DURATION_MS,
    .menu_open_height_delay_ms     = STATUS_BAR_MENU_OPEN_HEIGHT_DELAY_MS,
    .menu_divider_duration_ms      = STATUS_BAR_MENU_DIVIDER_DURATION_MS,
    .menu_divider_delay_ms         = STATUS_BAR_MENU_DIVIDER_DELAY_MS,
    .menu_close_height_duration_ms = STATUS_BAR_MENU_CLOSE_HEIGHT_DURATION_MS,
    .menu_close_height_delay_ms    = STATUS_BAR_MENU_CLOSE_HEIGHT_DELAY_MS,
    .menu_close_width_duration_ms  = STATUS_BAR_MENU_CLOSE_WIDTH_DURATION_MS,
    .menu_close_width_delay_ms     = STATUS_BAR_MENU_CLOSE_WIDTH_DELAY_MS,
};

void status_bar_create() {
    /* 挂到顶层图层：所有页面共用一条状态栏，只在开机时创建一次 */
    if (bar != NULL) {
        /* 语言可能在设置页切换过，回到热成像页时同步一次依赖语言的文本 */
        apply_battery_text();
        return;
    }

    init_styles();

    is_menu_open = false;
    is_sd_inserted = task_sd_is_mounted();
    is_usb_connected = task_usb_is_active();

    bar = lv_obj_create(lv_layer_top());
    lv_obj_null_on_delete(&bar);
    lv_obj_set_scrollbar_mode(bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(bar, &bar_style, LV_STATE_DEFAULT);
    lv_obj_set_height(bar, STATUS_BAR_COLLAPSED_HEIGHT);
    lv_obj_add_event_cb(bar, status_bar_delete_event_cb, LV_EVENT_DELETE, NULL);

    /* 顶部状态行：图标靠左、电压靠右，展开成菜单时它固定在表头不参与重排 */
    status_row = lv_obj_create(bar);
    lv_obj_null_on_delete(&status_row);
    lv_obj_remove_style_all(status_row);
    lv_obj_remove_flag(status_row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(status_row, lv_pct(100), STATUS_BAR_COLLAPSED_HEIGHT);
    lv_obj_align(status_row, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_pad_left(status_row, STATUS_BAR_PAD_HOR, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(status_row, STATUS_BAR_PAD_HOR, LV_STATE_DEFAULT);

    /* 图标资源本身是原生 16x16 A8 蒙版（抗锯齿已烘进 alpha）：不要设 scale，
       否则退回 LVGL 运行时变换路径，0.5 倍整数比会退化成最近邻抽点 */
    sd_ico = lv_image_create(status_row);
    lv_obj_null_on_delete(&sd_ico);
    LV_IMG_DECLARE(img_SD_card);
    lv_image_set_src(sd_ico, &img_SD_card);
    lv_obj_set_size(sd_ico, STATUS_BAR_ICON_SIZE, STATUS_BAR_ICON_SIZE);
    lv_obj_set_style_image_recolor(sd_ico, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(sd_ico, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_align(sd_ico, LV_ALIGN_LEFT_MID, 0, 0);

    /* USB 图标跟在 SD 图标右侧；SD 未插入时自己占最左边 */
    usb_ico = lv_image_create(status_row);
    lv_obj_null_on_delete(&usb_ico);
    LV_IMG_DECLARE(img_USB);
    lv_image_set_src(usb_ico, &img_USB);
    lv_obj_set_size(usb_ico, STATUS_BAR_ICON_SIZE, STATUS_BAR_ICON_SIZE);
    lv_obj_set_style_image_recolor(usb_ico, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(usb_ico, LV_OPA_COVER, LV_STATE_DEFAULT);
    usb_x_offset = usb_icon_offset();
    lv_obj_align(usb_ico, LV_ALIGN_LEFT_MID, usb_x_offset, 0);

    battery_text = lv_label_create(status_row);
    lv_obj_null_on_delete(&battery_text);
    lv_obj_add_style(battery_text, &battery_text_style, LV_STATE_DEFAULT);
    /* 标签宽度固定后文字靠右，右边缘位置不随文案长度变化 */
    lv_obj_set_style_text_align(battery_text, LV_TEXT_ALIGN_RIGHT, LV_STATE_DEFAULT);
    lv_label_set_long_mode(battery_text, LV_LABEL_LONG_CLIP);
    lv_obj_align(battery_text, LV_ALIGN_RIGHT_MID, 0, 0);
    battery_text_width = 0;

    if (is_sd_inserted) {
        lv_obj_remove_flag(sd_ico, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(sd_ico, LV_OPA_COVER, LV_STATE_DEFAULT);
    } else {
        lv_obj_add_flag(sd_ico, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(sd_ico, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    }

    if (is_usb_connected) {
        lv_obj_remove_flag(usb_ico, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(usb_ico, LV_OPA_COVER, LV_STATE_DEFAULT);
    } else {
        lv_obj_add_flag(usb_ico, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(usb_ico, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    }

    /* 表头与菜单之间的分割线，展开时从中心向两侧长出 */
    divider = lv_obj_create(bar);
    lv_obj_null_on_delete(&divider);
    lv_obj_remove_style_all(divider);
    lv_obj_remove_flag(divider, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(divider, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(divider, 1, 1);
    lv_obj_align(divider, LV_ALIGN_TOP_MID, 0, STATUS_BAR_DIVIDER_TOP);
    lv_obj_set_style_bg_color(divider, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, LV_STATE_DEFAULT);

    apply_battery_text();
    start_enter_anim();

    /* time_text = lv_label_create(bar);
    lv_obj_null_on_delete(&time_text);
    lv_label_set_text(time_text,  "12:00:00");
    updata_time_timer = lv_timer_create(updata_time, 200, NULL); */
}


static void init_styles() {
    static bool styles_initialized = false;

    if (styles_initialized) return;

    lv_style_init(&bar_style);
    lv_style_set_pad_all(&bar_style, 0);
    lv_style_set_height(&bar_style, STATUS_BAR_COLLAPSED_HEIGHT);
    lv_style_set_align(&bar_style, LV_ALIGN_TOP_MID);
    lv_style_set_y(&bar_style, 2);
    lv_style_set_radius(&bar_style, STATUS_BAR_COLLAPSED_RADIUS);
    /* 不能开 clip_corner：LVGL 会为带圆角+子对象的容器每帧申请两块 ARGB 圆角图层，
       展开后 168×18×4 一条就近 12KB，44KB 的 LVGL 堆扛不住（子对象都在圆角内，无需裁剪） */
    lv_style_set_clip_corner(&bar_style, false);
    lv_style_set_bg_color(&bar_style, lv_color_hex(UI_COLOR_SURFACE));
    lv_style_set_bg_opa(&bar_style, LV_OPA_90);
    lv_style_set_border_color(&bar_style, lv_color_hex(UI_COLOR_DIVIDER));
    lv_style_set_border_width(&bar_style, 1);
    lv_style_set_border_opa(&bar_style, LV_OPA_COVER);
    lv_style_set_shadow_width(&bar_style, 0);

    /* 使用等宽数字字体，避免电压数值跳动导致宽度频繁变化 */
    lv_style_init(&battery_text_style);
    lv_style_set_text_font(&battery_text_style, &ui_font_mono_14);
    lv_style_set_text_color(&battery_text_style, lv_color_hex(UI_COLOR_TEXT));

    styles_initialized = true;
}

static int32_t calc_bar_width(bool with_sd, bool with_usb) {
    if (bar == NULL || battery_text == NULL) return 0;

    lv_obj_update_layout(battery_text);
    int32_t text_w = lv_obj_get_width(battery_text);
    int32_t content_w = text_w;
    if (with_sd) {
        content_w += STATUS_BAR_ICON_SIZE + STATUS_BAR_ICON_TEXT_GAP;
    }
    if (with_usb) {
        content_w += STATUS_BAR_ICON_SIZE + STATUS_BAR_ICON_TEXT_GAP;
    }
    return content_w + STATUS_BAR_PAD_HOR * 2;
}

static void update_bar_width_immediate(void) {
    if (bar == NULL || is_menu_open || is_notify_open) return;
    int32_t target_w = calc_bar_width(is_sd_inserted, is_usb_connected);
    if (target_w > 0) {
        lv_obj_set_width(bar, target_w);
    }
}

/* USB 图标在内容区里的左边偏移：SD 图标可见时要让出它的位置 */
static int32_t usb_icon_offset(void) {
    return is_sd_inserted ? (int32_t)(STATUS_BAR_ICON_SIZE + STATUS_BAR_ICON_TEXT_GAP) : 0;
}

static void usb_icon_set_x(int32_t x) {
    usb_x_offset = x;
    if (usb_ico != NULL) {
        lv_obj_align(usb_ico, LV_ALIGN_LEFT_MID, x, 0);
    }
}

/* 图标是否真的显示着（没被隐藏且透明度非零） */
static bool icon_is_visible(lv_obj_t *ico) {
    return (ico != NULL)
        && !lv_obj_has_flag(ico, LV_OBJ_FLAG_HIDDEN)
        && (lv_obj_get_style_opa(ico, LV_STATE_DEFAULT) > LV_OPA_TRANSP);
}

static void apply_battery_text(void) {
    if (battery_text == NULL) return;

    char buffer[24];
    const char *charging_text = i18n_get(I18N_STR_CHARGING);
    const char *new_text = NULL;
    int32_t fixed_w;

    snprintf(buffer, sizeof(buffer), "%0.2fV", last_battery_voltage);

    if (last_battery_state == BATTERY_STATE_DISCHARGING) {
        new_text = buffer;
        lv_obj_set_style_text_color(battery_text, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    } else if (last_battery_state == BATTERY_STATE_CHARGING) {
        new_text = charging_text;
        lv_obj_set_style_text_color(battery_text, lv_color_hex(UI_COLOR_OK), LV_STATE_DEFAULT);
    }

    /* 电压与充电文案取较大宽度固定给标签：两种状态来回切换时灵动岛宽度保持不变 */
    fixed_w = LV_MAX(lv_text_get_width(buffer, strlen(buffer), &ui_font_mono_14, 0),
                     lv_text_get_width(charging_text, strlen(charging_text), &ui_font_mono_14, 0));
    if (fixed_w < 1) fixed_w = 1;
    if (fixed_w != battery_text_width) {
        battery_text_width = fixed_w;
        lv_obj_set_width(battery_text, fixed_w);
        if (!width_anim_running()) {
            update_bar_width_immediate();
        }
    }

    if (new_text == NULL) return;

    const char *old_text = lv_label_get_text(battery_text);
    if (old_text == NULL || strcmp(old_text, new_text) != 0) {
        lv_label_set_text(battery_text, new_text);
    }
}

void status_bar_updata_battery_ico(float battery_voltage,  battery_state_t battery_state) {
    lv_lock();

    last_battery_voltage = battery_voltage;
    last_battery_state = battery_state;
    apply_battery_text();

    lv_unlock();
}

void status_bar_refresh_text(void) {
    apply_battery_text();
}

/* 状态栏宽度动画是否在跑：直接问 LVGL，不用自己维护标志位
   （动画被 lv_anim_delete 打断时不会走完成回调，标志位会永久停在 true） */
static bool width_anim_running(void) {
    return (bar != NULL) && (lv_anim_get(bar, anim_bar_width_cb) != NULL);
}

/* 状态栏宽度补间：永远从当前宽度出发，先删掉旧动画再取宽度，
   否则被打断的动画会把宽度停在中间值、也不会再对齐到目标宽度 */
static void start_width_anim(int32_t to, uint32_t duration, uint32_t delay, bool expand) {
    lv_anim_t width_anim;
    int32_t from;

    if (bar == NULL) return;

    lv_anim_delete(bar, anim_bar_width_cb);
    lv_obj_update_layout(bar);
    from = lv_obj_get_width(bar);


    lv_anim_init(&width_anim);
    lv_anim_set_var(&width_anim, bar);
    lv_anim_set_values(&width_anim, from, to);
    lv_anim_set_duration(&width_anim, duration);
    lv_anim_set_delay(&width_anim, delay);
    if (expand) {
        if (is_menu_open || is_notify_open) {
            anim_path_bezier3_create(&width_anim,
                                     anim_config.menu_open_bezier.x1, anim_config.menu_open_bezier.y1,
                                     anim_config.menu_open_bezier.x2, anim_config.menu_open_bezier.y2);
        } else {
            anim_path_bezier3_create(&width_anim,
                                     anim_config.expand_bezier.x1, anim_config.expand_bezier.y1,
                                     anim_config.expand_bezier.x2, anim_config.expand_bezier.y2);
        }
    } else {
        anim_path_bezier3_create(&width_anim,
                                 anim_config.collapse_bezier.x1, anim_config.collapse_bezier.y1,
                                 anim_config.collapse_bezier.x2, anim_config.collapse_bezier.y2);
    }
    lv_anim_set_path_cb(&width_anim, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&width_anim, anim_bar_width_cb);
    lv_anim_set_completed_cb(&width_anim, anim_bar_width_completed_cb);
    lv_anim_start(&width_anim);
}

/* 面板高度补间：圆角随高度一起从胶囊过渡到面板圆角 */
static void start_height_anim(int32_t from, int32_t to, uint32_t duration, uint32_t delay, bool expand) {
    lv_anim_t height_anim;

    if (bar == NULL) return;

    lv_anim_delete(bar, anim_bar_height_cb);

    lv_anim_init(&height_anim);
    lv_anim_set_var(&height_anim, bar);
    lv_anim_set_values(&height_anim, from, to);
    lv_anim_set_duration(&height_anim, duration);
    lv_anim_set_delay(&height_anim, delay);
    if (expand) {
        anim_path_bezier3_create(&height_anim,
                                 anim_config.menu_open_height_bezier.x1, anim_config.menu_open_height_bezier.y1,
                                 anim_config.menu_open_height_bezier.x2, anim_config.menu_open_height_bezier.y2);
    } else {
        anim_path_bezier3_create(&height_anim,
                                 anim_config.menu_close_bezier.x1, anim_config.menu_close_bezier.y1,
                                 anim_config.menu_close_bezier.x2, anim_config.menu_close_bezier.y2);
    }
    lv_anim_set_path_cb(&height_anim, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&height_anim, anim_bar_height_cb);
    lv_anim_start(&height_anim);
}

/* 分割线宽度补间：从中心向两侧长出，收起时原路缩回 */
static void start_divider_anim(int32_t to, uint32_t duration, uint32_t delay, bool expand) {
    lv_anim_t divider_anim;

    if (divider == NULL) return;

    lv_anim_delete(divider, anim_divider_width_cb);

    lv_anim_init(&divider_anim);
    lv_anim_set_var(&divider_anim, divider);
    lv_anim_set_values(&divider_anim, lv_obj_get_width(divider), to);
    lv_anim_set_duration(&divider_anim, duration);
    lv_anim_set_delay(&divider_anim, delay);
    if (expand) {
        anim_path_bezier3_create(&divider_anim,
                                 anim_config.menu_open_height_bezier.x1, anim_config.menu_open_height_bezier.y1,
                                 anim_config.menu_open_height_bezier.x2, anim_config.menu_open_height_bezier.y2);
    } else {
        anim_path_bezier3_create(&divider_anim,
                                 anim_config.menu_close_bezier.x1, anim_config.menu_close_bezier.y1,
                                 anim_config.menu_close_bezier.x2, anim_config.menu_close_bezier.y2);
    }
    lv_anim_set_path_cb(&divider_anim, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&divider_anim, anim_divider_width_cb);
    lv_anim_start(&divider_anim);
}

/* 图标淡入/淡出；淡出结束后由完成回调隐藏对象 */
static void start_icon_fade(lv_obj_t *ico, bool show) {
    lv_anim_t opa_anim;
    int32_t current_opa;

    if (ico == NULL) return;

    current_opa = icon_is_visible(ico) ? lv_obj_get_style_opa(ico, LV_STATE_DEFAULT) : LV_OPA_TRANSP;

    if (show) {
        lv_obj_remove_flag(ico, LV_OBJ_FLAG_HIDDEN);
        lv_anim_init(&opa_anim);
        lv_anim_set_var(&opa_anim, ico);
        lv_anim_set_values(&opa_anim, current_opa, LV_OPA_COVER);
        lv_anim_set_duration(&opa_anim, anim_config.icon_show_duration_ms);
        lv_anim_set_delay(&opa_anim, anim_config.icon_show_delay_ms);
        anim_path_bezier3_create(&opa_anim,
                                 anim_config.icon_show_bezier.x1, anim_config.icon_show_bezier.y1,
                                 anim_config.icon_show_bezier.x2, anim_config.icon_show_bezier.y2);
        lv_anim_set_path_cb(&opa_anim, anim_path_bezier3_cb);
        lv_anim_set_exec_cb(&opa_anim, anim_icon_opa_cb);
        lv_anim_start(&opa_anim);
    } else if (current_opa > LV_OPA_TRANSP) {
        lv_anim_init(&opa_anim);
        lv_anim_set_var(&opa_anim, ico);
        lv_anim_set_values(&opa_anim, current_opa, LV_OPA_TRANSP);
        lv_anim_set_duration(&opa_anim, anim_config.icon_hide_duration_ms);
        anim_path_bezier3_create(&opa_anim,
                                 anim_config.icon_hide_bezier.x1, anim_config.icon_hide_bezier.y1,
                                 anim_config.icon_hide_bezier.x2, anim_config.icon_hide_bezier.y2);
        lv_anim_set_path_cb(&opa_anim, anim_path_bezier3_cb);
        lv_anim_set_exec_cb(&opa_anim, anim_icon_opa_cb);
        lv_anim_set_completed_cb(&opa_anim, anim_icon_hide_completed_cb);
        lv_anim_start(&opa_anim);
    } else {
        lv_obj_set_style_opa(ico, LV_OPA_TRANSP, LV_STATE_DEFAULT);
        lv_obj_add_flag(ico, LV_OBJ_FLAG_HIDDEN);
    }
}

/* USB 图标让位/归位补间：与宽度动画同曲线同时长，保证图标和文字的间距全程不变 */
static void start_usb_x_anim(int32_t to, uint32_t duration, uint32_t delay, bool expand) {
    lv_anim_t x_anim;

    if (usb_ico == NULL) return;

    lv_anim_init(&x_anim);
    lv_anim_set_var(&x_anim, usb_ico);
    lv_anim_set_values(&x_anim, usb_x_offset, to);
    lv_anim_set_duration(&x_anim, duration);
    lv_anim_set_delay(&x_anim, delay);
    if (expand) {
        anim_path_bezier3_create(&x_anim,
                                 anim_config.expand_bezier.x1, anim_config.expand_bezier.y1,
                                 anim_config.expand_bezier.x2, anim_config.expand_bezier.y2);
    } else {
        anim_path_bezier3_create(&x_anim,
                                 anim_config.collapse_bezier.x1, anim_config.collapse_bezier.y1,
                                 anim_config.collapse_bezier.x2, anim_config.collapse_bezier.y2);
    }
    lv_anim_set_path_cb(&x_anim, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&x_anim, anim_icon_x_cb);
    lv_anim_start(&x_anim);
}

/* 某个图标的可见状态变化后统一处理：图标淡入/淡出、状态栏宽度补间，
   USB 图标同时做让位/归位补间（两者同曲线同时长，间距全程不变） */
static void refresh_icons(lv_obj_t *ico, bool show) {
    int32_t target_w;
    uint32_t duration;
    uint32_t delay = 0;
    bool was_visible;

    if (bar == NULL || ico == NULL) return;

    was_visible = icon_is_visible(ico);

    /* 只中断"这次变化"涉及的动画：另一个图标可能正处在入场渐显（延迟 280 ms）里，
       一并删掉会把它的透明度永久留在 0（实测开机时 USB 枚举事件正好撞上 SD 的入场动画） */
    lv_anim_delete(ico, anim_icon_opa_cb);
    if (usb_ico != NULL) {
        lv_anim_delete(usb_ico, anim_icon_x_cb);
    }

    if (show) {
        duration = anim_config.expand_duration_ms;
    } else {
        duration = anim_config.collapse_duration_ms;
        /* 图标本来就是隐藏的（比如开机时就没插卡）：不需要等渐隐，直接收窄 */
        if (was_visible) {
            delay = anim_config.collapse_delay_ms;
        }
    }

    /* 先算目标宽度：内部会刷新布局，start_width_anim 里读到的当前宽度才是准的 */
    target_w = calc_bar_width(is_sd_inserted, is_usb_connected);

    start_icon_fade(ico, show);
    /* 菜单/通知展开中不叠加宽度动画：收起动画结束时按最新图标状态重新对齐 */
    if (!is_menu_open && !is_notify_open) {
        start_width_anim(target_w, duration, delay, show);
    }
    start_usb_x_anim(usb_icon_offset(), duration, delay, show);
}

void status_bar_updata_sd_card_ico(bool inserted) {
    lv_lock();

    if (bar == NULL || sd_ico == NULL) {
        is_sd_inserted = inserted;
        lv_unlock();
        return;
    }

    if (inserted == is_sd_inserted) {
        lv_unlock();
        return;
    }
    is_sd_inserted = inserted;

    /* SD 图标在左，它出现/消失会带动 USB 图标让位/归位 */
    refresh_icons(sd_ico, inserted);

    lv_unlock();
}

void status_bar_updata_usb_ico(bool connected) {
    lv_lock();

    if (bar == NULL || usb_ico == NULL) {
        is_usb_connected = connected;
        lv_unlock();
        return;
    }

    if (connected == is_usb_connected) {
        lv_unlock();
        return;
    }
    is_usb_connected = connected;

    refresh_icons(usb_ico, connected);

    lv_unlock();
}

void status_bar_set_anim_config(const status_bar_anim_config_t *config) {
    if (config == NULL) return;
    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        lv_lock();
        anim_config = *config;
        lv_unlock();
    } else {
        anim_config = *config;
    }
}

void status_bar_get_anim_config(status_bar_anim_config_t *config) {
    if (config == NULL) return;
    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        lv_lock();
        *config = anim_config;
        lv_unlock();
    } else {
        *config = anim_config;
    }
}

lv_obj_t *status_bar_menu_area(void) {
    return bar;
}

bool status_bar_menu_is_open(void) {
    return is_menu_open;
}

void status_bar_set_visible(bool visible) {
    if (bar == NULL) return;

    if (visible) {
        lv_obj_remove_flag(bar, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
    }
}

static void notify_stop_hide_timer(void) {
    if (notify_hide_timer != NULL) {
        lv_timer_delete(notify_hide_timer);
        notify_hide_timer = NULL;
    }
}

static void notify_stop_teardown_timer(void) {
    if (notify_teardown_timer != NULL) {
        lv_timer_delete(notify_teardown_timer);
        notify_teardown_timer = NULL;
    }
}

static void notify_stop_finish_timer(void) {
    if (notify_finish_timer != NULL) {
        lv_timer_delete(notify_finish_timer);
        notify_finish_timer = NULL;
    }
}

static void notify_stop_timers(void) {
    notify_stop_hide_timer();
    notify_stop_teardown_timer();
    notify_stop_finish_timer();
    if (notify_retry_timer != NULL) {
        lv_timer_delete(notify_retry_timer);
        notify_retry_timer = NULL;
    }
}

/* 删除拍照通知的相框/状态槽/扫描条；缩略图有效标志保留给排队中的完成通知 */
static void notify_photo_visuals_destroy(void) {
    notify_stop_finish_timer();

    if (notify_scan_track != NULL) {
        lv_obj_delete(notify_scan_track);
    }
    notify_scan_track = NULL;
    notify_scan_comet = NULL;
    notify_scan_fill = NULL;

    if (notify_thumb_frame != NULL) {
        lv_obj_delete(notify_thumb_frame);
    }
    notify_thumb_frame = NULL;
    notify_thumb = NULL;

    if (notify_status_slot != NULL) {
        if (notify_spinner != NULL && lv_obj_get_parent(notify_spinner) == notify_status_slot) {
            notify_spinner = NULL;
        }
        if (notify_check != NULL) {
            notify_check = NULL;
        }
        lv_obj_delete(notify_status_slot);
        notify_status_slot = NULL;
    }

    notify_photo_active = false;
    notify_photo_loading = false;
}

/* 通知行是 bar 的子对象，删行时 label/spinner/缩略图一起释放 */
static void notify_destroy_row(void) {
    notify_photo_visuals_destroy();

    notify_label = NULL;
    notify_spinner = NULL;
    notify_thumb = NULL;
    /* 菜单接管时只销毁行，不能丢缩略图有效标志，否则排队中的保存完成通知会丢图 */
    if (notify_row != NULL) {
        lv_obj_delete(notify_row);
        notify_row = NULL;
    }
}

/* 缓存本次拍摄的缩略图：静态缓冲保证换图后立即重绘，不额外分配 */
static void notify_set_thumb(const RGB888_t *rgb) {
    if (rgb == NULL) {
        notify_thumb_valid = false;
        return;
    }

    memcpy(notify_thumb_buf, rgb, sizeof(notify_thumb_buf));
    notify_thumb_dsc = (lv_image_dsc_t){
        .header.cf = LV_COLOR_FORMAT_RGB888,
        .header.magic = LV_IMAGE_HEADER_MAGIC,
        .header.w = STATUS_BAR_NOTIFY_THUMB_W,
        .header.h = STATUS_BAR_NOTIFY_THUMB_H,
        .data_size = sizeof(notify_thumb_buf),
        .data = notify_thumb_buf,
    };
    notify_thumb_valid = true;
}

/* 缩略图相框：圆角深色底 + 1px 描边，让 32x24 原生缩略图看起来像一张小照片 */
static void notify_thumb_frame_ensure(void) {
    if (notify_row == NULL) return;

    if (notify_thumb_frame == NULL) {
        notify_thumb_frame = lv_obj_create(notify_row);
        lv_obj_null_on_delete(&notify_thumb_frame);
        lv_obj_remove_style_all(notify_thumb_frame);
        lv_obj_remove_flag(notify_thumb_frame, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(notify_thumb_frame, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(notify_thumb_frame, STATUS_BAR_NOTIFY_THUMB_FRAME_W, STATUS_BAR_NOTIFY_THUMB_FRAME_H);
        lv_obj_set_style_radius(notify_thumb_frame, 5, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(notify_thumb_frame, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(notify_thumb_frame, LV_OPA_COVER, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(notify_thumb_frame, 1, LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(notify_thumb_frame, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
        lv_obj_set_style_border_opa(notify_thumb_frame, LV_OPA_COVER, LV_STATE_DEFAULT);
        lv_obj_set_style_pad_all(notify_thumb_frame, 2, LV_STATE_DEFAULT);
    }

    if (notify_thumb == NULL) {
        notify_thumb = lv_image_create(notify_thumb_frame);
        lv_obj_null_on_delete(&notify_thumb);
        lv_obj_remove_flag(notify_thumb, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_pad_all(notify_thumb, 0, LV_STATE_DEFAULT);
        lv_obj_set_size(notify_thumb, STATUS_BAR_NOTIFY_THUMB_W, STATUS_BAR_NOTIFY_THUMB_H);
        lv_obj_align(notify_thumb, LV_ALIGN_CENTER, 0, 0);
    }
    lv_image_set_src(notify_thumb, &notify_thumb_dsc);
    lv_obj_invalidate(notify_thumb);
}

/* 完成 ✓ 专用固定尺寸状态槽；loading 时留空，切换完成态时不重排整行 */
static lv_obj_t *notify_status_slot_ensure(void) {
    if (notify_status_slot == NULL && notify_row != NULL) {
        notify_status_slot = lv_obj_create(notify_row);
        lv_obj_null_on_delete(&notify_status_slot);
        lv_obj_remove_style_all(notify_status_slot);
        lv_obj_remove_flag(notify_status_slot, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(notify_status_slot, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(notify_status_slot, STATUS_BAR_NOTIFY_STATUS_SLOT, STATUS_BAR_NOTIFY_STATUS_SLOT);
    }
    return notify_status_slot;
}

static void notify_spinner_create(lv_obj_t *parent) {
    if (parent == NULL) return;

    notify_spinner = lv_spinner_create(parent);
    lv_obj_null_on_delete(&notify_spinner);
    lv_obj_remove_flag(notify_spinner, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(notify_spinner, STATUS_BAR_NOTIFY_SPINNER_SIZE, STATUS_BAR_NOTIFY_SPINNER_SIZE);
    lv_obj_set_style_pad_all(notify_spinner, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(notify_spinner, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_style_arc_width(notify_spinner, 0, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(notify_spinner, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_width(notify_spinner, 2, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(notify_spinner, lv_color_hex(UI_COLOR_ACCENT), LV_PART_INDICATOR);
    if (parent == notify_status_slot) {
        lv_obj_center(notify_spinner);
    }
}

static void notify_check_ensure(void) {
    if (notify_status_slot == NULL) return;

    if (notify_check == NULL) {
        notify_check = lv_label_create(notify_status_slot);
        lv_obj_null_on_delete(&notify_check);
        lv_obj_set_style_text_font(notify_check, LV_FONT_DEFAULT, LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(notify_check, lv_color_hex(UI_COLOR_OK), LV_STATE_DEFAULT);
        lv_label_set_text(notify_check, LV_SYMBOL_OK);
        lv_obj_center(notify_check);
    }
}

/* 扫描轨道挂在 bar 上，彗星和完成填充都是轨道的子对象，由轨道统一裁剪 */
static void notify_scan_create(int32_t y) {
    if (bar == NULL) return;

    if (notify_scan_track == NULL) {
        notify_scan_track = lv_obj_create(bar);
        lv_obj_null_on_delete(&notify_scan_track);
        lv_obj_remove_style_all(notify_scan_track);
        lv_obj_remove_flag(notify_scan_track, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(notify_scan_track, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(notify_scan_track, STATUS_BAR_NOTIFY_SCAN_W, STATUS_BAR_NOTIFY_SCAN_H);
        lv_obj_set_style_radius(notify_scan_track, 2, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(notify_scan_track, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(notify_scan_track, LV_OPA_COVER, LV_STATE_DEFAULT);
    }
    lv_obj_align(notify_scan_track, LV_ALIGN_TOP_MID, 0, y);

    if (notify_scan_fill == NULL) {
        notify_scan_fill = lv_obj_create(notify_scan_track);
        lv_obj_null_on_delete(&notify_scan_fill);
        lv_obj_remove_style_all(notify_scan_fill);
        lv_obj_remove_flag(notify_scan_fill, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(notify_scan_fill, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(notify_scan_fill, 0, 0);
        lv_obj_set_size(notify_scan_fill, 0, STATUS_BAR_NOTIFY_SCAN_H);
        lv_obj_set_style_radius(notify_scan_fill, 2, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(notify_scan_fill, lv_color_hex(UI_COLOR_OK), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(notify_scan_fill, LV_OPA_COVER, LV_STATE_DEFAULT);
    }

    if (notify_scan_comet == NULL) {
        notify_scan_comet = lv_obj_create(notify_scan_track);
        lv_obj_null_on_delete(&notify_scan_comet);
        lv_obj_remove_style_all(notify_scan_comet);
        lv_obj_remove_flag(notify_scan_comet, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(notify_scan_comet, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(notify_scan_comet, STATUS_BAR_NOTIFY_SCAN_COMET_W, STATUS_BAR_NOTIFY_SCAN_H);
        /* 左端 transparent、右端 accent：扫描头在右，拖尾在左 */
        lv_obj_set_style_radius(notify_scan_comet, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(notify_scan_comet, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(notify_scan_comet, LV_OPA_COVER, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_main_opa(notify_scan_comet, LV_OPA_TRANSP, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_grad_color(notify_scan_comet, lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);
        lv_obj_set_style_bg_grad_opa(notify_scan_comet, LV_OPA_COVER, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_grad_dir(notify_scan_comet, LV_GRAD_DIR_HOR, LV_STATE_DEFAULT);
        lv_obj_set_x(notify_scan_comet, -(int32_t)STATUS_BAR_NOTIFY_SCAN_COMET_W);
    }
}

static void notify_scan_start(void) {
    lv_anim_t scan_anim;

    if (notify_scan_comet == NULL || notify_scan_fill == NULL) return;

    notify_scan_stop();
    lv_obj_set_width(notify_scan_fill, 0);
    lv_obj_set_x(notify_scan_comet, -(int32_t)STATUS_BAR_NOTIFY_SCAN_COMET_W);
    lv_anim_delete(notify_scan_comet, anim_icon_opa_cb);
    lv_obj_set_style_opa(notify_scan_comet, LV_OPA_COVER, LV_STATE_DEFAULT);

    lv_anim_init(&scan_anim);
    lv_anim_set_var(&scan_anim, notify_scan_comet);
    lv_anim_set_values(&scan_anim, -(int32_t)STATUS_BAR_NOTIFY_SCAN_COMET_W,
                       (int32_t)STATUS_BAR_NOTIFY_SCAN_W);
    lv_anim_set_duration(&scan_anim, STATUS_BAR_NOTIFY_SCAN_DURATION);
    lv_anim_set_delay(&scan_anim, STATUS_BAR_NOTIFY_SCAN_DELAY);
    lv_anim_set_repeat_count(&scan_anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&scan_anim, lv_anim_path_linear);
    lv_anim_set_exec_cb(&scan_anim, anim_scan_x_cb);
    lv_anim_start(&scan_anim);
}

static void notify_scan_stop(void) {
    if (notify_scan_comet != NULL) {
        lv_anim_delete(notify_scan_comet, anim_scan_x_cb);
    }
}

/* 保存完成：彗星淡出，绿色填充条扫满轨道 */
static void notify_scan_complete(bool animate) {
    lv_anim_t fill_anim;
    int32_t from_w;

    notify_scan_stop();
    if (notify_scan_fill == NULL) return;

    lv_anim_delete(notify_scan_fill, anim_scan_fill_cb);
    if (!animate) {
        lv_obj_set_width(notify_scan_fill, STATUS_BAR_NOTIFY_SCAN_W);
        return;
    }

    from_w = lv_obj_get_width(notify_scan_fill);
    if (from_w < 0) from_w = 0;

    lv_anim_init(&fill_anim);
    lv_anim_set_var(&fill_anim, notify_scan_fill);
    lv_anim_set_values(&fill_anim, from_w, (int32_t)STATUS_BAR_NOTIFY_SCAN_W);
    lv_anim_set_duration(&fill_anim, STATUS_BAR_NOTIFY_SCAN_FILL_MS);
    lv_anim_set_path_cb(&fill_anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&fill_anim, anim_scan_fill_cb);
    lv_anim_start(&fill_anim);

    if (notify_scan_comet != NULL) {
        start_obj_opa_anim(notify_scan_comet,
                           (int32_t)lv_obj_get_style_opa(notify_scan_comet, LV_STATE_DEFAULT),
                           LV_OPA_TRANSP, STATUS_BAR_NOTIFY_SCAN_FADE_MS, 0, &notify_fade_bezier);
    }
}

/* 建/更新消息行：按文本实测宽度决定单行还是换行，返回内容行高 */
static int32_t notify_apply_content(const char *text, bool loading, bool show_thumb) {
    lv_point_t size;
    int32_t avail_w;
    int32_t label_w;
    int32_t row_h;
    bool has_thumb;

    if (bar == NULL || text == NULL) return 0;

    if (notify_row == NULL) {
        notify_row = lv_obj_create(bar);
        lv_obj_null_on_delete(&notify_row);
        lv_obj_remove_style_all(notify_row);
        lv_obj_remove_flag(notify_row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(notify_row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_width(notify_row, lv_pct(100));
        lv_obj_align(notify_row, LV_ALIGN_TOP_MID, 0, STATUS_BAR_MENU_TOP);
        lv_obj_set_layout(notify_row, LV_LAYOUT_FLEX);
        lv_obj_set_flex_flow(notify_row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(notify_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_hor(notify_row, STATUS_BAR_NOTIFY_EDGE_PAD, LV_STATE_DEFAULT);
        lv_obj_set_style_pad_column(notify_row, STATUS_BAR_NOTIFY_SPINNER_GAP, LV_STATE_DEFAULT);
    }

    has_thumb = show_thumb && notify_thumb_valid;

    if (has_thumb) {
        notify_photo_active = true;
        notify_photo_loading = loading;
        if (loading) {
            notify_photo_loading_tick = lv_tick_get();
        }

        notify_thumb_frame_ensure();
        notify_status_slot_ensure();

        if (notify_spinner != NULL) {
            lv_obj_delete(notify_spinner);
            notify_spinner = NULL;
        }
        if (notify_check != NULL) {
            lv_obj_delete(notify_check);
            notify_check = NULL;
        }

        /* 保存中的动效交给底部扫描条，状态槽留空等完成时放 ✓ */
        if (!loading) {
            notify_check_ensure();
        }
    } else {
        notify_photo_visuals_destroy();

        if (loading) {
            if (notify_spinner == NULL) {
                notify_spinner_create(notify_row);
            }
        } else if (notify_spinner != NULL) {
            lv_obj_delete(notify_spinner);
            notify_spinner = NULL;
        }
    }

    if (notify_label == NULL) {
        notify_label = lv_label_create(notify_row);
        lv_obj_null_on_delete(&notify_label);
        lv_obj_set_style_text_font(notify_label, LV_FONT_DEFAULT, LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(notify_label, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
        lv_obj_set_style_text_align(notify_label, LV_TEXT_ALIGN_CENTER, LV_STATE_DEFAULT);
        lv_obj_set_style_text_opa(notify_label, LV_OPA_TRANSP, LV_STATE_DEFAULT);
        lv_obj_set_style_translate_y(notify_row, STATUS_BAR_NOTIFY_ROW_SHIFT, LV_STATE_DEFAULT);
        lv_label_set_long_mode(notify_label, LV_LABEL_LONG_WRAP);
    }
    lv_label_set_text(notify_label, text);

    if (has_thumb) {
        /* 固定顺序：相框、文字、状态槽；扫描条与它们共用同一条内容轴 */
        lv_obj_move_to_index(notify_thumb_frame, 0);
        lv_obj_move_to_index(notify_label, 1);
        lv_obj_move_to_index(notify_status_slot, 2);
    } else if (loading && notify_spinner != NULL) {
        lv_obj_move_to_index(notify_spinner, 0);
    }

    avail_w = STATUS_BAR_NOTIFY_CONTENT_W;
    if (has_thumb) {
        label_w = STATUS_BAR_NOTIFY_PHOTO_TEXT_W;
    } else {
        if (loading) {
            avail_w -= STATUS_BAR_NOTIFY_SPINNER_SIZE + STATUS_BAR_NOTIFY_SPINNER_GAP;
        }
        lv_text_get_size(&size, text, LV_FONT_DEFAULT, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        label_w = (size.x <= avail_w) ? size.x : avail_w;
    }
    if (label_w < 1) label_w = 1;
    lv_obj_set_width(notify_label, label_w);

    lv_text_get_size(&size, text, LV_FONT_DEFAULT, 0, 0, label_w, LV_TEXT_FLAG_NONE);
    row_h = LV_MAX(size.y, STATUS_BAR_MENU_ITEM_HEIGHT);
    if (has_thumb) {
        row_h = LV_MAX(row_h, STATUS_BAR_NOTIFY_THUMB_FRAME_H);
    }
    lv_obj_set_height(notify_row, row_h);
    lv_obj_align(notify_row, LV_ALIGN_TOP_MID, 0, STATUS_BAR_MENU_TOP);

    if (has_thumb) {
        notify_scan_create(STATUS_BAR_MENU_TOP + row_h + STATUS_BAR_NOTIFY_SCAN_GAP);
        if (loading) {
            notify_scan_start();
        } else {
            notify_scan_complete(false);
        }
    }

    return row_h;
}

/* 保存完成：扫描条转绿色填充，文字淡出换文案，状态槽出现 ✓，最后启动自动收起 */
static void notify_photo_finish(const char *text, uint32_t duration_ms) {
    int32_t text_opa;

    if (bar == NULL || notify_row == NULL || notify_label == NULL || !notify_photo_active) {
        status_bar_notify_show_internal(text, duration_ms, false, true, notify_thumb_valid);
        return;
    }

    strncpy(notify_finish_text, text, sizeof(notify_finish_text) - 1);
    notify_finish_text[sizeof(notify_finish_text) - 1] = '\0';
    notify_finish_duration = duration_ms;

    notify_photo_loading = false;
    notify_is_loading = false;
    notify_stop_finish_timer();

    notify_scan_complete(true);

    text_opa = (int32_t)lv_obj_get_style_text_opa(notify_label, LV_STATE_DEFAULT);
    start_text_opa_anim(notify_label, text_opa, LV_OPA_TRANSP,
                        STATUS_BAR_NOTIFY_DONE_TEXT_FADE, 0, &notify_fade_bezier);

    notify_finish_timer = lv_timer_create(notify_finish_timer_cb, STATUS_BAR_NOTIFY_DONE_SWAP_MS, NULL);
    lv_timer_set_repeat_count(notify_finish_timer, 1);
}

static void notify_finish_timer_cb(lv_timer_t * t) {
    uint32_t duration;

    lv_timer_delete(t);
    notify_finish_timer = NULL;

    if (notify_row == NULL || notify_label == NULL || !notify_photo_active) return;

    lv_label_set_text(notify_label, notify_finish_text);
    start_text_opa_anim(notify_label, LV_OPA_TRANSP, LV_OPA_COVER,
                        STATUS_BAR_NOTIFY_DONE_TEXT_IN, 0, &notify_fade_bezier);

    if (notify_spinner != NULL) {
        lv_obj_delete(notify_spinner);
        notify_spinner = NULL;
    }

    notify_check_ensure();
    if (notify_check != NULL) {
        lv_obj_set_style_text_opa(notify_check, LV_OPA_TRANSP, LV_STATE_DEFAULT);
        start_text_opa_anim(notify_check, LV_OPA_TRANSP, LV_OPA_COVER,
                            STATUS_BAR_NOTIFY_DONE_TEXT_IN, 0, &notify_fade_bezier);
    }

    duration = (notify_finish_duration == 0U) ? STATUS_BAR_NOTIFY_DEFAULT_DURATION : notify_finish_duration;
    duration = LV_MIN(duration, STATUS_BAR_NOTIFY_MAX_DURATION);
    notify_stop_hide_timer();
    notify_hide_timer = lv_timer_create(notify_hide_timer_cb, duration + STATUS_BAR_NOTIFY_EXPAND_EXTRA, NULL);
    lv_timer_set_repeat_count(notify_hide_timer, 1);
}

static void notify_done_delay_timer_cb(lv_timer_t * t) {
    lv_timer_delete(t);
    notify_finish_timer = NULL;

    if (bar == NULL || notify_row == NULL || !notify_photo_active || !notify_photo_loading) return;

    notify_photo_finish(notify_finish_text, notify_finish_duration);
}

/* 灵动岛展开：宽度/高度/分割线与菜单同一套曲线，消息行随后淡入并归位 */
static void notify_start_expand_anim(int32_t target_height) {
    int32_t text_opa;
    int32_t translate_y;

    if (bar == NULL) return;

    /* 展开态用不透明底：文字淡入淡出只重绘局部时，90% 半透明底会被重复混合成暗块 */
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_STATE_DEFAULT);

    text_opa = (notify_label != NULL) ? (int32_t)lv_obj_get_style_text_opa(notify_label, LV_STATE_DEFAULT)
                                      : LV_OPA_TRANSP;
    translate_y = (notify_row != NULL) ? lv_obj_get_style_translate_y(notify_row, LV_STATE_DEFAULT)
                                       : STATUS_BAR_NOTIFY_ROW_SHIFT;

    start_width_anim(STATUS_BAR_EXPANDED_WIDTH,
                     anim_config.menu_open_width_duration_ms,
                     anim_config.menu_open_width_delay_ms, true);
    start_height_anim(lv_obj_get_height(bar), target_height,
                      anim_config.menu_open_height_duration_ms,
                      anim_config.menu_open_height_delay_ms, true);
    start_divider_anim(STATUS_BAR_DIVIDER_WIDTH,
                       anim_config.menu_divider_duration_ms,
                       anim_config.menu_divider_delay_ms, true);
    start_text_opa_anim(notify_label, text_opa, LV_OPA_COVER,
                        STATUS_BAR_NOTIFY_FADE_DURATION, STATUS_BAR_NOTIFY_FADE_DELAY, &notify_fade_bezier);
    start_y_anim(notify_row, translate_y, 0,
                 STATUS_BAR_NOTIFY_FADE_DURATION, STATUS_BAR_NOTIFY_FADE_DELAY, &notify_fade_bezier);
}

/* 收起回胶囊：先淡出文字，面板缩回后用定时器收尾 */
static void notify_start_collapse(void) {
    int32_t text_opa;

    if (bar == NULL || !is_notify_open) return;

    notify_stop_hide_timer();
    notify_stop_finish_timer();

    text_opa = (notify_label != NULL) ? (int32_t)lv_obj_get_style_text_opa(notify_label, LV_STATE_DEFAULT)
                                      : LV_OPA_TRANSP;
    start_text_opa_anim(notify_label, text_opa, LV_OPA_TRANSP,
                        STATUS_BAR_NOTIFY_TEXT_HIDE, 0, &anim_config.menu_close_bezier);
    start_divider_anim(0, anim_config.menu_divider_duration_ms, 0, false);
    start_height_anim(lv_obj_get_height(bar), STATUS_BAR_COLLAPSED_HEIGHT,
                      anim_config.menu_close_height_duration_ms,
                      anim_config.menu_close_height_delay_ms, false);
    start_width_anim(calc_bar_width(is_sd_inserted, is_usb_connected),
                     anim_config.menu_close_width_duration_ms,
                     anim_config.menu_close_width_delay_ms, false);

    notify_stop_teardown_timer();
    notify_teardown_timer = lv_timer_create(notify_teardown_timer_cb, STATUS_BAR_NOTIFY_CLOSE_TOTAL, NULL);
    lv_timer_set_repeat_count(notify_teardown_timer, 1);
}

static void notify_hide_timer_cb(lv_timer_t * t) {
    lv_timer_delete(t);
    notify_hide_timer = NULL;
    /* 常驻的 loading 通知不自动收起，等它被下一条消息替换 */
    if (notify_is_loading) return;
    notify_start_collapse();
}

static void notify_teardown_timer_cb(lv_timer_t * t) {
    lv_timer_delete(t);
    notify_teardown_timer = NULL;

    is_notify_open = false;
    notify_is_loading = false;
    notify_stop_timers();
    notify_destroy_row();
    notify_thumb_valid = false;
    if (bar != NULL) {
        lv_obj_set_style_bg_opa(bar, LV_OPA_90, LV_STATE_DEFAULT);
    }
    update_bar_width_immediate();
    status_bar_set_visible(lv_screen_active() == get_thermal_layer());
}

/* 菜单占用时排队重试：菜单收起动画全部结束后再显示排队中的通知 */
static void notify_retry_timer_cb(lv_timer_t * t) {
    if (bar == NULL) {
        lv_timer_delete(t);
        notify_retry_timer = NULL;
        return;
    }
    if (is_menu_open) return;
    if (lv_anim_get(bar, anim_bar_width_cb) != NULL || lv_anim_get(bar, anim_bar_height_cb) != NULL) return;

    lv_timer_delete(t);
    notify_retry_timer = NULL;
    status_bar_notify_show_internal(notify_pending_text, notify_pending_duration, notify_pending_loading,
                                    notify_pending_short, notify_pending_thumb);
}

static void status_bar_notify_show_internal(const char *text, uint32_t duration_ms, bool loading, bool allow_short,
                                            bool show_thumb) {
    uint32_t duration;
    int32_t target_height;
    int32_t row_h;

    if (bar == NULL || text == NULL) return;

    /* 菜单展开期间状态栏归菜单用：先记下请求，等菜单收起后再显示 */
    if (is_menu_open) {
        strncpy(notify_pending_text, text, sizeof(notify_pending_text) - 1);
        notify_pending_text[sizeof(notify_pending_text) - 1] = '\0';
        notify_pending_duration = duration_ms;
        notify_pending_loading = loading;
        notify_pending_short = allow_short;
        notify_pending_thumb = show_thumb;
        if (notify_retry_timer == NULL) {
            notify_retry_timer = lv_timer_create(notify_retry_timer_cb, STATUS_BAR_NOTIFY_RETRY_INTERVAL, NULL);
        }
        return;
    }

    status_bar_set_visible(true);

    is_notify_open = true;
    notify_is_loading = loading;

    notify_stop_hide_timer();
    notify_stop_teardown_timer();
    notify_stop_finish_timer();

    /* 单例：已有通知行时复用，只更新文本/spinner/高度 */
    row_h = notify_apply_content(text, loading, show_thumb);
    if (notify_row == NULL) return;
    target_height = STATUS_BAR_MENU_TOP + row_h + STATUS_BAR_NOTIFY_BOTTOM_PAD;
    if (notify_photo_active) {
        target_height += STATUS_BAR_NOTIFY_SCAN_GAP + STATUS_BAR_NOTIFY_SCAN_H;
    }
    notify_start_expand_anim(target_height);

    if (loading) return;

    duration = (duration_ms == 0U) ? STATUS_BAR_NOTIFY_DEFAULT_DURATION : duration_ms;
    if (allow_short) {
        /* 短提示允许低于最短停留时间，用于紧跟在 loading 之后的简短结果 */
        duration = LV_MIN(duration, STATUS_BAR_NOTIFY_MAX_DURATION);
    } else {
        duration = LV_CLAMP(STATUS_BAR_NOTIFY_MIN_DURATION, duration, STATUS_BAR_NOTIFY_MAX_DURATION);
    }
    notify_hide_timer = lv_timer_create(notify_hide_timer_cb, duration + STATUS_BAR_NOTIFY_EXPAND_EXTRA, NULL);
    lv_timer_set_repeat_count(notify_hide_timer, 1);
}

void status_bar_notify_show(const char *text, uint32_t duration_ms) {
    status_bar_notify_show_internal(text, duration_ms, false, false, false);
}

void status_bar_notify_show_short(const char *text, uint32_t duration_ms) {
    status_bar_notify_show_internal(text, duration_ms, false, true, false);
}

void status_bar_notify_show_loading(const char *text) {
    status_bar_notify_show_internal(text, 0, true, false, false);
}

void status_bar_notify_show_photo_loading(const char *text, const RGB888_t *thumb) {
    notify_set_thumb(thumb);
    status_bar_notify_show_internal(text, 0, true, false, notify_thumb_valid);
}

void status_bar_notify_show_photo_done(const char *text, uint32_t duration_ms) {
    uint32_t elapsed;

    if (bar == NULL || text == NULL) return;

    /* 菜单占用、或 loading 卡片已经不在时，退化成静态完成卡片 */
    if (is_menu_open || !is_notify_open || !notify_photo_active || !notify_photo_loading) {
        status_bar_notify_show_internal(text, duration_ms, false, true, notify_thumb_valid);
        return;
    }

    /* 写卡很快时先等扫描条跑够最短展示时间，再进入完成动画 */
    elapsed = lv_tick_elaps(notify_photo_loading_tick);
    if (elapsed < STATUS_BAR_NOTIFY_PHOTO_MIN_MS) {
        strncpy(notify_finish_text, text, sizeof(notify_finish_text) - 1);
        notify_finish_text[sizeof(notify_finish_text) - 1] = '\0';
        notify_finish_duration = duration_ms;

        notify_stop_finish_timer();
        notify_finish_timer = lv_timer_create(notify_done_delay_timer_cb,
                                              STATUS_BAR_NOTIFY_PHOTO_MIN_MS - elapsed, NULL);
        lv_timer_set_repeat_count(notify_finish_timer, 1);
        return;
    }

    notify_photo_finish(text, duration_ms);
}

void status_bar_notify_hide_loading(void) {
    if (bar == NULL) return;

    /* 菜单展开时丢弃排队中的 loading 请求，避免菜单收起后又冒出来 */
    if (notify_pending_loading) {
        notify_pending_loading = false;
        notify_pending_thumb = false;
        notify_thumb_valid = false;
        if (notify_retry_timer != NULL) {
            lv_timer_delete(notify_retry_timer);
            notify_retry_timer = NULL;
        }
    }

    /* 只收起 loading，普通消息按自己的时长自动收起 */
    if (!is_notify_open || !notify_is_loading) return;

    notify_is_loading = false;
    notify_start_collapse();
}

/* 状态栏展开成菜单面板：宽度先"吸气"变宽，高度随后下展并回弹 */
void status_bar_menu_expand(void) {
    if (bar == NULL || is_menu_open) return;

    /* 菜单优先：通知直接撤掉，不播放收起动画 */
    if (is_notify_open) {
        notify_stop_hide_timer();
        notify_stop_teardown_timer();
        notify_destroy_row();
        is_notify_open = false;
        notify_is_loading = false;
    }

    is_menu_open = true;

    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_STATE_DEFAULT);

    start_width_anim(STATUS_BAR_EXPANDED_WIDTH,
                     anim_config.menu_open_width_duration_ms,
                     anim_config.menu_open_width_delay_ms, true);
    start_height_anim(lv_obj_get_height(bar), STATUS_BAR_EXPANDED_HEIGHT,
                      anim_config.menu_open_height_duration_ms,
                      anim_config.menu_open_height_delay_ms, true);
    start_divider_anim(STATUS_BAR_DIVIDER_WIDTH,
                       anim_config.menu_divider_duration_ms,
                       anim_config.menu_divider_delay_ms, true);
}

/* 收起回胶囊：先把分割线收掉，高度随后缩回，宽度最后补齐 */
void status_bar_menu_collapse(void) {
    if (bar == NULL || !is_menu_open) return;

    is_menu_open = false;

    start_divider_anim(0, anim_config.menu_divider_duration_ms, 0, false);
    start_height_anim(lv_obj_get_height(bar), STATUS_BAR_COLLAPSED_HEIGHT,
                      anim_config.menu_close_height_duration_ms,
                      anim_config.menu_close_height_delay_ms, false);
    start_width_anim(calc_bar_width(is_sd_inserted, is_usb_connected),
                     anim_config.menu_close_width_duration_ms,
                     anim_config.menu_close_width_delay_ms, false);
}

static void anim_bar_width_cb(void * var, int32_t v) {
    lv_obj_t * obj = (lv_obj_t *)var;
    if (v < 1) v = 1;
    lv_obj_set_width(obj, v);
}

static void anim_bar_width_completed_cb(lv_anim_t * a) {
    (void)a;
    update_bar_width_immediate();
    /* 宽度和 USB 图标位移是同步动画，这里兜底对齐一次，避免被打断后残留偏移 */
    usb_icon_set_x(usb_icon_offset());
    /* 菜单收起动画结束时恢复胶囊的半透明底 */
    if (bar != NULL && !is_menu_open && !is_notify_open) {
        lv_obj_set_style_bg_opa(bar, LV_OPA_90, LV_STATE_DEFAULT);
    }
}

static void anim_bar_height_cb(void * var, int32_t v) {
    lv_obj_t * obj = (lv_obj_t *)var;
    int32_t radius;

    if (v < 1) v = 1;
    lv_obj_set_height(obj, v);

    /* 回弹曲线会让 v 越过终点，圆角跟着夹在两种取值之间 */
    radius = lv_map(v, STATUS_BAR_COLLAPSED_HEIGHT, STATUS_BAR_EXPANDED_HEIGHT,
                    STATUS_BAR_COLLAPSED_RADIUS, STATUS_BAR_EXPANDED_RADIUS);
    radius = LV_CLAMP(STATUS_BAR_COLLAPSED_RADIUS, radius, STATUS_BAR_EXPANDED_RADIUS);
    lv_obj_set_style_radius(obj, radius, LV_STATE_DEFAULT);
}

static void anim_divider_width_cb(void * var, int32_t v) {
    lv_obj_t * obj = (lv_obj_t *)var;
    if (v < 1) v = 1;
    lv_obj_set_width(obj, v);
}

static void anim_icon_opa_cb(void * var, int32_t v) {
    lv_obj_t * obj = (lv_obj_t *)var;
    lv_opa_t opa = (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER);
    lv_obj_set_style_opa(obj, opa, LV_STATE_DEFAULT);
}

static void anim_icon_hide_completed_cb(lv_anim_t * a) {
    lv_obj_t * obj = (lv_obj_t *)a->var;
    if (obj == NULL) return;

    /* 只有该图标此刻仍然是"不可见"时才真正隐藏，避免和后一次插入的动画打架 */
    if (obj == sd_ico && !is_sd_inserted) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else if (obj == usb_ico && !is_usb_connected) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

static void anim_icon_x_cb(void * var, int32_t v) {
    (void)var;
    usb_icon_set_x(v);
}

static void anim_text_opa_cb(void * var, int32_t v) {
    lv_obj_t * obj = (lv_obj_t *)var;
    lv_opa_t opa = (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER);
    lv_obj_set_style_opa(obj, opa, LV_STATE_DEFAULT);
}

static void anim_notify_text_opa_cb(void * var, int32_t v) {
    lv_obj_t * obj = (lv_obj_t *)var;
    lv_opa_t opa = (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER);
    lv_obj_set_style_text_opa(obj, opa, LV_STATE_DEFAULT);
}

static void anim_row_y_cb(void * var, int32_t v) {
    lv_obj_set_style_translate_y((lv_obj_t *)var, v, LV_STATE_DEFAULT);
}

static void anim_scan_x_cb(void * var, int32_t v) {
    lv_obj_set_x((lv_obj_t *)var, v);
}

static void anim_scan_fill_cb(void * var, int32_t v) {
    if (v < 0) v = 0;
    lv_obj_set_width((lv_obj_t *)var, v);
}

static void start_obj_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                               const struct bezier * bz) {
    lv_anim_t a;

    if (obj == NULL) return;

    lv_anim_delete(obj, anim_icon_opa_cb);

    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_delay(&a, delay);
    anim_path_bezier3_create(&a, bz->x1, bz->y1, bz->x2, bz->y2);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_icon_opa_cb);
    lv_anim_start(&a);
}

static void start_text_opa_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                                const struct bezier * bz) {
    lv_anim_t a;

    if (obj == NULL) return;

    lv_anim_delete(obj, anim_notify_text_opa_cb);

    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_delay(&a, delay);
    anim_path_bezier3_create(&a, bz->x1, bz->y1, bz->x2, bz->y2);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_notify_text_opa_cb);
    lv_anim_start(&a);
}

static void start_y_anim(lv_obj_t * obj, int32_t from, int32_t to, uint32_t duration, uint32_t delay,
                         const struct bezier * bz) {
    lv_anim_t a;

    if (obj == NULL) return;

    lv_anim_delete(obj, anim_row_y_cb);

    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_delay(&a, delay);
    anim_path_bezier3_create(&a, bz->x1, bz->y1, bz->x2, bz->y2);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_row_y_cb);
    lv_anim_start(&a);
}

/* 进入界面时图标的渐显动画（与文字共用一套曲线与时长） */
static void start_enter_icon_anim(lv_obj_t *ico) {
    lv_anim_t icon_anim;

    if (ico == NULL) return;

    lv_anim_init(&icon_anim);
    lv_anim_set_var(&icon_anim, ico);
    lv_anim_set_values(&icon_anim, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&icon_anim, anim_config.enter_content_duration_ms);
    lv_anim_set_delay(&icon_anim, anim_config.enter_content_delay_ms);
    anim_path_bezier3_create(&icon_anim,
                             anim_config.enter_content_bezier.x1, anim_config.enter_content_bezier.y1,
                             anim_config.enter_content_bezier.x2, anim_config.enter_content_bezier.y2);
    lv_anim_set_path_cb(&icon_anim, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&icon_anim, anim_icon_opa_cb);
    lv_anim_start(&icon_anim);
}

static void start_enter_anim(void) {
    if (bar == NULL || battery_text == NULL) return;

    int32_t target_w = calc_bar_width(is_sd_inserted, is_usb_connected);
    int32_t start_w = STATUS_BAR_ENTER_START_WIDTH;
    if (target_w <= 0) return;
    if (start_w > target_w) start_w = target_w;

    lv_obj_set_width(bar, start_w);

    lv_anim_t width_anim;
    lv_anim_init(&width_anim);
    lv_anim_set_var(&width_anim, bar);
    lv_anim_set_values(&width_anim, start_w, target_w);
    lv_anim_set_duration(&width_anim, anim_config.enter_duration_ms);
    lv_anim_set_delay(&width_anim, anim_config.enter_delay_ms);
    anim_path_bezier3_create(&width_anim,
                             anim_config.enter_bezier.x1, anim_config.enter_bezier.y1,
                             anim_config.enter_bezier.x2, anim_config.enter_bezier.y2);
    lv_anim_set_path_cb(&width_anim, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&width_anim, anim_bar_width_cb);
    lv_anim_set_completed_cb(&width_anim, anim_bar_width_completed_cb);
    lv_anim_start(&width_anim);

    lv_anim_t text_anim;
    lv_anim_init(&text_anim);
    lv_anim_set_var(&text_anim, battery_text);
    lv_anim_set_values(&text_anim, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&text_anim, anim_config.enter_content_duration_ms);
    lv_anim_set_delay(&text_anim, anim_config.enter_content_delay_ms);
    anim_path_bezier3_create(&text_anim,
                             anim_config.enter_content_bezier.x1, anim_config.enter_content_bezier.y1,
                             anim_config.enter_content_bezier.x2, anim_config.enter_content_bezier.y2);
    lv_anim_set_path_cb(&text_anim, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&text_anim, anim_text_opa_cb);
    lv_anim_start(&text_anim);

    if (is_sd_inserted && sd_ico != NULL) {
        start_enter_icon_anim(sd_ico);
    }
    if (is_usb_connected && usb_ico != NULL) {
        start_enter_icon_anim(usb_ico);
    }
}

static void status_bar_delete_event_cb(lv_event_t* e) {
    (void)e;
    if (bar != NULL) {
        lv_anim_delete(bar, anim_bar_width_cb);
        lv_anim_delete(bar, anim_bar_height_cb);
    }
    if (divider != NULL) {
        lv_anim_delete(divider, anim_divider_width_cb);
    }
    if (sd_ico != NULL) {
        lv_anim_delete(sd_ico, anim_icon_opa_cb);
    }
    if (usb_ico != NULL) {
        lv_anim_delete(usb_ico, anim_icon_opa_cb);
        lv_anim_delete(usb_ico, anim_icon_x_cb);
    }
    if (battery_text != NULL) {
        lv_anim_delete(battery_text, anim_text_opa_cb);
    }
    notify_stop_timers();
    notify_row = NULL;
    notify_label = NULL;
    notify_spinner = NULL;
    notify_thumb_frame = NULL;
    notify_thumb = NULL;
    notify_status_slot = NULL;
    notify_check = NULL;
    notify_scan_track = NULL;
    notify_scan_comet = NULL;
    notify_scan_fill = NULL;
    notify_thumb_valid = false;
    notify_photo_active = false;
    notify_photo_loading = false;
    is_notify_open = false;
    notify_is_loading = false;
    is_menu_open = false;
    bar = NULL;
    status_row = NULL;
    divider = NULL;
    sd_ico = NULL;
    usb_ico = NULL;
    battery_text = NULL;
    battery_text_width = 0;
    if (updata_time_timer != NULL) {
        lv_timer_delete(updata_time_timer);
        updata_time_timer = NULL;
    }
}

static void updata_time(lv_timer_t * timer) {
    (void)timer;
    if (time_text == NULL) return;

    char string[9];

    rtc_time_t time = rtc_get_time();

    snprintf(string, 9, "%02d:%02d:%02d", time.hour, time.min, time.sec);
    lv_label_set_text(time_text, string);
}
