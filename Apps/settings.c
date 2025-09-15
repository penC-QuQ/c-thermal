#include "settings.h"
#include "log.h"

static settings_t settings;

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


void settings_set_show_max(settings_switch_t enable)
{
    settings.thermal.show_max = enable;
    settings_save();
}

void settings_set_show_min(settings_switch_t enable)
{
    settings.thermal.show_min = enable;
    settings_save();
}

void settings_set_show_center(settings_switch_t enable)
{
    settings.thermal.show_center = enable;
    settings_save();
}

settings_switch_t settings_get_switch_state(settings_state_t state)
{
    switch (state)
    {
    case SETTINGS_STATE_SHOW_MAX:
        return settings.thermal.show_max;
        break;

    case SETTINGS_STATE_SHOW_MIN:
        return settings.thermal.show_min;
        break;

    case SETTINGS_STATE_SHOW_CENTER:
        return settings.thermal.show_center;
        break;
    
    default:
        log_warning("未知枚举[%d]\r\n",  state);
        break;
    }
}


