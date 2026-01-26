#include "temperature_scale.h"
#include "colour.h"




RGB565_t img_temperature_scale_data[1 * 128] = {
    {31,  0,  0}, {31,  1,  0}, {30,  2,  0}, {30,  3,  0}, {29,  4,  0}, {29,  5,  0}, {28,  6,  0}, {28,  7,  0},
    {27,  8,  0}, {27,  9,  0}, {26, 10,  0}, {26, 11,  0}, {25, 12,  0}, {25, 13,  0}, {24, 14,  0}, {24, 15,  0},
    {23, 16,  0}, {23, 17,  0}, {22, 18,  0}, {22, 19,  0}, {21, 20,  0}, {21, 21,  0}, {20, 22,  0}, {20, 23,  0},
    {19, 24,  0}, {19, 25,  0}, {18, 26,  0}, {18, 27,  0}, {17, 28,  0}, {17, 29,  0}, {16, 30,  0}, {16, 31,  0},
    {15, 32,  0}, {15, 33,  0}, {14, 34,  0}, {14, 35,  0}, {13, 36,  0}, {13, 37,  0}, {12, 38,  0}, {12, 39,  0},
    {11, 40,  0}, {11, 41,  0}, {10, 42,  0}, {10, 43,  0}, { 9, 44,  0}, { 9, 45,  0}, { 8, 46,  0}, { 8, 47,  0},
    { 7, 48,  0}, { 7, 49,  0}, { 6, 50,  0}, { 6, 51,  0}, { 5, 52,  0}, { 5, 53,  0}, { 4, 54,  0}, { 4, 55,  0},
    { 3, 56,  0}, { 3, 57,  0}, { 2, 58,  0}, { 2, 59,  0}, { 1, 60,  0}, { 1, 61,  0}, { 0, 62,  0}, { 0, 63,  0},
    { 0, 63,  1}, { 0, 62,  2}, { 0, 61,  3}, { 0, 60,  4}, { 0, 59,  5}, { 0, 58,  6}, { 0, 57,  7}, { 0, 56,  8},
    { 0, 55,  9}, { 0, 54, 10}, { 0, 53, 11}, { 0, 52, 12}, { 0, 51, 13}, { 0, 50, 14}, { 0, 49, 15}, { 0, 48, 16},
    { 0, 47, 17}, { 0, 46, 18}, { 0, 45, 19}, { 0, 44, 20}, { 0, 43, 21}, { 0, 42, 22}, { 0, 41, 23}, { 0, 40, 24},
    { 0, 39, 25}, { 0, 38, 26}, { 0, 37, 27}, { 0, 36, 28}, { 0, 35, 29}, { 0, 34, 30}, { 0, 33, 31}, { 0, 32, 31},
    { 0, 31, 31}, { 0, 30, 31}, { 0, 29, 31}, { 0, 28, 31}, { 0, 27, 31}, { 0, 26, 31}, { 0, 25, 31}, { 0, 24, 31},
    { 0, 23, 31}, { 0, 22, 31}, { 0, 21, 31}, { 0, 20, 31}, { 0, 19, 31}, { 0, 18, 31}, { 0, 17, 31}, { 0, 16, 31},
    { 0, 15, 31}, { 0, 14, 31}, { 0, 13, 31}, { 0, 12, 31}, { 0, 11, 31}, { 0, 10, 31}, { 0,  9, 31}, { 0,  8, 31},
    { 0,  7, 31}, { 0,  6, 31}, { 0,  5, 31}, { 0,  4, 31}, { 0,  3, 31}, { 0,  2, 31}, { 0,  1, 31}, { 0,  0, 31}
};

lv_image_dsc_t img_temperature_scale = {
  .header.cf = LV_COLOR_FORMAT_RGB565,
  .header.magic = LV_IMAGE_HEADER_MAGIC,
  .header.w = 1,
  .header.h = 128,
  .data_size = 1 * 128 * 2,
  .data = (const uint8_t*)img_temperature_scale_data
};


static lv_style_t container_style;
static lv_style_t temperature_scale_style;
lv_obj_t *max_label;
lv_obj_t *min_label;

static void init_styles();


void temperature_scale_create(lv_obj_t *parent) {
    init_styles();
    
    lv_obj_t *container = lv_obj_create(parent);
    lv_obj_set_scrollbar_mode(container, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_layout(container,  LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(container,  LV_FLEX_ALIGN_SPACE_EVENLY,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_SPACE_EVENLY);
    lv_obj_add_style(container,  &container_style,  LV_STATE_DEFAULT);

    max_label = lv_label_create(container);

    lv_obj_t *temperature_scale = lv_obj_create(container);
    lv_obj_set_scrollbar_mode(temperature_scale, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(temperature_scale,  &temperature_scale_style,  LV_STATE_DEFAULT);
    
    lv_obj_t *img = lv_image_create(temperature_scale);
    lv_image_set_src(img, &img_temperature_scale);
    lv_image_set_scale_x(img,  32*256);

    min_label = lv_label_create(container);
   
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


    styles_initialized = true;
}


void temperature_scale_update(temp_t temp) {
    char text[10];

    snprintf(text,  10,  "%0.1f",  temp.max);
    lv_label_set_text(max_label,  text);

    snprintf(text,  10,  "%0.1f",  temp.min);
    lv_label_set_text(min_label,  text);
}