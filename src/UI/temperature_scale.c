#include "temperature_scale.h"
#include "ui_theme.h"
#include "colour.h"
#include "gradient.h"
#include "settings.h"
#include "bezier3.h"
#include "log.h"
#include <math.h>
#include <string.h>




#define SCALE_BAR_HEIGHT 176

#define CURVE_POINTS 120
#define CURVE_SAMPLE_INTERVAL_MS 500
#define CURVE_CARD_W 128
#define CURVE_CARD_H 176
#define CURVE_IMG_W 120
#define CURVE_IMG_H 132
#define CURVE_ANIM_MS 220
#define CURVE_TEMP_MIN (-40.0f)
#define CURVE_TEMP_MAX (300.0f)
#define CURVE_OPEN_BEZIER  { 225, 1177, 369, 1024 }
#define CURVE_CLOSE_BEZIER { 410, 0, 205, 1024 }

/* 拨轮向下拨是 enc_diff<0，编辑模式下 LVGL 发 LV_KEY_LEFT；实测方向相反时只改这两个宏 */
#define CURVE_KEY_EXPAND LV_KEY_LEFT
#define CURVE_KEY_COLLAPSE LV_KEY_RIGHT

static RGB565_t img_temperature_scale_data[1 * SCALE_BAR_HEIGHT] = {0};

static lv_image_dsc_t img_temperature_scale = {
  .header.cf = LV_COLOR_FORMAT_RGB565,
  .header.magic = LV_IMAGE_HEADER_MAGIC,
  .header.w = 1,
  .header.h = SCALE_BAR_HEIGHT,
  .data_size = 1 * SCALE_BAR_HEIGHT * 2,
  .data = (const uint8_t*)img_temperature_scale_data
};

static const uint8_t icon_scale_tick_map[6 * 8] = {
    0xff, 0x40, 0x00, 0x00, 0x00, 0x00,
    0xff, 0xff, 0x80, 0x00, 0x00, 0x00,
    0xff, 0xff, 0xff, 0xc0, 0x10, 0x00,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xa0,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xa0,
    0xff, 0xff, 0xff, 0xc0, 0x10, 0x00,
    0xff, 0xff, 0x80, 0x00, 0x00, 0x00,
    0xff, 0x40, 0x00, 0x00, 0x00, 0x00,
};

static const lv_image_dsc_t icon_scale_tick = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 6,
    .header.h = 8,
    .header.stride = 6,
    .data_size = sizeof(icon_scale_tick_map),
    .data = icon_scale_tick_map,
};

typedef struct {
    float max;
    float center;
    float min;
} curve_sample_t;

static RGB565_t curve_img_px[CURVE_IMG_W * CURVE_IMG_H];

static lv_image_dsc_t curve_img_dsc = {
    .header.cf = LV_COLOR_FORMAT_RGB565,
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.w = CURVE_IMG_W,
    .header.h = CURVE_IMG_H,
    .header.stride = CURVE_IMG_W * 2,
    .data_size = CURVE_IMG_W * CURVE_IMG_H * 2,
    .data = (const uint8_t*)curve_img_px
};

static curve_sample_t curve_samples[CURVE_POINTS];
static uint16_t curve_head;
static uint16_t curve_count;
static uint32_t curve_last_sample_tick;

static lv_style_t container_style;
static lv_style_t temperature_scale_style;
static lv_style_t label_style;
LV_FONT_DECLARE(ui_font_mono_14);
static lv_obj_t *container;
static lv_obj_t *scale_bar;
static lv_obj_t *tick;
static lv_obj_t *max_label;
static lv_obj_t *min_label;
static lv_obj_t *curve_wrapper;
static lv_obj_t *curve_card;
static lv_obj_t *curve_img_obj;
static lv_obj_t *curve_max_label;
static lv_obj_t *curve_min_label;
static lv_obj_t *curve_time_label;
static bool curve_expanded;
static bool curve_bad_sample_logged;

