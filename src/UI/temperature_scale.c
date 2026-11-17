#include "temperature_scale.h"
#include "colour.h"
#include "gradient.h"
#include "settings.h"




static RGB565_t img_temperature_scale_data[1 * 128] = {0};

static lv_image_dsc_t img_temperature_scale = {
  .header.cf = LV_COLOR_FORMAT_RGB565,
  .header.magic = LV_IMAGE_HEADER_MAGIC,
  .header.w = 1,
  .header.h = 128,
  .data_size = 1 * 128 * 2,
  .data = (const uint8_t*)img_temperature_scale_data
};


static lv_style_t container_style;
static lv_style_t temperature_scale_style;
static lv_style_t label_style;
LV_FONT_DECLARE(ui_font_mono_14);
static lv_obj_t *container;
static lv_obj_t *max_label;
static lv_obj_t *min_label;

static void init_styles();
static void generate_img_temperature_scale_data();

void temperature_scale_create(lv_obj_t *parent) {
    init_styles();
    
    container = lv_obj_create(parent);
    lv_obj_null_on_delete(&container);
    lv_obj_set_scrollbar_mode(container, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_layout(container,  LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(container,  LV_FLEX_ALIGN_SPACE_EVENLY,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_SPACE_EVENLY);
    lv_obj_add_style(container,  &container_style,  LV_STATE_DEFAULT);

    max_label = lv_label_create(container);
    lv_obj_add_style(max_label, &label_style, LV_STATE_DEFAULT);

    lv_obj_t *temperature_scale = lv_obj_create(container);
    lv_obj_set_scrollbar_mode(temperature_scale, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(temperature_scale,  &temperature_scale_style,  LV_STATE_DEFAULT);
    
    generate_img_temperature_scale_data();

    lv_obj_t *img = lv_image_create(temperature_scale);
    lv_image_set_src(img, &img_temperature_scale);
    lv_image_set_scale_x(img,  32*256);

    min_label = lv_label_create(container);
    lv_obj_add_style(min_label, &label_style, LV_STATE_DEFAULT);
   
}

static void init_styles() {
    static bool styles_initialized = false;

    if(styles_initialized)return;

    lv_style_init(&container_style);
    lv_style_set_align(&container_style,  LV_ALIGN_RIGHT_MID);
    lv_style_set_width(&container_style,  LV_SIZE_CONTENT);
    lv_style_set_height(&container_style,  LV_SIZE_CONTENT);
    lv_style_set_pad_all(&container_style,  0);
    lv_style_set_pad_top(&container_style,  5);
    lv_style_set_pad_bottom(&container_style,  5);
    
    lv_style_init(&temperature_scale_style);
    lv_style_set_align(&temperature_scale_style,  LV_ALIGN_CENTER);
    lv_style_set_width(&temperature_scale_style,  32);
    lv_style_set_height(&temperature_scale_style,  128);
    lv_style_set_pad_all(&temperature_scale_style,  0);
    lv_style_set_clip_corner(&temperature_scale_style,  true);

    lv_style_init(&label_style);
    lv_style_set_text_font(&label_style, &ui_font_mono_14);

    styles_initialized = true;
}

static void generate_img_temperature_scale_data() {
    RGB888_t color;
    gradient_style_t style;
    
    style = (gradient_style_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);

    for(uint16_t i = 0;  i < 128;  i++) {
        color = Gradient_Ramp_Pixel((1<<16)-1 - (1<<9)*i, style);
        img_temperature_scale_data[i] = RGB888_To_RGB565(color);
    }
}


void temperature_scale_update(temp_t temp) {
    char text[10];

    if(container == NULL)return;

    snprintf(text,  10,  "%0.1f",  temp.max);
    lv_label_set_text(max_label,  text);

    snprintf(text,  10,  "%0.1f",  temp.min);
    lv_label_set_text(min_label,  text);
}