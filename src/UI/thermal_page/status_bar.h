#ifndef __STATUS_BAR_H_
#define __STATUS_BAR_H_

#include "lvgl.h"
#include "battery.h"
#include "bezier3.h"

/* 贝塞尔控制点归一化宏：将 0.0~1.0 转换为 LVGL 使用的 0~1024 定点值（y1/y2 可超出范围实现回弹） */
#define STATUS_BAR_BEZIER_F(x1, y1, x2, y2) \
    { (int32_t)((x1) * 1024.0f), (int32_t)((y1) * 1024.0f), (int32_t)((x2) * 1024.0f), (int32_t)((y2) * 1024.0f) }

/* 状态栏默认动画贝塞尔曲线与时长配置（可直接修改以下宏或调用 status_bar_set_anim_config 动态调节） */
#define STATUS_BAR_ENTER_BEZIER_DEFAULT         STATUS_BAR_BEZIER_F(0.22f, 1.15f, 0.36f, 1.00f)
#define STATUS_BAR_ENTER_CONTENT_BEZIER_DEFAULT STATUS_BAR_BEZIER_F(0.00f, 0.00f, 0.20f, 1.00f)
#define STATUS_BAR_EXPAND_BEZIER_DEFAULT        STATUS_BAR_BEZIER_F(0.22f, 1.18f, 0.36f, 1.00f)
#define STATUS_BAR_COLLAPSE_BEZIER_DEFAULT      STATUS_BAR_BEZIER_F(0.40f, 0.00f, 0.20f, 1.00f)
#define STATUS_BAR_ICON_SHOW_BEZIER_DEFAULT     STATUS_BAR_BEZIER_F(0.00f, 0.00f, 0.20f, 1.00f)
#define STATUS_BAR_ICON_HIDE_BEZIER_DEFAULT     STATUS_BAR_BEZIER_F(0.40f, 0.00f, 1.00f, 1.00f)

#define STATUS_BAR_ENTER_START_WIDTH            22
#define STATUS_BAR_ENTER_DURATION_MS            360U
#define STATUS_BAR_ENTER_DELAY_MS               180U
#define STATUS_BAR_ENTER_CONTENT_DURATION_MS    200U
#define STATUS_BAR_ENTER_CONTENT_DELAY_MS       280U

#define STATUS_BAR_EXPAND_DURATION_MS           320U
#define STATUS_BAR_COLLAPSE_DURATION_MS         280U
#define STATUS_BAR_ICON_SHOW_DURATION_MS        200U
#define STATUS_BAR_ICON_SHOW_DELAY_MS           140U
#define STATUS_BAR_ICON_HIDE_DURATION_MS        140U
#define STATUS_BAR_COLLAPSE_DELAY_MS            80U

typedef struct {
    struct bezier enter_bezier;         /* 进入界面：状态栏展开贝塞尔曲线 (x1, y1, x2, y2，基准 0~1024) */
    struct bezier enter_content_bezier; /* 进入界面：内部文字/图标渐显贝塞尔曲线 */
    struct bezier expand_bezier;        /* 插入SD卡：状态栏变长贝塞尔曲线 (x1, y1, x2, y2，基准 0~1024) */
    struct bezier collapse_bezier;      /* 拔出SD卡：状态栏缩短贝塞尔曲线 (x1, y1, x2, y2，基准 0~1024) */
    struct bezier icon_show_bezier;     /* 插入SD卡：SD卡图标渐显贝塞尔曲线 */
    struct bezier icon_hide_bezier;     /* 拔出SD卡：SD卡图标渐隐贝塞尔曲线 */
    uint32_t enter_duration_ms;         /* 进入界面展开时长 (ms) */
    uint32_t enter_delay_ms;            /* 进入界面展开延迟 (ms) */
    uint32_t enter_content_duration_ms; /* 进入界面内部元素渐显时长 (ms) */
    uint32_t enter_content_delay_ms;    /* 进入界面内部元素渐显延迟 (ms) */
    uint32_t expand_duration_ms;        /* 状态栏变长时长 (ms) */
    uint32_t collapse_duration_ms;      /* 状态栏缩短时长 (ms) */
    uint32_t icon_show_duration_ms;     /* SD卡图标渐显时长 (ms) */
    uint32_t icon_show_delay_ms;        /* 插入时图标相对变长动画的延迟 (ms) */
    uint32_t icon_hide_duration_ms;     /* SD卡图标渐隐时长 (ms) */
    uint32_t collapse_delay_ms;         /* 拔出时状态栏缩短相对图标渐隐的延迟 (ms) */
} status_bar_anim_config_t;

void status_bar_create();
void status_bar_updata_battery_ico(float battery_voltage,  battery_state_t battery_state);
void status_bar_updata_sd_card_ico(bool inserted);
void status_bar_updata_usb_ico(bool connected);
void status_bar_refresh_text(void);

void status_bar_set_anim_config(const status_bar_anim_config_t *config);
void status_bar_get_anim_config(status_bar_anim_config_t *config);


#endif
