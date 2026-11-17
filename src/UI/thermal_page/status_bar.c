#include "status_bar.h"
#include "thermal_page.h"
#include "rtc.h"
#include "task_sd.h"
#include "i18n.h"


static void init_styles();
__attribute__((unused)) static void updata_time(lv_timer_t * timer);
static void status_bar_delete_event_cb(lv_event_t* e);

static lv_style_t bar_style;
static lv_obj_t* bar; 
static lv_obj_t* battery_text = NULL;
static lv_obj_t* time_text = NULL;
static lv_obj_t* sd_ico = NULL;

static lv_timer_t* updata_time_timer = NULL;
static float last_battery_voltage = 3.2f;
static battery_state_t last_battery_state = BATTERY_STATE_DISCHARGING;

void status_bar_create() {
    init_styles();

    bar = lv_obj_create(get_thermal_layer()); 
    lv_obj_null_on_delete(&bar);
    lv_obj_set_layout(bar,  LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(bar,  LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar,  LV_FLEX_ALIGN_END,  LV_FLEX_ALIGN_END,  LV_FLEX_ALIGN_END);
    lv_obj_add_style(bar,  &bar_style,  LV_STATE_DEFAULT);
    lv_obj_add_event_cb(bar, status_bar_delete_event_cb, LV_EVENT_DELETE, NULL);

    sd_ico = lv_image_create(bar);
    lv_obj_null_on_delete(&sd_ico);
    LV_IMG_DECLARE(img_SD_card);
    lv_image_set_src(sd_ico,  &img_SD_card);
    lv_image_set_scale(sd_ico,  256*(16.0/32));
    lv_obj_set_size(sd_ico,  16,  16);
    if (task_sd_is_mounted()) {
        lv_obj_remove_flag(sd_ico, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(sd_ico, LV_OBJ_FLAG_HIDDEN);
    }

    battery_text = lv_label_create(bar);
    lv_obj_null_on_delete(&battery_text);
    lv_label_set_text(battery_text,  "3.2V");

    /* time_text = lv_label_create(bar);
    lv_obj_null_on_delete(&time_text);
    lv_label_set_text(time_text,  "12:00:00");
    updata_time_timer = lv_timer_create(updata_time, 200, NULL); */
}


static void init_styles() {
    static bool styles_initialized = false;

    if(styles_initialized)return;

    lv_style_init(&bar_style);
    lv_style_set_pad_all(&bar_style,  0);
    lv_style_set_width(&bar_style,  lv_pct(100));
    lv_style_set_height(&bar_style,  LV_SIZE_CONTENT);
    lv_style_set_align(&bar_style,  LV_ALIGN_TOP_MID);


    styles_initialized = true;
}




static void apply_battery_text(void) {
    if (battery_text == NULL) return;
    if (last_battery_state == BATTERY_STATE_DISCHARGING) {
        char buffer[10];
        snprintf(buffer, 10, "%0.2fV", last_battery_voltage);
        lv_label_set_text(battery_text, buffer);
    } else if (last_battery_state == BATTERY_STATE_CHARGING) {
        lv_label_set_text(battery_text, i18n_get(I18N_STR_CHARGING));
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

    if (sd_ico != NULL) {
        if (inserted) {
            lv_obj_remove_flag(sd_ico,  LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(sd_ico,  LV_OBJ_FLAG_HIDDEN);
        }
    }
    
    lv_unlock();
}

static void status_bar_delete_event_cb(lv_event_t* e) {
    (void)e;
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