#define TICK_ANIM_PERIOD_MS LV_DEF_REFR_PERIOD
#define TICK_SPRING_OMEGA   32.0f
#define TICK_MAX_SPEED      600.0f
#define TICK_MAX_ACCEL      12000.0f
#define TICK_MAX_BRAKE      20000.0f

static float tick_anim_y;
static float tick_anim_vy;
static float tick_target_y;
static int32_t tick_base_x;
static int32_t tick_last_x;
static int32_t tick_last_y;
static uint32_t tick_anim_tick;
static bool tick_anim_valid;

static void init_styles();
static void generate_img_temperature_scale_data();
static void curve_create(lv_obj_t *parent);
static void curve_sample(temp_t temp);
static void curve_render(void);
static void curve_sync_position(void);
static void anim_curve_x_cb(void *var, int32_t v);
static void curve_collapse_completed_cb(lv_anim_t *a);
static void tick_delete_cb(lv_event_t *e);
static void tick_anim_timer_cb(lv_timer_t *t);

void temperature_scale_create(lv_obj_t *parent) {
    init_styles();
    
    container = lv_obj_create(parent);
    lv_obj_null_on_delete(&container);
    lv_obj_remove_style_all(container);
    lv_obj_remove_flag(container, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(container, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_scrollbar_mode(container, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_layout(container, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_style(container, &container_style, LV_STATE_DEFAULT);
    lv_obj_align(container, LV_ALIGN_RIGHT_MID, -6, 0);

    max_label = lv_label_create(container);
    lv_obj_null_on_delete(&max_label);
    lv_obj_add_style(max_label, &label_style, LV_STATE_DEFAULT);
    lv_label_set_text(max_label, "0.0");

    scale_bar = lv_obj_create(container);
    lv_obj_null_on_delete(&scale_bar);
    lv_obj_remove_style_all(scale_bar);
    lv_obj_remove_flag(scale_bar, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scrollbar_mode(scale_bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(scale_bar, &temperature_scale_style, LV_STATE_DEFAULT);
    
    generate_img_temperature_scale_data();

    lv_obj_t *img = lv_image_create(scale_bar);
    lv_image_set_src(img, &img_temperature_scale);
    lv_image_set_pivot(img, 0, 0);
    lv_obj_set_pos(img, 0, 0);
    lv_image_set_scale_x(img, 10 * 256);

    min_label = lv_label_create(container);
    lv_obj_null_on_delete(&min_label);
    lv_obj_add_style(min_label, &label_style, LV_STATE_DEFAULT);
    lv_label_set_text(min_label, "0.0");

    tick = lv_image_create(container);
    lv_obj_null_on_delete(&tick);
    lv_obj_add_flag(tick, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_image_set_src(tick, &icon_scale_tick);
    lv_obj_set_style_image_recolor(tick, lv_color_hex(0xFFFFFF), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(tick, LV_OPA_COVER, LV_STATE_DEFAULT);

    lv_obj_update_layout(container);
    lv_obj_set_pos(tick, lv_obj_get_x(scale_bar) - 7, lv_obj_get_y(scale_bar) + SCALE_BAR_HEIGHT / 2 - 4);

    tick_anim_valid = false;
    tick_anim_y = 0.0f;
    tick_anim_vy = 0.0f;
    tick_last_x = 0;
    tick_last_y = 0;
    tick_anim_tick = lv_tick_get();
    lv_timer_t *timer = lv_timer_create(tick_anim_timer_cb, TICK_ANIM_PERIOD_MS, NULL);
    if (timer != NULL) lv_obj_set_user_data(container, timer);
    lv_obj_add_event_cb(container, tick_delete_cb, LV_EVENT_DELETE, NULL);

    curve_create(parent);
}

static void init_styles() {
    static bool styles_initialized = false;

    if(styles_initialized)return;

    lv_style_init(&container_style);
    lv_style_set_width(&container_style, LV_SIZE_CONTENT);
    lv_style_set_min_width(&container_style, 40);
    lv_style_set_height(&container_style, 228);
    lv_style_set_bg_opa(&container_style, LV_OPA_TRANSP);
    lv_style_set_border_width(&container_style, 0);
    lv_style_set_shadow_width(&container_style, 0);
    lv_style_set_pad_all(&container_style, 0);
    lv_style_set_pad_row(&container_style, 4);
    
    lv_style_init(&temperature_scale_style);
    lv_style_set_width(&temperature_scale_style, 10);
    lv_style_set_height(&temperature_scale_style, SCALE_BAR_HEIGHT);
    lv_style_set_bg_opa(&temperature_scale_style, LV_OPA_TRANSP);
    lv_style_set_border_color(&temperature_scale_style, lv_color_hex(0xFFFFFF));
    lv_style_set_border_width(&temperature_scale_style, 1);
    lv_style_set_border_opa(&temperature_scale_style, 46);
    lv_style_set_border_post(&temperature_scale_style, true);
    lv_style_set_shadow_width(&temperature_scale_style, 0);
    lv_style_set_radius(&temperature_scale_style, 5);
    lv_style_set_pad_all(&temperature_scale_style, 0);
    lv_style_set_clip_corner(&temperature_scale_style, true);

    lv_style_init(&label_style);
    lv_style_set_bg_color(&label_style, lv_color_hex(0x000000));
    lv_style_set_bg_opa(&label_style, 140);
    lv_style_set_radius(&label_style, UI_RADIUS_CHIP);
    lv_style_set_pad_hor(&label_style, 4);
    lv_style_set_pad_ver(&label_style, 1);
    lv_style_set_text_font(&label_style, &ui_font_mono_14);
    lv_style_set_text_color(&label_style, lv_color_hex(UI_COLOR_TEXT));

    styles_initialized = true;
}

static void generate_img_temperature_scale_data() {
    RGB888_t color;
    gradient_style_t style;
    
    style = (gradient_style_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);

    for(uint16_t i = 0; i < SCALE_BAR_HEIGHT; i++) {
        uint32_t level = ((uint32_t)(SCALE_BAR_HEIGHT - 1 - i) * 65535U) / (SCALE_BAR_HEIGHT - 1);
        color = Gradient_Ramp_Pixel((uint16_t)level, style);
        img_temperature_scale_data[i] = RGB888_To_RGB565(color);
    }
}


static RGB565_t curve_color(uint32_t rgb) {
    RGB888_t color;

    color.r = (uint8_t)(rgb >> 16);
    color.g = (uint8_t)(rgb >> 8);
    color.b = (uint8_t)rgb;

    return RGB888_To_RGB565(color);
}

static bool curve_is_finite(float value) {
    uint32_t bits;

    memcpy(&bits, &value, sizeof(bits));
    return (bits & 0x7F800000U) != 0x7F800000U;
}

static uint32_t curve_float_bits(float value) {
    uint32_t bits;

    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static bool curve_is_valid_sample(const curve_sample_t *sample) {
    if(!curve_is_finite(sample->max) || !curve_is_finite(sample->center) || !curve_is_finite(sample->min)) return false;
    if(sample->max < CURVE_TEMP_MIN || sample->max > CURVE_TEMP_MAX) return false;
    if(sample->center < CURVE_TEMP_MIN || sample->center > CURVE_TEMP_MAX) return false;
    if(sample->min < CURVE_TEMP_MIN || sample->min > CURVE_TEMP_MAX) return false;
    if(sample->max < sample->min) return false;

    return true;
}

static void curve_plot(int32_t x, int32_t y, RGB565_t color, bool thick) {
    if(x < 0 || x >= CURVE_IMG_W || y < 0 || y >= CURVE_IMG_H) return;

    curve_img_px[y * CURVE_IMG_W + x] = color;
    if(thick && (y + 1) < CURVE_IMG_H) {
        curve_img_px[(y + 1) * CURVE_IMG_W + x] = color;
    }
}

static void curve_draw_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, RGB565_t color, bool thick) {
    int32_t dx = x1 - x0;
    int32_t dy = y1 - y0;
    int32_t sx = (dx < 0) ? -1 : 1;
    int32_t sy = (dy < 0) ? -1 : 1;
    int32_t err;
    int32_t e2;

    if(dx < 0) dx = -dx;
    if(dy < 0) dy = -dy;
    err = dx - dy;

    while(1) {
        curve_plot(x0, y0, color, thick);
        if(x0 == x1 && y0 == y1) break;

        e2 = err * 2;
        if(e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if(e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static int32_t curve_map_y(float value, float lo, float hi) {
    float k = (hi > lo) ? ((hi - value) / (hi - lo)) : 0.5f;
    int32_t y = (int32_t)(k * (float)(CURVE_IMG_H - 1) + 0.5f);

    if(y < 0) y = 0;
    if(y >= CURVE_IMG_H) y = CURVE_IMG_H - 1;

    return y;
}

static void curve_render(void) {
    RGB565_t bg;
    RGB565_t grid;
    RGB565_t color_max;
    RGB565_t color_center;
    RGB565_t color_min;
    char text[16];
    int32_t i;
    int32_t idx;
    int32_t first = 0;
    int32_t x;
    int32_t y_max = 0;
    int32_t y_center = 0;
    int32_t y_min = 0;
    int32_t prev_max = 0;
    int32_t prev_center = 0;
    int32_t prev_min = 0;
    float lo = 0.0f;
    float hi = 0.0f;
    float span;
    float window_max = 0.0f;
    float window_min = 0.0f;
    bool range_ready = false;
    bool prev_valid = false;

    if(curve_img_obj == NULL) return;

    bg = curve_color(UI_COLOR_BG);
    grid = curve_color(UI_COLOR_DIVIDER);
    color_max = curve_color(UI_COLOR_HOT);
    color_center = curve_color(UI_COLOR_TEXT);
    color_min = curve_color(UI_COLOR_COLD);

    for(i = 0; i < CURVE_IMG_W * CURVE_IMG_H; i++) {
        curve_img_px[i] = bg;
    }
    for(i = 1; i <= 3; i++) {
        int32_t gy = CURVE_IMG_H * i / 4;
        for(x = 0; x < CURVE_IMG_W; x++) {
            curve_img_px[gy * CURVE_IMG_W + x] = grid;
        }
    }

    if(curve_count > 0) {
        first = (curve_count < CURVE_POINTS) ? 0 : curve_head;

        for(i = 0; i < curve_count; i++) {
            idx = first + i;
            if(idx >= CURVE_POINTS) idx -= CURVE_POINTS;
            if(!curve_is_valid_sample(&curve_samples[idx])) continue;

            if(!range_ready) {
                lo = curve_samples[idx].min;
                hi = curve_samples[idx].max;
                range_ready = true;
            } else {
                if(curve_samples[idx].min < lo) lo = curve_samples[idx].min;
                if(curve_samples[idx].max > hi) hi = curve_samples[idx].max;
            }
        }
    }

    if(range_ready) {
        window_min = lo;
        window_max = hi;

        span = hi - lo;
        if(!curve_is_finite(span) || span < 1.0f) {
            float mid = (hi + lo) * 0.5f;
            if(!curve_is_finite(mid)) mid = 0.0f;
            lo = mid - 0.5f;
            hi = mid + 0.5f;
            span = 1.0f;
        }
        lo -= span * 0.08f;
        hi += span * 0.08f;

        if(!curve_is_finite(lo) || !curve_is_finite(hi) || !(hi > lo)) {
            range_ready = false;
        }
    }

    if(range_ready) {
        x = CURVE_IMG_W - curve_count;
        for(i = 0; i < curve_count; i++) {
            idx = first + i;
            if(idx >= CURVE_POINTS) idx -= CURVE_POINTS;

            if(!curve_is_valid_sample(&curve_samples[idx])) {
                prev_valid = false;
                x++;
                continue;
            }

            y_max = curve_map_y(curve_samples[idx].max, lo, hi);
            y_center = curve_map_y(curve_samples[idx].center, lo, hi);
            y_min = curve_map_y(curve_samples[idx].min, lo, hi);

            if(prev_valid) {
                curve_draw_line(x - 1, prev_max, x, y_max, color_max, false);
                curve_draw_line(x - 1, prev_min, x, y_min, color_min, false);
                curve_draw_line(x - 1, prev_center, x, y_center, color_center, true);
            } else {
                curve_plot(x, y_max, color_max, false);
                curve_plot(x, y_center, color_center, true);
                curve_plot(x, y_min, color_min, false);
            }

            prev_max = y_max;
            prev_center = y_center;
            prev_min = y_min;
            prev_valid = true;
            x++;
        }
    }

    if(curve_max_label != NULL) {
        if(range_ready && curve_is_finite(window_max)) {
            snprintf(text, sizeof(text), "%.1f", window_max);
        } else {
            snprintf(text, sizeof(text), "--");
        }
        lv_label_set_text(curve_max_label, text);
    }
    if(curve_min_label != NULL) {
        if(range_ready && curve_is_finite(window_min)) {
            snprintf(text, sizeof(text), "%.1f", window_min);
        } else {
            snprintf(text, sizeof(text), "--");
        }
        lv_label_set_text(curve_min_label, text);
    }

    lv_image_cache_drop(&curve_img_dsc);
    lv_image_set_src(curve_img_obj, &curve_img_dsc);
    lv_obj_invalidate(curve_img_obj);
}

static void curve_create(lv_obj_t *parent) {
    curve_head = 0;
    curve_count = 0;
    curve_last_sample_tick = 0;
    curve_expanded = false;
    curve_bad_sample_logged = false;

    curve_wrapper = lv_obj_create(parent);
    lv_obj_null_on_delete(&curve_wrapper);
    lv_obj_remove_style_all(curve_wrapper);
    lv_obj_remove_flag(curve_wrapper, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scrollbar_mode(curve_wrapper, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_size(curve_wrapper, CURVE_CARD_W, CURVE_CARD_H);
    lv_obj_set_pos(curve_wrapper,
                   lv_obj_get_x(container) + lv_obj_get_x(scale_bar) - 6 - CURVE_CARD_W,
                   lv_obj_get_y(container) + lv_obj_get_y(scale_bar));
    lv_obj_add_flag(curve_wrapper, LV_OBJ_FLAG_HIDDEN);

    curve_card = lv_obj_create(curve_wrapper);
    lv_obj_null_on_delete(&curve_card);
    lv_obj_remove_style_all(curve_card);
    lv_obj_remove_flag(curve_card, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scrollbar_mode(curve_card, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_size(curve_card, CURVE_CARD_W, CURVE_CARD_H);
    lv_obj_set_pos(curve_card, CURVE_CARD_W, 0);
    lv_obj_set_style_bg_color(curve_card, lv_color_hex(UI_COLOR_BG), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(curve_card, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(curve_card, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(curve_card, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(curve_card, 10, LV_STATE_DEFAULT);
    lv_obj_set_style_clip_corner(curve_card, true, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(curve_card, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(curve_card, 0, LV_STATE_DEFAULT);

    curve_img_obj = lv_image_create(curve_card);
    lv_obj_null_on_delete(&curve_img_obj);
    lv_obj_set_pos(curve_img_obj, 4, 20);
    lv_obj_set_size(curve_img_obj, CURVE_IMG_W, CURVE_IMG_H);
    lv_image_set_src(curve_img_obj, &curve_img_dsc);

    curve_max_label = lv_label_create(curve_card);
    lv_obj_null_on_delete(&curve_max_label);
    lv_obj_add_style(curve_max_label, &label_style, LV_STATE_DEFAULT);
    lv_obj_set_pos(curve_max_label, 6, 2);
    lv_label_set_text(curve_max_label, "0.0");

    curve_min_label = lv_label_create(curve_card);
    lv_obj_null_on_delete(&curve_min_label);
    lv_obj_add_style(curve_min_label, &label_style, LV_STATE_DEFAULT);
    lv_obj_align(curve_min_label, LV_ALIGN_BOTTOM_LEFT, 6, -2);
    lv_label_set_text(curve_min_label, "0.0");

    curve_time_label = lv_label_create(curve_card);
    lv_obj_null_on_delete(&curve_time_label);
    lv_obj_set_style_text_font(curve_time_label, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(curve_time_label, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);
    lv_obj_align(curve_time_label, LV_ALIGN_BOTTOM_RIGHT, -6, -2);
    lv_label_set_text(curve_time_label, "60s");
}

static void curve_sample(temp_t temp) {
    uint32_t now = lv_tick_get();
    curve_sample_t sample;

    if((uint32_t)(now - curve_last_sample_tick) < CURVE_SAMPLE_INTERVAL_MS) return;

    sample.max = temp.max;
    sample.center = temp.center;
    sample.min = temp.min;

    if(!curve_is_valid_sample(&sample)) {
        if(!curve_bad_sample_logged) {
            curve_bad_sample_logged = true;
            log_warning("温度曲线样本超出量程，已丢弃: max=0x%08X center=0x%08X min=0x%08X\r\n",
                        (unsigned int)curve_float_bits(sample.max),
                        (unsigned int)curve_float_bits(sample.center),
                        (unsigned int)curve_float_bits(sample.min));
        }
        return;
    }

    curve_last_sample_tick = now;

    curve_samples[curve_head] = sample;

    curve_head++;
    if(curve_head >= CURVE_POINTS) curve_head = 0;
    if(curve_count < CURVE_POINTS) curve_count++;

    if(curve_expanded) {
        curve_render();
    }
}

static void curve_sync_position(void) {
    int32_t x;

    if(curve_wrapper == NULL || container == NULL || scale_bar == NULL) return;

    x = lv_obj_get_x(container) + lv_obj_get_x(scale_bar) - 6 - CURVE_CARD_W;
    if(lv_obj_get_x(curve_wrapper) != x) {
        lv_obj_set_x(curve_wrapper, x);
    }
}

static void anim_curve_x_cb(void *var, int32_t v) {
    lv_obj_set_x((lv_obj_t *)var, v);
}

static void curve_collapse_completed_cb(lv_anim_t *a) {
    (void)a;

    if(curve_wrapper != NULL && !curve_expanded) {
        lv_obj_add_flag(curve_wrapper, LV_OBJ_FLAG_HIDDEN);
    }
}

void temperature_scale_set_expanded(bool expanded) {
    static const struct bezier open_bezier = CURVE_OPEN_BEZIER;
    static const struct bezier close_bezier = CURVE_CLOSE_BEZIER;
    lv_anim_t anim;

    if(curve_wrapper == NULL || curve_card == NULL) return;
    if(curve_expanded == expanded) return;

    curve_expanded = expanded;
    lv_anim_delete(curve_card, anim_curve_x_cb);

    lv_anim_init(&anim);
    lv_anim_set_var(&anim, curve_card);
    lv_anim_set_values(&anim, lv_obj_get_x(curve_card), expanded ? 0 : CURVE_CARD_W);
    lv_anim_set_duration(&anim, CURVE_ANIM_MS);
    if(expanded) {
        anim_path_bezier3_create(&anim, open_bezier.x1, open_bezier.y1, open_bezier.x2, open_bezier.y2);
        lv_obj_remove_flag(curve_wrapper, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(curve_wrapper);
        curve_render();
    } else {
        anim_path_bezier3_create(&anim, close_bezier.x1, close_bezier.y1, close_bezier.x2, close_bezier.y2);
        lv_anim_set_completed_cb(&anim, curve_collapse_completed_cb);
    }
    lv_anim_set_path_cb(&anim, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&anim, anim_curve_x_cb);
    lv_anim_start(&anim);
}

bool temperature_scale_handle_key(lv_key_t key) {
    if(key == CURVE_KEY_EXPAND) {
        temperature_scale_set_expanded(true);
        return true;
    }
    if(key == CURVE_KEY_COLLAPSE) {
        temperature_scale_set_expanded(false);
        return true;
    }

    return false;
}

bool temperature_scale_is_expanded(void) {
    return curve_expanded;
}

// 临界阻尼弹簧：色带指针在 5Hz 目标更新之间也保持连续移动
static void tick_anim_timer_cb(lv_timer_t *t)
{
    uint32_t now = lv_tick_get();
    uint32_t dt_ms = now - tick_anim_tick;
    float dt;
    float ay;
    float a_cap;
    int32_t py;

    (void)t;
    if (dt_ms == 0U) return;
    tick_anim_tick = now;
    if (!tick_anim_valid || tick == NULL || container == NULL) return;

    dt = (float)dt_ms / 1000.0f;
    if (dt > 0.05f) dt = 0.05f;

    ay = TICK_SPRING_OMEGA * TICK_SPRING_OMEGA * (tick_target_y - tick_anim_y)
         - 2.0f * TICK_SPRING_OMEGA * tick_anim_vy;
    // 速度只能经加速度逐步改变：加速段收得更紧，减速段留足上限避免过冲
    a_cap = ((ay * tick_anim_vy) >= 0.0f) ? TICK_MAX_ACCEL : TICK_MAX_BRAKE;
    if (ay > a_cap) ay = a_cap;
    if (ay < -a_cap) ay = -a_cap;
    tick_anim_vy += ay * dt;
    if (tick_anim_vy > TICK_MAX_SPEED) tick_anim_vy = TICK_MAX_SPEED;
    if (tick_anim_vy < -TICK_MAX_SPEED) tick_anim_vy = -TICK_MAX_SPEED;
    tick_anim_y += tick_anim_vy * dt;

    if (fabsf(tick_target_y - tick_anim_y) < 0.5f && fabsf(tick_anim_vy) < 20.0f) {
        tick_anim_y = tick_target_y;
        tick_anim_vy = 0.0f;
    }

    py = (int32_t)(tick_anim_y + 0.5f);
    if (py == tick_last_y && tick_base_x == tick_last_x) return;

    tick_last_y = py;
    tick_last_x = tick_base_x;
    lv_obj_set_pos(tick, tick_base_x, py);
}

static void tick_delete_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_timer_t *timer = lv_obj_get_user_data(obj);

    tick_anim_valid = false;
    if (timer != NULL) {
        lv_timer_delete(timer);
        lv_obj_set_user_data(obj, NULL);
    }
}

void temperature_scale_update(temp_t temp) {
    char text[12];

    if(container == NULL) return;

    snprintf(text, sizeof(text), "%.1f", temp.max);
    lv_label_set_text(max_label, text);

    snprintf(text, sizeof(text), "%.1f", temp.min);
    lv_label_set_text(min_label, text);

    if(scale_bar != NULL && tick != NULL) {
        lv_obj_update_layout(container);
        float span = temp.max - temp.min;
        float pos = (span > 0.0001f) ? ((temp.max - temp.center) / span) : 0.5f;
        if(pos < 0.0f) pos = 0.0f;
        if(pos > 1.0f) pos = 1.0f;
        tick_base_x = lv_obj_get_x(scale_bar) - 7;
        tick_target_y = (float)(lv_obj_get_y(scale_bar)
                        + (int32_t)(pos * (float)(lv_obj_get_height(scale_bar) - 1) + 0.5f) - 4);
        if(!tick_anim_valid) {
            tick_anim_valid = true;
            tick_anim_y = tick_target_y;
            tick_anim_vy = 0.0f;
            tick_last_x = tick_base_x;
            tick_last_y = (int32_t)(tick_anim_y + 0.5f);
            lv_obj_set_pos(tick, tick_last_x, tick_last_y);
        }
    }

    curve_sync_position();
    curve_sample(temp);
}