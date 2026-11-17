#include "status_bar.h"
#include "thermal_page.h"
#include "rtc.h"
#include "task_sd.h"
#include "i18n.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include <string.h>

#define STATUS_BAR_SD_ICON_SIZE   16
#define STATUS_BAR_ICON_TEXT_GAP  4
#define STATUS_BAR_PAD_HOR        8
#define STATUS_BAR_PAD_VER        2

LV_FONT_DECLARE(ui_font_mono_14);

static void init_styles();
__attribute__((unused)) static void updata_time(lv_timer_t * timer);
static void status_bar_delete_event_cb(lv_event_t* e);
static void apply_battery_text(void);
static int32_t calc_bar_width(bool with_sd);
static void update_bar_width_immediate(void);
static void anim_bar_width_cb(void * var, int32_t v);
static void anim_bar_width_completed_cb(lv_anim_t * a);
static void anim_sd_opa_cb(void * var, int32_t v);
static void anim_sd_hide_completed_cb(lv_anim_t * a);
static void anim_text_opa_cb(void * var, int32_t v);
static void start_enter_anim(void);

static lv_style_t bar_style;
static lv_style_t battery_text_style;
static lv_obj_t* bar = NULL;
static lv_obj_t* battery_text = NULL;
static lv_obj_t* time_text = NULL;
static lv_obj_t* sd_ico = NULL;

