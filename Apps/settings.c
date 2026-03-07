#include "settings.h"
#include "log.h"

static settings_t settings = {
    .thermal.fps = 0x04,
};

/**
 * @brief 从闪存加载设置
 * 
 */
void settings_load()
{

}

/**
 * @brief 保存设置到闪存
 * 
 */
void settings_save()
{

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
    
    default:
        log_warning("未知枚举[%d]\r\n",  config);
        return -1;
        break;
    }

    return 0;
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
}

