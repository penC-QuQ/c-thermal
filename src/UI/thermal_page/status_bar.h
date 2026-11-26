#ifndef __STATUS_BAR_H_
#define __STATUS_BAR_H_

#include "lvgl.h"
#include "battery.h"
#include "bezier3.h"
#include "colour.h"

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

/* 状态栏展开成菜单面板：宽度先"吸气"变宽，高度随后下展并轻微回弹 */
#define STATUS_BAR_MENU_OPEN_BEZIER_DEFAULT        STATUS_BAR_BEZIER_F(0.22f, 1.15f, 0.36f, 1.00f)
#define STATUS_BAR_MENU_OPEN_HEIGHT_BEZIER_DEFAULT STATUS_BAR_BEZIER_F(0.22f, 1.12f, 0.36f, 1.00f)
#define STATUS_BAR_MENU_CLOSE_BEZIER_DEFAULT       STATUS_BAR_BEZIER_F(0.40f, 0.00f, 0.20f, 1.00f)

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

/* 收起态：高度固定，宽度按内容计算（因此不使用 LV_RADIUS_CIRCLE，圆角取高度一半） */
#define STATUS_BAR_COLLAPSED_HEIGHT             22
#define STATUS_BAR_COLLAPSED_RADIUS             11

/* 展开成菜单面板后的几何：顶部位置不变，向下生长 */
#define STATUS_BAR_EXPANDED_WIDTH               168
#define STATUS_BAR_EXPANDED_HEIGHT              126
#define STATUS_BAR_EXPANDED_RADIUS              18
#define STATUS_BAR_DIVIDER_TOP                  26
#define STATUS_BAR_DIVIDER_WIDTH                136
#define STATUS_BAR_MENU_TOP                     34
#define STATUS_BAR_MENU_ITEM_HEIGHT             26
#define STATUS_BAR_MENU_ITEM_GAP                4
#define STATUS_BAR_MENU_HEIGHT                  (STATUS_BAR_MENU_ITEM_HEIGHT * 3 + STATUS_BAR_MENU_ITEM_GAP * 2)

#define STATUS_BAR_MENU_OPEN_WIDTH_DURATION_MS      150U
#define STATUS_BAR_MENU_OPEN_WIDTH_DELAY_MS         0U
#define STATUS_BAR_MENU_OPEN_HEIGHT_DURATION_MS     280U
#define STATUS_BAR_MENU_OPEN_HEIGHT_DELAY_MS        60U
#define STATUS_BAR_MENU_DIVIDER_DURATION_MS         160U
#define STATUS_BAR_MENU_DIVIDER_DELAY_MS            140U
#define STATUS_BAR_MENU_CLOSE_HEIGHT_DURATION_MS    200U
#define STATUS_BAR_MENU_CLOSE_HEIGHT_DELAY_MS       40U
#define STATUS_BAR_MENU_CLOSE_WIDTH_DURATION_MS     160U
#define STATUS_BAR_MENU_CLOSE_WIDTH_DELAY_MS        120U

typedef struct {
    struct bezier enter_bezier;         /* 进入界面：状态栏展开贝塞尔曲线 (x1, y1, x2, y2，基准 0~1024) */
    struct bezier enter_content_bezier; /* 进入界面：内部文字/图标渐显贝塞尔曲线 */
    struct bezier expand_bezier;        /* 插入SD卡：状态栏变长贝塞尔曲线 (x1, y1, x2, y2，基准 0~1024) */
    struct bezier collapse_bezier;      /* 拔出SD卡：状态栏缩短贝塞尔曲线 (x1, y1, x2, y2，基准 0~1024) */
    struct bezier icon_show_bezier;     /* 插入SD卡：SD卡图标渐显贝塞尔曲线 */
    struct bezier icon_hide_bezier;     /* 拔出SD卡：SD卡图标渐隐贝塞尔曲线 */
    struct bezier menu_open_bezier;     /* 展开菜单：状态栏变宽贝塞尔曲线 */
    struct bezier menu_open_height_bezier; /* 展开菜单：面板向下生长贝塞尔曲线 */
    struct bezier menu_close_bezier;    /* 收起菜单：面板缩回贝塞尔曲线 */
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
    uint32_t menu_open_width_duration_ms;   /* 展开菜单：变宽时长 (ms) */
    uint32_t menu_open_width_delay_ms;      /* 展开菜单：变宽延迟 (ms) */
    uint32_t menu_open_height_duration_ms;  /* 展开菜单：下展时长 (ms) */
    uint32_t menu_open_height_delay_ms;     /* 展开菜单：下展延迟 (ms) */
    uint32_t menu_divider_duration_ms;      /* 分割线展开/收起时长 (ms) */
    uint32_t menu_divider_delay_ms;         /* 分割线展开延迟 (ms) */
    uint32_t menu_close_height_duration_ms; /* 收起菜单：高度缩回时长 (ms) */
    uint32_t menu_close_height_delay_ms;    /* 收起菜单：高度缩回延迟 (ms) */
    uint32_t menu_close_width_duration_ms;  /* 收起菜单：宽度缩回时长 (ms) */
    uint32_t menu_close_width_delay_ms;     /* 收起菜单：宽度缩回延迟 (ms) */
} status_bar_anim_config_t;

void status_bar_create();
void status_bar_updata_battery_ico(float battery_voltage,  battery_state_t battery_state);
void status_bar_updata_sd_card_ico(bool inserted);
void status_bar_updata_usb_ico(bool connected);
void status_bar_refresh_text(void);

void status_bar_set_anim_config(const status_bar_anim_config_t *config);
void status_bar_get_anim_config(status_bar_anim_config_t *config);

/* 状态栏常驻在顶层图层，展开成菜单面板时菜单项挂在这个容器里 */
lv_obj_t *status_bar_menu_area(void);
void status_bar_menu_expand(void);
void status_bar_menu_collapse(void);
bool status_bar_menu_is_open(void);

/* 状态栏只属于热成像页：其它页面切走时藏起来 */
void status_bar_set_visible(bool visible);

/* 灵动岛通知：从状态栏展开显示一条消息，duration_ms 为 0 时用默认时长 */
void status_bar_notify_show(const char *text, uint32_t duration_ms);
/* 短提示：不做 1500ms 最短停留钳制，用于紧跟在 loading 之后的简短结果 */
void status_bar_notify_show_short(const char *text, uint32_t duration_ms);
/* 灵动岛通知（常驻）：左侧带旋转 spinner，直到被下一条消息替换 */
void status_bar_notify_show_loading(const char *text);
/* 收起常驻 loading 通知（普通消息不受影响） */
void status_bar_notify_hide_loading(void);

/* 拍照保存：左侧带本次拍摄的 32x24 原生缩略图，底部扫描条循环 */
void status_bar_notify_show_photo_loading(const char *text, const RGB888_t *thumb);
/* 拍照保存完成：保留缩略图，扫描条转绿色填充，状态槽出现 ✓ */
void status_bar_notify_show_photo_done(const char *text, uint32_t duration_ms);

#endif
