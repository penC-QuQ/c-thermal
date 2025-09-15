#include "settings.h"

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


void settings_show_max(settings_switch_t enable)
{
    settings.thermal.show_max = enable;
    settings_save();
}


