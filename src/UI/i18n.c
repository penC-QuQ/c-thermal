#include "i18n.h"
#include <stddef.h>

static const char * const i18n_table[I18N_STR_COUNT][2] = {
    [I18N_STR_BACK]               = { "Back",       "返回" },
    [I18N_STR_CANCEL]             = { "Cancel",     "取消" },
    [I18N_STR_CONFIRM]            = { "Confirm",    "确认" },
    [I18N_STR_ERROR]              = { "Error",      "错误" },

    [I18N_STR_MENU_THERMAL]       = { "Thermal",    "热成像" },
    [I18N_STR_MENU_SETTINGS]      = { "Settings",   "设置" },
    [I18N_STR_MENU_PHOTOS]        = { "Photos",     "相册" },

    [I18N_STR_CHARGING]           = { "CHG",                   "充电中" },
    [I18N_STR_NO_SD_CARD]         = { "No SD card inserted",    "未插入SD卡" },
    [I18N_STR_ERR_SAVE_IMAGE_FMT] = { "Error saving image [%d]","保存图片失败 [%d]" },
    [I18N_STR_SAVING_PHOTO]       = { "Saving...",              "正在保存…" },
    [I18N_STR_PHOTO_SAVED]        = { "Saved",                  "保存完成" },
    [I18N_STR_OUT_OF_MEMORY]      = { "Out of memory",          "内存不足" },
    [I18N_STR_MLX90640_ERR_MSG]   = { "MLX90640, error",        "MLX90640 传感器异常" },

    [I18N_STR_INVALID_FS_TITLE]   = { "Invalid File System",    "文件系统无效" },
    [I18N_STR_INVALID_FS_MSG]     = { "SD card lacks valid FAT. Format it?", "SD卡无有效FAT文件系统，是否格式化？" },
    [I18N_STR_FORMATTING]         = { "Formatting...",   "正在格式化…" },
    [I18N_STR_FORMAT_COMPLETE]    = { "Format complete", "格式化完成" },
    [I18N_STR_FORMAT_FAILED]      = { "Format failed",   "格式化失败" },

    [I18N_STR_NO_PHOTOS]          = { "No photos",  "暂无照片" },

    [I18N_STR_SEC_IMAGE]          = { "Image",            "图像" },
    [I18N_STR_SEC_SYSTEM]         = { "Display & System", "显示 / 系统" },
    [I18N_STR_SETTINGS_OVERLAY]   = { "Overlay",    "叠加显示" },
    [I18N_STR_SETTINGS_STYLE]     = { "Style",      "伪彩样式" },
    [I18N_STR_SETTINGS_FPS]       = { "FPS",        "刷新率" },
    [I18N_STR_SETTINGS_BRIGHTNESS]= { "Brightness", "屏幕亮度" },
    [I18N_STR_SETTINGS_TIME]      = { "Time",       "时间" },
    [I18N_STR_SETTINGS_DATE]      = { "Date",       "日期" },
    [I18N_STR_SETTINGS_LANGUAGE]  = { "Language",   "语言" },
    [I18N_STR_SETTINGS_FIRMWARE]  = { "Firmware Update", "固件升级" },
    [I18N_STR_SETTINGS_RESET]     = { "Reset",      "恢复默认" },

    [I18N_STR_STYLE_IRON]         = { "Iron",       "铁红" },
    [I18N_STR_STYLE_RAINBOW]      = { "Rainbow",    "彩虹" },
    [I18N_STR_STYLE_WHITE_HOT]    = { "White Hot",  "白热" },
    [I18N_STR_STYLE_BLACK_HOT]    = { "Black Hot",  "黑热" },
    [I18N_STR_STYLE_OPTIONS]      = { "Iron\nRainbow\nWhite Hot\nBlack Hot", "铁红\n彩虹\n白热\n黑热" },

    [I18N_STR_LANG_EN]            = { "English",    "English" },
    [I18N_STR_LANG_ZH]            = { "简体中文",    "简体中文" },
    [I18N_STR_LANG_OPTIONS]       = { "English\n简体中文", "English\n简体中文" },

    [I18N_STR_SET_FPS_FAILED]     = { "Failed to set sensor FPS!", "设置传感器刷新率失败！" },
    [I18N_STR_RESET_TITLE]        = { "Reset Settings?", "恢复出厂设置？" },
    [I18N_STR_RESET_MSG]          = {
        "Your current preferences will be permanently erased and restored to factory defaults.",
        "当前偏好设置将被永久清除并恢复为出厂默认值。"
    },
    [I18N_STR_FIRMWARE_TITLE]     = { "Firmware Update?", "固件升级？" },
    [I18N_STR_FIRMWARE_MSG]       = {
        "The device will restart into UF2 mode. The C-THERMAL drive will appear; copy a .uf2 file to it.",
        "设备将重启进入 UF2 模式，之后可将 .uf2 固件拖入 C-THERMAL 盘完成升级。"
    },

    [I18N_STR_OVERLAY_MAX]        = { "Max",        "最高温" },
    [I18N_STR_OVERLAY_MIN]        = { "Min",        "最低温" },
    [I18N_STR_OVERLAY_CENTER]     = { "Center",     "中心温" },
    [I18N_STR_OVERLAY_HISTOGRAM]  = { "Histogram",  "直方图" },

    [I18N_STR_SETTINGS_ABOUT]     = { "About",      "关于" },
    [I18N_STR_ABOUT_SEC_DEVICE]   = { "Device",     "设备信息" },
    [I18N_STR_ABOUT_MODEL]        = { "Model",      "设备型号" },
    [I18N_STR_ABOUT_FIRMWARE]     = { "Firmware",   "固件版本" },
    [I18N_STR_ABOUT_BUILD]        = { "Build",      "编译时间" },
    [I18N_STR_ABOUT_UID]          = { "UID",        "UID" },
    [I18N_STR_ABOUT_SEC_HARDWARE] = { "Hardware",   "硬件信息" },
    [I18N_STR_ABOUT_MCU]          = { "MCU",        "主控芯片" },
    [I18N_STR_ABOUT_CLOCK]        = { "Clock",      "主频" },
    [I18N_STR_ABOUT_FLASH]        = { "Flash",      "Flash 容量" },
    [I18N_STR_ABOUT_DISPLAY]      = { "Display",    "屏幕分辨率" },
    [I18N_STR_ABOUT_SENSOR]       = { "Sensor",     "热成像传感器" },
    [I18N_STR_ABOUT_SD_CARD]      = { "SD Card",    "SD 卡" },
    [I18N_STR_ABOUT_NOT_MOUNTED]  = { "Not mounted", "未挂载" },
    [I18N_STR_ABOUT_SEC_PROJECT]  = { "Project",    "项目信息" },
    [I18N_STR_ABOUT_AUTHOR]       = { "Author",     "作者" },
    [I18N_STR_ABOUT_SEC_STACK]    = { "Tech Stack", "技术栈" },
    [I18N_STR_ABOUT_GUI]          = { "GUI",        "图形界面" },
    [I18N_STR_ABOUT_RTOS]         = { "Kernel",     "系统内核" },
    [I18N_STR_ABOUT_USB]          = { "USB",        "USB" },
    [I18N_STR_ABOUT_FS]           = { "File System", "文件系统" },

    [I18N_STR_SETTINGS_SCALE]     = { "Scaling",  "插值方式" },
    [I18N_STR_SCALE_NEAREST]      = { "Nearest",  "最近邻" },
    [I18N_STR_SCALE_BILINEAR]     = { "Bilinear", "双线性" },
    [I18N_STR_SCALE_OPTIONS]      = { "Nearest\nBilinear", "最近邻\n双线性" },
};

