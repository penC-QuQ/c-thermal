#include "settings.h"
#include "log.h"
#include "flash.h"
#include "gradient.h"
#include "scale.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#include <stdbool.h>

/* 设置区固定在最后 2KB 扇区：Bootloader 64KB + App 958KB 之后的 0x080FF800 */
#define SETTINGS_SAVE_ADDER (0x08000000 + 0xFF800)
#define SETTINGS_MAGIC 0xAABBCC67
#define SETTINGS_FPS_MAX 7U
#define SETTINGS_BRIGHTNESS_MAX 1000U
#define SETTINGS_BRIGHTNESS_DEFAULT 500U
#define SETTINGS_SAVE_DEBOUNCE_MS 500U

const settings_t default_settings = {
    .magic = SETTINGS_MAGIC,
    .thermal.fps = 0x04,
    .thermal.show_center = SETTINGS_SWITCH_STATE_ON,
    .brightness = SETTINGS_BRIGHTNESS_DEFAULT,
    .language = SETTINGS_LANGUAGE_ZH,
    .scale_algorithm = SCALE_ALGORITHM_BILINEAR_FAST,
};

static settings_t settings = default_settings;
static SemaphoreHandle_t settings_mutex = NULL;
static volatile bool settings_dirty = false;
static volatile TickType_t settings_dirty_tick = 0;

static void settings_lock(void) {
    if ((xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) && (settings_mutex != NULL)) {
        xSemaphoreTake(settings_mutex, portMAX_DELAY);
    }
}

static void settings_unlock(void) {
    if ((xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) && (settings_mutex != NULL)) {
        xSemaphoreGive(settings_mutex);
    }
}

static bool is_valid_config_value(settings_config_t config, settings_u32_t data) {
    switch (config) {
    case SETTINGS_CONFIG_SWITCH_SHOW_MAX:
    case SETTINGS_CONFIG_SWITCH_SHOW_MIN:
    case SETTINGS_CONFIG_SWITCH_SHOW_CENTER:
    case SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM:
        return (data <= SETTINGS_SWITCH_STATE_ON);
    case SETTINGS_CONFIG_U32_GRADIENT_STYLE:
        return (data <= GRADIENT_STYLE_BLACK_HOT);
    case SETTINGS_CONFIG_U32_FPS:
        return (data <= SETTINGS_FPS_MAX);
    case SETTINGS_CONFIG_U32_BRIGHTNESS:
        return (data <= SETTINGS_BRIGHTNESS_MAX);
    case SETTINGS_CONFIG_U32_LANGUAGE:
        return (data <= SETTINGS_LANGUAGE_ZH);
    case SETTINGS_CONFIG_U32_SCALE_ALGORITHM:
        return (data <= SCALE_ALGORITHM_BILINEAR_FAST);
    default:
        return false;
    }
}

static bool settings_sanitize(void) {
    bool changed = false;

    if (settings.thermal.show_max > SETTINGS_SWITCH_STATE_ON) {
        settings.thermal.show_max = default_settings.thermal.show_max;
        changed = true;
    }
    if (settings.thermal.show_min > SETTINGS_SWITCH_STATE_ON) {
        settings.thermal.show_min = default_settings.thermal.show_min;
        changed = true;
    }
    if (settings.thermal.show_center > SETTINGS_SWITCH_STATE_ON) {
        settings.thermal.show_center = default_settings.thermal.show_center;
        changed = true;
    }
    if (settings.thermal.show_histogram > SETTINGS_SWITCH_STATE_ON) {
        settings.thermal.show_histogram = default_settings.thermal.show_histogram;
        changed = true;
    }
    if (settings.thermal.gradient_style > GRADIENT_STYLE_BLACK_HOT) {
        settings.thermal.gradient_style = default_settings.thermal.gradient_style;
        changed = true;
    }
    if (settings.thermal.fps > SETTINGS_FPS_MAX) {
        settings.thermal.fps = default_settings.thermal.fps;
        changed = true;
    }
    if (settings.brightness > SETTINGS_BRIGHTNESS_MAX) {
        settings.brightness = default_settings.brightness;
        changed = true;
    }
    if (settings.language > SETTINGS_LANGUAGE_ZH) {
        settings.language = default_settings.language;
        changed = true;
    }
    if (settings.scale_algorithm > SCALE_ALGORITHM_BILINEAR_FAST) {
        settings.scale_algorithm = default_settings.scale_algorithm;
        changed = true;
    }
    return changed;
}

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
    settings_dirty = false;
    if (flash_write(SETTINGS_SAVE_ADDER, (uint16_t*)&settings, sizeof(settings)/2) != SUCCESS) {
        log_error("保存设置到闪存失败\r\n");
    }
}

