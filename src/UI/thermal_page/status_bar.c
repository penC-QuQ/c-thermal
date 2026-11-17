#include "status_bar.h"
#include "thermal_page.h"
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
static void start_width_anim(int32_t from, int32_t to, uint32_t duration, uint32_t delay, bool expand);
static void start_icon_fade(lv_obj_t *ico, bool show);
static void start_usb_x_anim(int32_t to, uint32_t duration, uint32_t delay, bool expand);
static void start_enter_icon_anim(lv_obj_t *ico);
static void anim_bar_width_cb(void * var, int32_t v);
static void anim_bar_width_completed_cb(lv_anim_t * a);
static void anim_icon_opa_cb(void * var, int32_t v);
static void anim_icon_hide_completed_cb(lv_anim_t * a);
static void anim_icon_x_cb(void * var, int32_t v);
static void anim_text_opa_cb(void * var, int32_t v);
static void start_enter_anim(void);

static lv_style_t bar_style;
static lv_style_t battery_text_style;
static lv_obj_t* bar = NULL;
static lv_obj_t* battery_text = NULL;
static lv_obj_t* time_text = NULL;
static lv_obj_t* sd_ico = NULL;
static lv_obj_t* usb_ico = NULL;

static lv_timer_t* updata_time_timer = NULL;
static float last_battery_voltage = 3.2f;
static battery_state_t last_battery_state = BATTERY_STATE_DISCHARGING;
static bool is_sd_inserted = false;
static bool is_usb_connected = false;
static bool is_animating_width = false;
/* USB 图标当前相对内容区左边的偏移，供让位/归位动画做起点 */
static int32_t usb_x_offset = 0;

static status_bar_anim_config_t anim_config = {
    .enter_bezier              = STATUS_BAR_ENTER_BEZIER_DEFAULT,
    .enter_content_bezier      = STATUS_BAR_ENTER_CONTENT_BEZIER_DEFAULT,
    .expand_bezier             = STATUS_BAR_EXPAND_BEZIER_DEFAULT,
    .collapse_bezier           = STATUS_BAR_COLLAPSE_BEZIER_DEFAULT,
    .icon_show_bezier          = STATUS_BAR_ICON_SHOW_BEZIER_DEFAULT,
    .icon_hide_bezier          = STATUS_BAR_ICON_HIDE_BEZIER_DEFAULT,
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
};

