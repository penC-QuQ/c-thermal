#include "histogram_ui.h"
#include "ui_theme.h"
#include "log.h"
#include <string.h>

#define HISTOGRAM_WIDTH  76
#define HISTOGRAM_HEIGHT 26
#define HISTOGRAM_BARS   25

static uint8_t img_histogram_data[HISTOGRAM_WIDTH * HISTOGRAM_HEIGHT] = {0};

static lv_image_dsc_t img_histogram = {
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.flags = 0,
    .header.w = HISTOGRAM_WIDTH,
    .header.h = HISTOGRAM_HEIGHT,
    .header.stride = HISTOGRAM_WIDTH,
    .data_size = HISTOGRAM_WIDTH * HISTOGRAM_HEIGHT,
    .data = img_histogram_data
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
    lv_obj_remove_style_all(container);
    lv_obj_remove_flag(container, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scrollbar_mode(container, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(container, &container_style, LV_STATE_DEFAULT);
    lv_obj_align(container, LV_ALIGN_BOTTOM_LEFT, 6, -6);

    generate_img_histogram_data(NULL);

    img = lv_image_create(container);
    lv_obj_null_on_delete(&img);
    lv_image_set_src(img, &img_histogram);
    lv_obj_add_style(img, &histogram_style, LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor(img, lv_color_hex(0xFFFFFF), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, LV_STATE_DEFAULT);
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
    lv_style_set_width(&container_style, 84);
    lv_style_set_height(&container_style, 34);
    lv_style_set_bg_color(&container_style, lv_color_hex(0x000000));
    lv_style_set_bg_opa(&container_style, 115);
    lv_style_set_border_width(&container_style, 0);
    lv_style_set_radius(&container_style, UI_RADIUS_CHIP);
    lv_style_set_shadow_width(&container_style, 0);
    lv_style_set_pad_all(&container_style, 4);

    lv_style_init(&histogram_style);
    lv_style_set_width(&histogram_style, HISTOGRAM_WIDTH);
    lv_style_set_height(&histogram_style, HISTOGRAM_HEIGHT);
    lv_style_set_pad_all(&histogram_style, 0);

    styles_initialized = true;
}

static void generate_img_histogram_data(histogram_t *histogram) {
    uint32_t bar_counts[HISTOGRAM_BARS] = {0};
    uint32_t max_count = 0;
    uint16_t b, k, y;
    uint16_t bar_height;

    memset(img_histogram_data, 0, sizeof(img_histogram_data));

    if(histogram == NULL) return;

    for(b = 0; b < HISTOGRAM_BARS; b++) {
        uint16_t start = (uint16_t)((b * 128U) / HISTOGRAM_BARS);
        uint16_t end = (uint16_t)(((b + 1U) * 128U) / HISTOGRAM_BARS);
        uint32_t sum = 0;
        for(k = start; k < end; k++) {
            sum += histogram->bins[k];
        }
        bar_counts[b] = sum;
        if(sum > max_count) {
            max_count = sum;
        }
    }

    if(max_count == 0) return;

    for(b = 0; b < HISTOGRAM_BARS; b++) {
        bar_height = (uint16_t)((bar_counts[b] * HISTOGRAM_HEIGHT) / max_count);
        if(bar_height == 0 && bar_counts[b] > 0) bar_height = 1;
        if(bar_height > HISTOGRAM_HEIGHT) bar_height = HISTOGRAM_HEIGHT;

        uint16_t x0 = 1 + b * 3;
        for(y = 0; y < bar_height; y++) {
            uint16_t row = (HISTOGRAM_HEIGHT - 1 - y) * HISTOGRAM_WIDTH;
            img_histogram_data[row + x0] = 170;
            img_histogram_data[row + x0 + 1] = 170;
        }
    }
}

bool histogram_ui_is_active(void) {
    return container != NULL;
}

void histogram_ui_update(histogram_t *histogram) {
    if(container == NULL || img == NULL) return;

    generate_img_histogram_data(histogram);
    lv_image_cache_drop(&img_histogram);
    lv_image_set_src(img, &img_histogram);
    lv_obj_invalidate(img);
}
