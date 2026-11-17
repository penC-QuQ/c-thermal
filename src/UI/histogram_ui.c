#include "histogram_ui.h"
#include "colour.h"
#include "gradient.h"
#include "settings.h"
#include "log.h"

#define HISTOGRAM_WIDTH  128
#define HISTOGRAM_HEIGHT 48

static RGB565_t img_histogram_data[HISTOGRAM_WIDTH * HISTOGRAM_HEIGHT] = {0};

static lv_image_dsc_t img_histogram = {
    .header.cf = LV_COLOR_FORMAT_RGB565,
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.w = HISTOGRAM_WIDTH,
    .header.h = HISTOGRAM_HEIGHT,
    .data_size = HISTOGRAM_WIDTH * HISTOGRAM_HEIGHT * 2,
    .data = (const uint8_t*)img_histogram_data
};

static lv_style_t container_style;
static lv_style_t histogram_style;
static lv_obj_t *container;
static lv_obj_t *img;

static void init_styles();
static void generate_img_histogram_data(histogram_t *histogram);

void histogram_ui_create(lv_obj_t *parent) {
    if(container != NULL) return;
    init_styles();

    container = lv_obj_create(parent);
    lv_obj_null_on_delete(&container);
    lv_obj_set_scrollbar_mode(container, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(container, &container_style, LV_STATE_DEFAULT);

    generate_img_histogram_data(NULL);

    img = lv_image_create(container);
    lv_image_set_src(img, &img_histogram);
    lv_obj_add_style(img, &histogram_style, LV_STATE_DEFAULT);
}

void histogram_ui_destroy(void) {
    if(container != NULL) {
        lv_obj_delete(container);
        container = NULL;
        img = NULL;
    }
}

static void init_styles() {
    static bool styles_initialized = false;

    if(styles_initialized) return;

    lv_style_init(&container_style);
    lv_style_set_width(&container_style, LV_SIZE_CONTENT);
    lv_style_set_height(&container_style, LV_SIZE_CONTENT);
    lv_style_set_pad_all(&container_style, 0);

    lv_style_init(&histogram_style);
    lv_style_set_width(&histogram_style, HISTOGRAM_WIDTH);
    lv_style_set_height(&histogram_style, HISTOGRAM_HEIGHT);
    lv_style_set_pad_all(&histogram_style, 0);

    styles_initialized = true;
}

static void generate_img_histogram_data(histogram_t *histogram) {
    uint16_t max_count = 0;
    uint16_t i, y;
    uint16_t bar_height;
    RGB888_t color;
    RGB565_t pixel;
    gradient_style_t style;
    uint16_t count;

    style = (gradient_style_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);

    for(i = 0; i < HISTOGRAM_WIDTH * HISTOGRAM_HEIGHT; i++) {
        img_histogram_data[i] = (RGB565_t){.r = 6, .g = 13, .b = 6};
    }

    if(histogram == NULL) return;

    for(i = 0; i < 128; i++) {
        if(histogram->bins[i] > max_count) {
            max_count = histogram->bins[i];
        }
    }

    if(max_count == 0) return;

    for(i = 0; i < 128; i++) {
        color = Gradient_Ramp_Pixel(i * (1<<16) /128, style);
        pixel = RGB888_To_RGB565(color);

        count = histogram->bins[i];
        bar_height = (uint16_t)((uint32_t)count * (HISTOGRAM_HEIGHT - 1) / max_count);
        if(bar_height == 0 && count > 0) bar_height = 1;

        for(y = 0; y < bar_height; y++) {
            img_histogram_data[(HISTOGRAM_HEIGHT - 1 - y) * HISTOGRAM_WIDTH + i] = pixel;
        }
    }
}

void histogram_ui_update(histogram_t *histogram) {
    if(container == NULL) return;

    generate_img_histogram_data(histogram);
    lv_image_set_src(img, &img_histogram);
}
