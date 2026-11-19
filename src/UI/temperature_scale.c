#include "temperature_scale.h"
#include "ui_theme.h"
#include "colour.h"
#include "gradient.h"
#include "settings.h"




#define SCALE_BAR_HEIGHT 176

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

static lv_style_t container_style;
static lv_style_t temperature_scale_style;
static lv_style_t label_style;
LV_FONT_DECLARE(ui_font_mono_14);
static lv_obj_t *container;
static lv_obj_t *scale_bar;
static lv_obj_t *tick;
static lv_obj_t *max_label;
static lv_obj_t *min_label;

static void init_styles();
static void generate_img_temperature_scale_data();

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
        int32_t tick_x = lv_obj_get_x(scale_bar) - 7;
        int32_t tick_y = lv_obj_get_y(scale_bar) + (int32_t)(pos * (float)(lv_obj_get_height(scale_bar) - 1) + 0.5f) - 4;
        lv_obj_set_pos(tick, tick_x, tick_y);
    }
}