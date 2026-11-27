#include "shutdown_animation.h"
#include "lvgl.h"
#include "ui_theme.h"
#include "bezier3.h"
#include "xmc_lcd.h"


#define SHUTDOWN_SCREEN_W               320
#define SHUTDOWN_SCREEN_H               240
#define SHUTDOWN_CRT_BAR_MS             300
#define SHUTDOWN_CRT_LINE_FADE_MS       50
#define SHUTDOWN_CRT_LINE_FADE_DELAY_MS 250
#define SHUTDOWN_CRT_LINE_MS            200
#define SHUTDOWN_CRT_LINE_DELAY_MS      300
#define SHUTDOWN_BACKLIGHT_MS           220
#define SHUTDOWN_BACKLIGHT_DELAY_MS     520

static lv_obj_t *shutdown_bar_create(void);
static void shutdown_crt_start_height_anim(lv_obj_t *bar, lv_anim_exec_xcb_t exec_cb);
static void shutdown_crt_start_scanline_fade(void);
static void shutdown_crt_start_scanline_collapse(void);
static void shutdown_crt_start_backlight_fade(void);
static void shutdown_top_bar_anim_cb(void *var, int32_t h);
static void shutdown_bottom_bar_anim_cb(void *var, int32_t h);
static void shutdown_scanline_width_anim_cb(void *var, int32_t w);
static void shutdown_opa_anim_cb(void *var, int32_t opa);
static void shutdown_backlight_anim_cb(void *var, int32_t brightness);
static void shutdown_anim_completed_cb(lv_anim_t *a);

static lv_obj_t *shutdown_top_bar;
static lv_obj_t *shutdown_bottom_bar;
static lv_obj_t *shutdown_scanline;
static volatile bool shutdown_anim_done;


/* 创建 CRT 关机动画的纯黑横条 */
static lv_obj_t *shutdown_bar_create(void)
{
    lv_obj_t *bar = lv_obj_create(lv_layer_top());

    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, SHUTDOWN_SCREEN_W, 0);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x000000), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    return bar;
}

/* 启动黑边高度动画 */
static void shutdown_crt_start_height_anim(lv_obj_t *bar, lv_anim_exec_xcb_t exec_cb)
{
    lv_anim_t a;

    lv_anim_init(&a);
    lv_anim_set_var(&a, bar);
    lv_anim_set_values(&a, 0, SHUTDOWN_SCREEN_H / 2);
    lv_anim_set_duration(&a, SHUTDOWN_CRT_BAR_MS);
    /* 先蓄力再快速夹合 */
    anim_path_bezier3_create(&a, 700, 0, 200, 1024);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, exec_cb);
    lv_anim_start(&a);
}

/* 顶部黑边向下生长 */
static void shutdown_top_bar_anim_cb(void *var, int32_t h)
{
    lv_obj_set_height((lv_obj_t *)var, h);
}

/* 底部黑边向上生长 */
static void shutdown_bottom_bar_anim_cb(void *var, int32_t h)
{
    lv_obj_set_height((lv_obj_t *)var, h);
    lv_obj_set_y((lv_obj_t *)var, SHUTDOWN_SCREEN_H - h);
}

/* 扫描线水平收束并保持居中 */
static void shutdown_scanline_width_anim_cb(void *var, int32_t w)
{
    lv_obj_set_width((lv_obj_t *)var, w);
    lv_obj_set_x((lv_obj_t *)var, (SHUTDOWN_SCREEN_W - w) / 2);
}

/* 扫描线透明度动画 */
static void shutdown_opa_anim_cb(void *var, int32_t opa)
{
    lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)opa, LV_STATE_DEFAULT);
}

/* 背光渐灭 */
static void shutdown_backlight_anim_cb(void *var, int32_t brightness)
{
    (void)var;
    lcd_backlight_set_brightness_silent((uint16_t)brightness);
}

/* 关机动画结束 */
static void shutdown_anim_completed_cb(lv_anim_t *a)
{
    (void)a;
    shutdown_anim_done = true;
}

/* 扫描线淡入 */
static void shutdown_crt_start_scanline_fade(void)
{
    lv_anim_t a;

    lv_anim_init(&a);
    lv_anim_set_var(&a, shutdown_scanline);
    lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&a, SHUTDOWN_CRT_LINE_FADE_MS);
    lv_anim_set_delay(&a, SHUTDOWN_CRT_LINE_FADE_DELAY_MS);
    anim_path_bezier3_create(&a, 100, 900, 250, 1024);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, shutdown_opa_anim_cb);
    lv_anim_start(&a);
}

/* 扫描线收束到中点 */
static void shutdown_crt_start_scanline_collapse(void)
{
    lv_anim_t a;

    lv_anim_init(&a);
    lv_anim_set_var(&a, shutdown_scanline);
    lv_anim_set_values(&a, SHUTDOWN_SCREEN_W, 0);
    lv_anim_set_duration(&a, SHUTDOWN_CRT_LINE_MS);
    lv_anim_set_delay(&a, SHUTDOWN_CRT_LINE_DELAY_MS);
    /* 快速收束后缓慢收尾 */
    anim_path_bezier3_create(&a, 100, 900, 250, 1024);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, shutdown_scanline_width_anim_cb);
    lv_anim_start(&a);
}

/* 背光渐灭动画，完成后置关机标志 */
static void shutdown_crt_start_backlight_fade(void)
{
    lv_anim_t a;

    lv_anim_init(&a);
    lv_anim_set_var(&a, shutdown_top_bar);
    lv_anim_set_values(&a, (int32_t)lcd_backlight_get_brightness(), 0);
    lv_anim_set_duration(&a, SHUTDOWN_BACKLIGHT_MS);
    lv_anim_set_delay(&a, SHUTDOWN_BACKLIGHT_DELAY_MS);
    /* 先快速压暗再平滑熄灭 */
    anim_path_bezier3_create(&a, 150, 700, 300, 1024);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, shutdown_backlight_anim_cb);
    lv_anim_set_completed_cb(&a, shutdown_anim_completed_cb);
    lv_anim_start(&a);
}

/* 创建 CRT 关机动画对象并启动各段动画 */
void shutdown_animation_start(void)
{
    lv_obj_t *top_layer;

    if (shutdown_top_bar != NULL) return;

    shutdown_anim_done = false;
    top_layer = lv_layer_top();
    if (top_layer == NULL) {
        shutdown_anim_done = true;
        return;
    }

    shutdown_top_bar = shutdown_bar_create();
    shutdown_bottom_bar = shutdown_bar_create();
    lv_obj_set_y(shutdown_bottom_bar, SHUTDOWN_SCREEN_H);

    shutdown_scanline = lv_obj_create(top_layer);
    lv_obj_remove_style_all(shutdown_scanline);
    lv_obj_set_size(shutdown_scanline, SHUTDOWN_SCREEN_W, 2);
    lv_obj_set_pos(shutdown_scanline, 0, SHUTDOWN_SCREEN_H / 2 - 1);
    lv_obj_set_style_bg_color(shutdown_scanline, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(shutdown_scanline, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_opa(shutdown_scanline, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_remove_flag(shutdown_scanline, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    shutdown_crt_start_height_anim(shutdown_top_bar, shutdown_top_bar_anim_cb);
    shutdown_crt_start_height_anim(shutdown_bottom_bar, shutdown_bottom_bar_anim_cb);
    shutdown_crt_start_scanline_fade();
    shutdown_crt_start_scanline_collapse();
    shutdown_crt_start_backlight_fade();
}

bool shutdown_animation_is_done(void)
{
    return shutdown_anim_done;
}