void status_bar_create() {
    init_styles();

    is_animating_width = false;
    is_sd_inserted = task_sd_is_mounted();
    is_usb_connected = task_usb_is_host_connected();

    bar = lv_obj_create(get_thermal_layer());
    lv_obj_null_on_delete(&bar);
    lv_obj_set_scrollbar_mode(bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(bar, &bar_style, LV_STATE_DEFAULT);
    lv_obj_add_event_cb(bar, status_bar_delete_event_cb, LV_EVENT_DELETE, NULL);

    sd_ico = lv_image_create(bar);
    lv_obj_null_on_delete(&sd_ico);
    LV_IMG_DECLARE(img_SD_card);
    lv_image_set_src(sd_ico, &img_SD_card);
    lv_image_set_scale(sd_ico, 256 * (STATUS_BAR_ICON_SIZE / 32.0f));
    lv_obj_set_size(sd_ico, STATUS_BAR_ICON_SIZE, STATUS_BAR_ICON_SIZE);
    lv_obj_align(sd_ico, LV_ALIGN_LEFT_MID, 0, 0);

    /* USB 图标跟在 SD 图标右侧；SD 未插入时自己占最左边 */
    usb_ico = lv_image_create(bar);
    lv_obj_null_on_delete(&usb_ico);
    LV_IMG_DECLARE(img_USB);
    lv_image_set_src(usb_ico, &img_USB);
    lv_image_set_scale(usb_ico, 256 * (STATUS_BAR_ICON_SIZE / 32.0f));
    lv_obj_set_size(usb_ico, STATUS_BAR_ICON_SIZE, STATUS_BAR_ICON_SIZE);
    usb_x_offset = usb_icon_offset();
    lv_obj_align(usb_ico, LV_ALIGN_LEFT_MID, usb_x_offset, 0);

    battery_text = lv_label_create(bar);
    lv_obj_null_on_delete(&battery_text);
    lv_obj_add_style(battery_text, &battery_text_style, LV_STATE_DEFAULT);
    lv_obj_align(battery_text, LV_ALIGN_RIGHT_MID, 0, 0);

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
    lv_style_set_pad_left(&bar_style, STATUS_BAR_PAD_HOR);
    lv_style_set_pad_right(&bar_style, STATUS_BAR_PAD_HOR);
    lv_style_set_pad_top(&bar_style, STATUS_BAR_PAD_VER);
    lv_style_set_pad_bottom(&bar_style, STATUS_BAR_PAD_VER);
    lv_style_set_height(&bar_style, LV_SIZE_CONTENT);
    lv_style_set_align(&bar_style, LV_ALIGN_TOP_MID);
    lv_style_set_y(&bar_style, 2);
    lv_style_set_radius(&bar_style, LV_RADIUS_CIRCLE);
    lv_style_set_clip_corner(&bar_style, true);
    lv_style_set_bg_opa(&bar_style, LV_OPA_90);
    lv_style_set_border_width(&bar_style, 1);

    /* 使用等宽数字字体，避免电压数值跳动导致宽度频繁变化 */
    lv_style_init(&battery_text_style);
    lv_style_set_text_font(&battery_text_style, &ui_font_mono_14);

    styles_initialized = true;
}

static int32_t calc_bar_width(bool with_sd, bool with_usb) {
    if (bar == NULL || battery_text == NULL) return 0;

    lv_obj_update_layout(battery_text);
    int32_t text_w = lv_obj_get_width(battery_text);
    int32_t hor_chrome = lv_obj_get_style_pad_left(bar, LV_PART_MAIN)
                       + lv_obj_get_style_pad_right(bar, LV_PART_MAIN)
                       + lv_obj_get_style_border_width(bar, LV_PART_MAIN) * 2;
    int32_t content_w = text_w;
    if (with_sd) {
        content_w += STATUS_BAR_ICON_SIZE + STATUS_BAR_ICON_TEXT_GAP;
    }
    if (with_usb) {
        content_w += STATUS_BAR_ICON_SIZE + STATUS_BAR_ICON_TEXT_GAP;
    }
    return hor_chrome + content_w;
}

static void update_bar_width_immediate(void) {
    if (bar == NULL) return;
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
    const char *new_text = NULL;

    if (last_battery_state == BATTERY_STATE_DISCHARGING) {
        snprintf(buffer, sizeof(buffer), "%0.2fV", last_battery_voltage);
        new_text = buffer;
    } else if (last_battery_state == BATTERY_STATE_CHARGING) {
        new_text = i18n_get(I18N_STR_CHARGING);
    }

    if (new_text == NULL) return;

    const char *old_text = lv_label_get_text(battery_text);
    if (old_text == NULL || strcmp(old_text, new_text) != 0) {
        lv_label_set_text(battery_text, new_text);
        if (!is_animating_width) {
            update_bar_width_immediate();
        }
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

/* 状态栏宽度补间：is_animating_width 只在这里置位，完成回调里清掉 */
static void start_width_anim(int32_t from, int32_t to, uint32_t duration, uint32_t delay, bool expand) {
    lv_anim_t width_anim;

    if (bar == NULL) return;

    is_animating_width = true;

    lv_anim_init(&width_anim);
    lv_anim_set_var(&width_anim, bar);
    lv_anim_set_values(&width_anim, from, to);
    lv_anim_set_duration(&width_anim, duration);
    lv_anim_set_delay(&width_anim, delay);
    if (expand) {
        anim_path_bezier3_create(&width_anim,
                                 anim_config.expand_bezier.x1, anim_config.expand_bezier.y1,
                                 anim_config.expand_bezier.x2, anim_config.expand_bezier.y2);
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
    int32_t current_w;
    int32_t target_w;
    uint32_t duration;
    uint32_t delay = 0;
    bool was_visible;

    if (bar == NULL || ico == NULL) return;

    was_visible = icon_is_visible(ico);

    /* 只中断"这次变化"涉及的动画：另一个图标可能正处在入场渐显（延迟 280 ms）里，
       一并删掉会把它的透明度永久留在 0（实测开机时 USB 枚举事件正好撞上 SD 的入场动画） */
    lv_anim_delete(bar, anim_bar_width_cb);
    lv_anim_delete(ico, anim_icon_opa_cb);
    if (usb_ico != NULL) {
        lv_anim_delete(usb_ico, anim_icon_x_cb);
    }

    current_w = lv_obj_get_width(bar);
    target_w = calc_bar_width(is_sd_inserted, is_usb_connected);

    if (show) {
        duration = anim_config.expand_duration_ms;
    } else {
        duration = anim_config.collapse_duration_ms;
        /* 图标本来就是隐藏的（比如开机时就没插卡）：不需要等渐隐，直接收窄 */
        if (was_visible) {
            delay = anim_config.collapse_delay_ms;
        }
    }

    start_icon_fade(ico, show);
    start_width_anim(current_w, target_w, duration, delay, show);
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

static void anim_bar_width_cb(void * var, int32_t v) {
    lv_obj_t * obj = (lv_obj_t *)var;
    if (v < 1) v = 1;
    lv_obj_set_width(obj, v);
}

static void anim_bar_width_completed_cb(lv_anim_t * a) {
    (void)a;
    is_animating_width = false;
    update_bar_width_immediate();
    /* 宽度和 USB 图标位移是同步动画，这里兜底对齐一次，避免被打断后残留偏移 */
    usb_icon_set_x(usb_icon_offset());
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

    is_animating_width = true;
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
    is_animating_width = false;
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