static lv_timer_t* updata_time_timer = NULL;
static float last_battery_voltage = 3.2f;
static battery_state_t last_battery_state = BATTERY_STATE_DISCHARGING;
static bool is_sd_inserted = false;
static bool is_animating_width = false;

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

    bar = lv_obj_create(get_thermal_layer());
    lv_obj_null_on_delete(&bar);
    lv_obj_set_scrollbar_mode(bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(bar, &bar_style, LV_STATE_DEFAULT);
    lv_obj_add_event_cb(bar, status_bar_delete_event_cb, LV_EVENT_DELETE, NULL);

    sd_ico = lv_image_create(bar);
    lv_obj_null_on_delete(&sd_ico);
    LV_IMG_DECLARE(img_SD_card);
    lv_image_set_src(sd_ico, &img_SD_card);
    lv_image_set_scale(sd_ico, 256 * (STATUS_BAR_SD_ICON_SIZE / 32.0f));
    lv_obj_set_size(sd_ico, STATUS_BAR_SD_ICON_SIZE, STATUS_BAR_SD_ICON_SIZE);
    lv_obj_align(sd_ico, LV_ALIGN_LEFT_MID, 0, 0);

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

static int32_t calc_bar_width(bool with_sd) {
    if (bar == NULL || battery_text == NULL) return 0;

    lv_obj_update_layout(battery_text);
    int32_t text_w = lv_obj_get_width(battery_text);
    int32_t hor_chrome = lv_obj_get_style_pad_left(bar, LV_PART_MAIN)
                       + lv_obj_get_style_pad_right(bar, LV_PART_MAIN)
                       + lv_obj_get_style_border_width(bar, LV_PART_MAIN) * 2;
    int32_t content_w = text_w;
    if (with_sd) {
        content_w += STATUS_BAR_SD_ICON_SIZE + STATUS_BAR_ICON_TEXT_GAP;
    }
    return hor_chrome + content_w;
}

static void update_bar_width_immediate(void) {
    if (bar == NULL) return;
    int32_t target_w = calc_bar_width(is_sd_inserted);
    if (target_w > 0) {
        lv_obj_set_width(bar, target_w);
    }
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

    /* 中断未完成的动画，从当前宽度和透明度平滑过渡 */
    lv_anim_delete(bar, anim_bar_width_cb);
    lv_anim_delete(sd_ico, anim_sd_opa_cb);

    int32_t current_w = lv_obj_get_width(bar);
    int32_t target_w = calc_bar_width(inserted);

    if (inserted) {
        int32_t current_opa = lv_obj_has_flag(sd_ico, LV_OBJ_FLAG_HIDDEN)
                            ? LV_OPA_TRANSP
                            : lv_obj_get_style_opa(sd_ico, LV_STATE_DEFAULT);

        is_animating_width = true;
        lv_anim_t width_anim;
        lv_anim_init(&width_anim);
        lv_anim_set_var(&width_anim, bar);
        lv_anim_set_values(&width_anim, current_w, target_w);
        lv_anim_set_duration(&width_anim, anim_config.expand_duration_ms);
        anim_path_bezier3_create(&width_anim,
                                 anim_config.expand_bezier.x1, anim_config.expand_bezier.y1,
                                 anim_config.expand_bezier.x2, anim_config.expand_bezier.y2);
        lv_anim_set_path_cb(&width_anim, anim_path_bezier3_cb);
        lv_anim_set_exec_cb(&width_anim, anim_bar_width_cb);
        lv_anim_set_completed_cb(&width_anim, anim_bar_width_completed_cb);
        lv_anim_start(&width_anim);

        lv_obj_remove_flag(sd_ico, LV_OBJ_FLAG_HIDDEN);
        lv_anim_t opa_anim;
        lv_anim_init(&opa_anim);
        lv_anim_set_var(&opa_anim, sd_ico);
        lv_anim_set_values(&opa_anim, current_opa, LV_OPA_COVER);
        lv_anim_set_duration(&opa_anim, anim_config.icon_show_duration_ms);
        lv_anim_set_delay(&opa_anim, anim_config.icon_show_delay_ms);
        anim_path_bezier3_create(&opa_anim,
                                 anim_config.icon_show_bezier.x1, anim_config.icon_show_bezier.y1,
                                 anim_config.icon_show_bezier.x2, anim_config.icon_show_bezier.y2);
        lv_anim_set_path_cb(&opa_anim, anim_path_bezier3_cb);
        lv_anim_set_exec_cb(&opa_anim, anim_sd_opa_cb);
        lv_anim_start(&opa_anim);
    } else {
        int32_t current_opa = lv_obj_has_flag(sd_ico, LV_OBJ_FLAG_HIDDEN)
                            ? LV_OPA_TRANSP
                            : lv_obj_get_style_opa(sd_ico, LV_STATE_DEFAULT);
        uint32_t collapse_delay = 0;

        if (current_opa > LV_OPA_TRANSP) {
            collapse_delay = anim_config.collapse_delay_ms;
            lv_anim_t opa_anim;
            lv_anim_init(&opa_anim);
            lv_anim_set_var(&opa_anim, sd_ico);
            lv_anim_set_values(&opa_anim, current_opa, LV_OPA_TRANSP);
            lv_anim_set_duration(&opa_anim, anim_config.icon_hide_duration_ms);
            anim_path_bezier3_create(&opa_anim,
                                     anim_config.icon_hide_bezier.x1, anim_config.icon_hide_bezier.y1,
                                     anim_config.icon_hide_bezier.x2, anim_config.icon_hide_bezier.y2);
            lv_anim_set_path_cb(&opa_anim, anim_path_bezier3_cb);
            lv_anim_set_exec_cb(&opa_anim, anim_sd_opa_cb);
            lv_anim_set_completed_cb(&opa_anim, anim_sd_hide_completed_cb);
            lv_anim_start(&opa_anim);
        } else {
            lv_obj_set_style_opa(sd_ico, LV_OPA_TRANSP, LV_STATE_DEFAULT);
            lv_obj_add_flag(sd_ico, LV_OBJ_FLAG_HIDDEN);
        }

        is_animating_width = true;
        lv_anim_t width_anim;
        lv_anim_init(&width_anim);
        lv_anim_set_var(&width_anim, bar);
        lv_anim_set_values(&width_anim, current_w, target_w);
        lv_anim_set_duration(&width_anim, anim_config.collapse_duration_ms);
        lv_anim_set_delay(&width_anim, collapse_delay);
        anim_path_bezier3_create(&width_anim,
                                 anim_config.collapse_bezier.x1, anim_config.collapse_bezier.y1,
                                 anim_config.collapse_bezier.x2, anim_config.collapse_bezier.y2);
        lv_anim_set_path_cb(&width_anim, anim_path_bezier3_cb);
        lv_anim_set_exec_cb(&width_anim, anim_bar_width_cb);
        lv_anim_set_completed_cb(&width_anim, anim_bar_width_completed_cb);
        lv_anim_start(&width_anim);
    }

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
}

static void anim_sd_opa_cb(void * var, int32_t v) {
    lv_obj_t * obj = (lv_obj_t *)var;
    lv_opa_t opa = (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER);
    lv_obj_set_style_opa(obj, opa, LV_STATE_DEFAULT);
}

static void anim_sd_hide_completed_cb(lv_anim_t * a) {
    lv_obj_t * obj = (lv_obj_t *)a->var;
    if (obj != NULL && !is_sd_inserted) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

static void anim_text_opa_cb(void * var, int32_t v) {
    lv_obj_t * obj = (lv_obj_t *)var;
    lv_opa_t opa = (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER);
    lv_obj_set_style_opa(obj, opa, LV_STATE_DEFAULT);
}

static void start_enter_anim(void) {
    if (bar == NULL || battery_text == NULL) return;

    int32_t target_w = calc_bar_width(is_sd_inserted);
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
        lv_anim_t sd_anim;
        lv_anim_init(&sd_anim);
        lv_anim_set_var(&sd_anim, sd_ico);
        lv_anim_set_values(&sd_anim, LV_OPA_TRANSP, LV_OPA_COVER);
        lv_anim_set_duration(&sd_anim, anim_config.enter_content_duration_ms);
        lv_anim_set_delay(&sd_anim, anim_config.enter_content_delay_ms);
        anim_path_bezier3_create(&sd_anim,
                                 anim_config.enter_content_bezier.x1, anim_config.enter_content_bezier.y1,
                                 anim_config.enter_content_bezier.x2, anim_config.enter_content_bezier.y2);
        lv_anim_set_path_cb(&sd_anim, anim_path_bezier3_cb);
        lv_anim_set_exec_cb(&sd_anim, anim_sd_opa_cb);
        lv_anim_start(&sd_anim);
    }
}

static void status_bar_delete_event_cb(lv_event_t* e) {
    (void)e;
    if (bar != NULL) {
        lv_anim_delete(bar, anim_bar_width_cb);
    }
    if (sd_ico != NULL) {
        lv_anim_delete(sd_ico, anim_sd_opa_cb);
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
