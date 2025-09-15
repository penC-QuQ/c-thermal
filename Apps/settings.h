#ifndef __SETTINGS_H_
#define __SETTINGS_H_

typedef enum {
    SETTINGS_STATE_SHOW_MAX = 0,
    SETTINGS_STATE_SHOW_MIN,
    SETTINGS_STATE_SHOW_CENTER,
} settings_state_t;

typedef enum {
    SETTINGS_SWITCH_OFF = 0,
    SETTINGS_SWITCH_ON
} settings_switch_t;

typedef struct {
    settings_switch_t show_max;     //显示最高温度
    settings_switch_t show_min;     //显示最低温度
    settings_switch_t show_center;  //显示中心温度
} settings_thermal_t;

typedef struct {
    settings_thermal_t thermal;
} settings_t;

settings_switch_t settings_get_switch_state(settings_state_t state);
void settings_set_show_max(settings_switch_t enable);
void settings_set_show_min(settings_switch_t enable);
void settings_set_show_center(settings_switch_t enable);


#endif