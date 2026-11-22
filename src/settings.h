#ifndef __SETTINGS_H_
#define __SETTINGS_H_

#include <stdint.h>

typedef enum {
    SETTINGS_SWITCH_STATE_OFF = 0,
    SETTINGS_SWITCH_STATE_ON
} settings_switch_state_t;

typedef enum {
    SETTINGS_LANGUAGE_EN = 0,
    SETTINGS_LANGUAGE_ZH = 1
} settings_language_t;

typedef unsigned long settings_u32_t;

typedef enum {
    SETTINGS_CONFIG_SWITCH_SHOW_MAX = 0,    //显示最高温度
    SETTINGS_CONFIG_SWITCH_SHOW_MIN,        //显示最低温度
    SETTINGS_CONFIG_SWITCH_SHOW_CENTER,     //显示中心温度

    SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM,  //显示直方图

    SETTINGS_CONFIG_U32_GRADIENT_STYLE,     //设置映射样式
    SETTINGS_CONFIG_U32_FPS,                //刷新率
    SETTINGS_CONFIG_U32_BRIGHTNESS,         //屏幕亮度
    SETTINGS_CONFIG_U32_LANGUAGE,           //系统语言
    SETTINGS_CONFIG_U32_SCALE_ALGORITHM,    //缩放算法
} settings_config_t;


typedef struct {
    settings_u32_t show_max;     //显示最高温度
    settings_u32_t show_min;     //显示最低温度
    settings_u32_t show_center;  //显示中心温度
    settings_u32_t show_histogram;
    settings_u32_t gradient_style; 
    settings_u32_t fps;
} settings_thermal_t;

typedef struct {
    uint32_t magic;             //用于判断是否首次使用
    settings_thermal_t thermal;
    settings_u32_t brightness;  //屏幕背光亮度 (0 ~ 1000)
    settings_u32_t language;    //系统语言 (SETTINGS_LANGUAGE_*)
    settings_u32_t scale_algorithm; //缩放算法 (SCALE_ALGORITHM_*)
} settings_t;

void settings_init();
void settings_reset();
settings_u32_t settings_get_config(settings_config_t config);
void settings_set_config(settings_config_t config,   settings_u32_t data);
void settings_flush(void);
void settings_poll(void);


#endif