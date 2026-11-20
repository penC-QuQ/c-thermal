#ifndef __I18N_H_
#define __I18N_H_

#include "settings.h"
#include <stdint.h>

typedef enum {
    I18N_STR_BACK = 0,
    I18N_STR_CANCEL,
    I18N_STR_CONFIRM,
    I18N_STR_ERROR,

    /* 侧边菜单 */
    I18N_STR_MENU_THERMAL,
    I18N_STR_MENU_SETTINGS,
    I18N_STR_MENU_PHOTOS,

    /* 热成像页 & 状态栏 & 提示 */
    I18N_STR_CHARGING,
    I18N_STR_NO_SD_CARD,
    I18N_STR_ERR_SAVE_IMAGE_FMT,
    I18N_STR_OUT_OF_MEMORY,
    I18N_STR_MLX90640_ERR_MSG,

    /* SD卡格式化弹窗 */
    I18N_STR_INVALID_FS_TITLE,
    I18N_STR_INVALID_FS_MSG,

    /* 相册页 */
    I18N_STR_NO_PHOTOS,

    /* 设置页 */
    I18N_STR_SEC_IMAGE,
    I18N_STR_SEC_SYSTEM,
    I18N_STR_SETTINGS_OVERLAY,
    I18N_STR_SETTINGS_STYLE,
    I18N_STR_SETTINGS_FPS,
    I18N_STR_SETTINGS_BRIGHTNESS,
    I18N_STR_SETTINGS_TIME,
    I18N_STR_SETTINGS_DATE,
    I18N_STR_SETTINGS_LANGUAGE,
    I18N_STR_SETTINGS_FIRMWARE,
    I18N_STR_SETTINGS_RESET,

    /* 伪彩样式 */
    I18N_STR_STYLE_IRON,
    I18N_STR_STYLE_RAINBOW,
    I18N_STR_STYLE_WHITE_HOT,
    I18N_STR_STYLE_BLACK_HOT,
    I18N_STR_STYLE_OPTIONS,

    /* 语言选项 */
    I18N_STR_LANG_EN,
    I18N_STR_LANG_ZH,
    I18N_STR_LANG_OPTIONS,

    /* 设置页提示与弹窗 */
    I18N_STR_SET_FPS_FAILED,
    I18N_STR_RESET_TITLE,
    I18N_STR_RESET_MSG,
    I18N_STR_FIRMWARE_TITLE,
    I18N_STR_FIRMWARE_MSG,

    /* 叠加显示页 */
    I18N_STR_OVERLAY_MAX,
    I18N_STR_OVERLAY_MIN,
    I18N_STR_OVERLAY_CENTER,
    I18N_STR_OVERLAY_HISTOGRAM,

    I18N_STR_COUNT
} i18n_str_id_t;

settings_language_t i18n_get_lang(void);
const char *i18n_get(i18n_str_id_t id);
const char *i18n_get_style_name(uint32_t style_idx);
const char *i18n_get_lang_name(uint32_t lang_idx);

#endif