settings_language_t i18n_get_lang(void) {
    settings_u32_t lang = settings_get_config(SETTINGS_CONFIG_U32_LANGUAGE);
    if (lang > SETTINGS_LANGUAGE_ZH) {
        return SETTINGS_LANGUAGE_ZH;
    }
    return (settings_language_t)lang;
}

const char *i18n_get(i18n_str_id_t id) {
    if (id >= I18N_STR_COUNT) {
        return "";
    }
    settings_language_t lang = i18n_get_lang();
    return i18n_table[id][lang];
}

const char *i18n_get_style_name(uint32_t style_idx) {
    static const i18n_str_id_t style_ids[4] = {
        I18N_STR_STYLE_IRON,
        I18N_STR_STYLE_RAINBOW,
        I18N_STR_STYLE_WHITE_HOT,
        I18N_STR_STYLE_BLACK_HOT,
    };
    if (style_idx >= 4U) {
        return "";
    }
    return i18n_get(style_ids[style_idx]);
}

const char *i18n_get_lang_name(uint32_t lang_idx) {
    if (lang_idx == SETTINGS_LANGUAGE_EN) {
        return i18n_get(I18N_STR_LANG_EN);
    }
    if (lang_idx == SETTINGS_LANGUAGE_ZH) {
        return i18n_get(I18N_STR_LANG_ZH);
    }
    return "";
}

const char *i18n_get_scale_name(uint32_t value) {
    if (value == 0U) {
        return i18n_get(I18N_STR_SCALE_NEAREST);
    }
    if (value == 1U || value == 2U) {
        return i18n_get(I18N_STR_SCALE_BILINEAR);
    }
    return "";
}