void settings_flush() {
    settings_lock();
    if (settings_dirty) {
        settings_save();
    }
    settings_unlock();
}

void settings_poll() {
    if (!settings_dirty) return;
    if ((TickType_t)(xTaskGetTickCount() - settings_dirty_tick) < pdMS_TO_TICKS(SETTINGS_SAVE_DEBOUNCE_MS)) return;
    settings_flush();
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
        *config_ptr = &settings.thermal.show_min;
        break;

    case SETTINGS_CONFIG_SWITCH_SHOW_CENTER:
        *config_ptr = &settings.thermal.show_center;
        break;
    
    case SETTINGS_CONFIG_U32_GRADIENT_STYLE:
        *config_ptr = &settings.thermal.gradient_style;
        break;
    
    case SETTINGS_CONFIG_U32_FPS:
        *config_ptr = &settings.thermal.fps;
        break;

    case SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM:
        *config_ptr = &settings.thermal.show_histogram;
        break;

    case SETTINGS_CONFIG_U32_BRIGHTNESS:
        *config_ptr = &settings.brightness;
        break;

    case SETTINGS_CONFIG_U32_LANGUAGE:
        *config_ptr = &settings.language;
        break;

    case SETTINGS_CONFIG_U32_SCALE_ALGORITHM:
        *config_ptr = &settings.scale_algorithm;
        break;
    
    default:
        log_warning("未知枚举[%d]\r\n",  config);
        return -1;
    }

    return 0;
}


void settings_init() {
    if (settings_mutex == NULL) {
        settings_mutex = xSemaphoreCreateMutex();
    }
    flash_mutex_init();

    settings_load();

    if (settings.magic == SETTINGS_MAGIC) {
        if (settings_sanitize()) {
            log_warning("检测到越界设置项，已修复并回写闪存\r\n");
            settings_save();
        }
        return;
    }

    //初次执行，写入默认设置
    log_info("初次运行，向闪存写入默认设置\r\n");
    settings = default_settings;
    settings_save();
}

void settings_reset() {
    settings_lock();
    settings = default_settings;
    settings_save();
    settings_unlock();
}


settings_u32_t settings_get_config(settings_config_t config)
{
    settings_u32_t* config_ptr = 0;
    settings_u32_t val = 0;

    settings_lock();
    if (get_config_ptr(&config_ptr, config) == 0 && config_ptr != NULL) {
        val = *config_ptr;
    }
    settings_unlock();

    return val;
}


void settings_set_config(settings_config_t config,   settings_u32_t data) {
    settings_u32_t* config_ptr = 0;

    if (!is_valid_config_value(config, data)) {
        log_warning("设置参数越界被拒绝: config=%d, data=%lu\r\n", config, (unsigned long)data);
        return;
    }

    settings_lock();
    if (get_config_ptr(&config_ptr, config) == 0 && config_ptr != NULL) {
        if (*config_ptr != data) {
            *config_ptr = data;
            //延后到无操作后再写闪存，避免设置确认时阻塞 38 ms
            settings_dirty_tick = xTaskGetTickCount();
            settings_dirty = true;
        }
    }
    settings_unlock();
}

