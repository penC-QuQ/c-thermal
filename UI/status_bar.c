#include "status_bar.h"
#include "UI.h"


static void init_styles();

static lv_style_t bar_style;
static lv_obj_t* bar;
static lv_obj_t* battery_text;

void status_bar_create() {
    init_styles();

    bar = lv_obj_create(get_thermal_layer());
    lv_obj_add_style(bar,  &bar_style,  LV_STATE_DEFAULT);

    battery_text = lv_label_create(bar);
    lv_label_set_text(battery_text,  "3.2V");
}


static void init_styles() {
    static bool styles_initialized = false;

    if(styles_initialized)return;

    lv_style_init(&bar_style);
    lv_style_set_pad_all(&bar_style,  0);
    lv_style_set_width(&bar_style,  lv_pct(100));
    lv_style_set_height(&bar_style,  20);
    lv_style_set_align(&bar_style,  LV_ALIGN_TOP_MID);


    styles_initialized = true;
}




void status_bar_updata_battery_ico(float battery_voltage,  battery_state_t battery_state) {
    lv_lock();

    if (battery_state == BATTERY_STATE_DISCHARGING) {
        char buffer[10];
        snprintf(buffer,  10,  "%0.2fV",  battery_voltage);
        lv_label_set_text(battery_text,  buffer);
    } else if (battery_state == BATTERY_STATE_CHARGING) {
        lv_label_set_text(battery_text,  "charging");
    }

    lv_unlock();
}