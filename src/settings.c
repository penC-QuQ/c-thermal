#include "settings.h"
#include "log.h"
#include "flash.h"

#define SETTINGS_SAVE_ADDER 0x08000000 + 0x60000
#define SETTINGS_MAGIC 0xAABBCC67

const settings_t default_settings = {
    .magic = SETTINGS_MAGIC,
    .thermal.fps = 0x04,
};

static settings_t settings = default_settings;

/**
 * @brief 从闪存加载设置
 * 
 */
static void settings_load() {
    flash_read(SETTINGS_SAVE_ADDER, (uint16_t*)&settings, sizeof(settings)/2);
}

/**
 * @brief 保存设置到闪存
 * 
 */
static void settings_save() {
    flash_write(SETTINGS_SAVE_ADDER, (uint16_t*)&settings, sizeof(settings)/2);
}

/**
 * @brief 从配置枚举获取配置的地址
 * @param config_ptr    返回的地址
 * @param config        配置枚举
 * 
 * @return 0 正常;  -1 未知枚举；
 */
static char get_config_ptr(settings_u32_t* *config_ptr,  settings_config_t config) {
    switch (config)
    {
    case SETTINGS_CONFIG_SWITCH_SHOW_MAX:
        *config_ptr = &settings.thermal.show_max;
        break;

    case SETTINGS_CONFIG_SWITCH_SHOW_MIN:
        *config_ptr = (settings_u32_t**)&settings.thermal.show_min;
        break;

    case SETTINGS_CONFIG_SWITCH_SHOW_CENTER:
        *config_ptr = (settings_u32_t**)&settings.thermal.show_center;
        break;
    
    case SETTINGS_CONFIG_U32_GRADIENT_STYLE:
        *config_ptr = (settings_u32_t**)&settings.thermal.gradient_style;
        break;
    
    case SETTINGS_CONFIG_U32_FPS:
        *config_ptr = (settings_u32_t**)&settings.thermal.fps;
        break;

    case SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM:
        *config_ptr = (settings_u32_t**)&settings.thermal.show_histogram;
        break;
    
    default:
        log_warning("未知枚举[%d]\r\n",  config);
        return -1;
        break;
    }

    return 0;
}


void settings_init() {
    settings_load();

    if(settings.magic == SETTINGS_MAGIC) return;

    //初次执行，写入默认设置
    log_info("初次运行，向闪存写入默认设置\r\n");
    settings = default_settings;
    settings_save();
}

void settings_reset() {
    settings = default_settings;
    settings_save();
}


settings_u32_t settings_get_config(settings_config_t config)
{
    settings_u32_t* config_ptr = 0;
    get_config_ptr(&config_ptr, config);

    return *config_ptr;
}


void settings_set_config(settings_config_t config,   settings_u32_t data) {
    settings_u32_t* config_ptr = 0;
    get_config_ptr(&config_ptr, config);

    *config_ptr = data;

    settings_save();
}

