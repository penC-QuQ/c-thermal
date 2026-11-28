#include "carousel.h"
#include "ui_theme.h"
#include "image.h"
#include "i18n.h"
#include "bezier3.h"
#include <stdio.h>
#include <string.h>

#define PHOTO_DOT_COUNT 5
#define PHOTO_W 32
#define PHOTO_H 24

#define SCREEN_W            320
#define SCREEN_H            240
#define ARROW_ICON_SIZE     14

#define PHOTO_SCALE         1536    /* 32x24 放大 6 倍，整数倍缩放保持像素清晰 */
#define CARD_W              202
#define CARD_H              154
#define CARD_PAD            4
#define CARD_Y              44
#define CARD_RADIUS         14

#define CARD_NAV_SHIFT      ((SCREEN_W + CARD_W) / 2)   /* 让卡片完全移出屏幕所需的位移 */
#define CARD_NAV_PARALLAX   24
#define CARD_INTRO_SCALE    1408

#define SIDE_W              120
#define SIDE_H              90
#define SIDE_X              ((SIDE_W + CARD_W) / 2 + 1)
#define SIDE_Y              (CARD_Y + (CARD_H - SIDE_H) / 2)
#define SIDE_BG_OPA         100
#define SIDE_BORDER_OPA     90
#define SIDE_ICON_OPA       170
#define SIDE_INTRO_SHIFT    22

#define TOP_BAR_H           36
#define DIVIDER_X           14
#define DIVIDER_Y           39
#define DATE_Y              203
#define DOTS_Y              227
#define DOT_W               5
#define DOT_ACTIVE_W        14
#define LABEL_REFRESH_SHIFT 4

#define PHOTO_CENTER_INDEX  (11 * PHOTO_W + 16)
#define CHIP_HEIGHT         18
#define CHIP_PAD_HOR        5
#define CHIP_ICON_GAP       3
#define CHIP_EDGE_GAP       3

#define NAV_DURATION_MS     240
#define INTRO_DURATION_MS   300
#define INTRO_DELAY_MS      0
#define META_SLIDE_MS        160
#define META_SLIDE_DELAY_MS  30
#define DOT_DURATION_MS     180
#define HINT_FADE_MS        140
#define BOUNCE_OUT_MS       90
#define BOUNCE_BACK_MS      150
#define BOUNCE_DISTANCE     7

#define CAROUSEL_BEZIER_F(x1, y1, x2, y2) \
    { (int32_t)((x1) * 1024.0f), (int32_t)((y1) * 1024.0f), \
      (int32_t)((x2) * 1024.0f), (int32_t)((y2) * 1024.0f) }

static const struct bezier nav_bezier = CAROUSEL_BEZIER_F(0.22f, 1.00f, 0.36f, 1.00f);
static const struct bezier intro_bezier = CAROUSEL_BEZIER_F(0.18f, 1.10f, 0.32f, 1.00f);
static const struct bezier meta_bezier = CAROUSEL_BEZIER_F(0.00f, 0.00f, 0.20f, 1.00f);

static const uint8_t icon_arrow_left_14_map[ARROW_ICON_SIZE * ARROW_ICON_SIZE] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xa0, 0x40, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xd0, 0xff, 0x50, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xd0, 0xff, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xd0, 0xff, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xd0, 0xff, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x90, 0xff, 0xa0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x90, 0xff, 0xa0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0xd0, 0xff, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xd0, 0xff, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xd0, 0xff, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xd0, 0xff, 0x50, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xa0, 0x40, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const lv_image_dsc_t icon_arrow_left_14 = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = ARROW_ICON_SIZE,
    .header.h = ARROW_ICON_SIZE,
    .header.stride = ARROW_ICON_SIZE,
    .data_size = sizeof(icon_arrow_left_14_map),
    .data = icon_arrow_left_14_map,
};

static uint8_t icon_arrow_right_14_map[ARROW_ICON_SIZE * ARROW_ICON_SIZE];
static const lv_image_dsc_t icon_arrow_right_14 = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = ARROW_ICON_SIZE,
    .header.h = ARROW_ICON_SIZE,
    .header.stride = ARROW_ICON_SIZE,
    .data_size = sizeof(icon_arrow_right_14_map),
    .data = icon_arrow_right_14_map,
};

static const uint8_t icon_temp_up_map[10 * 10] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x90, 0x90, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x30, 0xff, 0xff, 0x30, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xc0, 0xff, 0xff, 0xc0, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x50, 0xff, 0xff, 0xff, 0xff, 0x50, 0x00, 0x00,
    0x00, 0x00, 0xd0, 0xff, 0xff, 0xff, 0xff, 0xd0, 0x00, 0x00,
    0x00, 0x60, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x60, 0x00,
    0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xe0, 0x00,
    0x60, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x60,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const lv_image_dsc_t icon_temp_up = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 10,
    .header.h = 10,
    .header.stride = 10,
    .data_size = sizeof(icon_temp_up_map),
    .data = icon_temp_up_map,
};

static const uint8_t icon_temp_down_map[10 * 10] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x60, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x60,
    0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xe0, 0x00,
    0x00, 0x60, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x60, 0x00,
    0x00, 0x00, 0xd0, 0xff, 0xff, 0xff, 0xff, 0xd0, 0x00, 0x00,
    0x00, 0x00, 0x50, 0xff, 0xff, 0xff, 0xff, 0x50, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xc0, 0xff, 0xff, 0xc0, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x30, 0xff, 0xff, 0x30, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x90, 0x90, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const lv_image_dsc_t icon_temp_down = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 10,
    .header.h = 10,
    .header.stride = 10,
    .data_size = sizeof(icon_temp_down_map),
    .data = icon_temp_down_map,
};

typedef struct {
    lv_obj_t *chip;
    lv_obj_t *label;
} photo_chip_t;

typedef struct {
    lv_obj_t *card;
    lv_obj_t *img;
    lv_obj_t *hud;
    photo_chip_t chip_max;
    photo_chip_t chip_min;
    photo_chip_t chip_center;
    lv_image_dsc_t dsc;
    uint16_t *px;
} photo_card_t;

typedef struct {
    bool valid;
    int16_t tmax;
    int16_t tmin;
    int16_t tcenter;
    int16_t ta_raw;
    int16_t ta_used;
    uint16_t emissivity_x1000;
} photo_thermal_t;

static uint16_t photo_px[2][PHOTO_W * PHOTO_H];
static photo_card_t cards[2] = {
    { .px = photo_px[0] },
    { .px = photo_px[1] },
};

static int16_t thermal_temps[IMAGE_TAIL_POINTS];
static photo_thermal_t current_thermal;

static lv_obj_t *carousel;
static lv_obj_t *num;
static lv_obj_t *date_label;
static lv_obj_t *meta_label;
static lv_obj_t *dots_cont;
static lv_obj_t *dots[PHOTO_DOT_COUNT];
static lv_obj_t *side_left;
static lv_obj_t *side_right;
static lv_obj_t *side_left_icon;
static lv_obj_t *side_right_icon;

static int8_t front_card;
static bool nav_running;
static bool has_images;

static void anim_translate_x_cb(void *var, int32_t v);
static void anim_image_scale_cb(void *var, int32_t v);
static void anim_image_opa_cb(void *var, int32_t v);
static void anim_bg_opa_cb(void *var, int32_t v);
static void anim_border_opa_cb(void *var, int32_t v);
static void anim_translate_y_cb(void *var, int32_t v);
static void anim_width_cb(void *var, int32_t v);
static void anim_obj_opa_cb(void *var, int32_t v);

static void anim_run(void *var, lv_anim_exec_xcb_t exec, int32_t from, int32_t to,
                     uint32_t duration, uint32_t delay, const struct bezier *bz,
                     lv_anim_completed_cb_t completed)
{
    lv_anim_t a;

    lv_anim_delete(var, exec);
    lv_anim_init(&a);
    lv_anim_set_var(&a, var);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_delay(&a, delay);
    if(bz != NULL) {
        anim_path_bezier3_create(&a, bz->x1, bz->y1, bz->x2, bz->y2);
        lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    }
    lv_anim_set_exec_cb(&a, exec);
    if(completed != NULL) lv_anim_set_completed_cb(&a, completed);
    lv_anim_start(&a);
}

static void anim_translate_x_cb(void *var, int32_t v)
{
    lv_obj_set_style_translate_x((lv_obj_t *)var, v, LV_STATE_DEFAULT);
}

static void anim_image_scale_cb(void *var, int32_t v)
{
    lv_image_set_scale((lv_obj_t *)var, (uint32_t)LV_MAX(v, 1));
}

static void anim_image_opa_cb(void *var, int32_t v)
{
    lv_obj_set_style_image_opa((lv_obj_t *)var, (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER),
                               LV_STATE_DEFAULT);
}

static void anim_bg_opa_cb(void *var, int32_t v)
{
    lv_obj_set_style_bg_opa((lv_obj_t *)var, (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER),
                            LV_STATE_DEFAULT);
}

static void anim_border_opa_cb(void *var, int32_t v)
{
    lv_obj_set_style_border_opa((lv_obj_t *)var, (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER),
                                LV_STATE_DEFAULT);
}

static void anim_translate_y_cb(void *var, int32_t v)
{
    lv_obj_set_style_translate_y((lv_obj_t *)var, v, LV_STATE_DEFAULT);
}

static void anim_width_cb(void *var, int32_t v)
{
    lv_obj_set_width((lv_obj_t *)var, v);
}

static void anim_obj_opa_cb(void *var, int32_t v)
{
    lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)LV_CLAMP(LV_OPA_TRANSP, v, LV_OPA_COVER),
                         LV_STATE_DEFAULT);
}

static void label_refresh(lv_obj_t *label, uint32_t delay)
{
    if(label == NULL) return;

    lv_obj_set_style_translate_y(label, LABEL_REFRESH_SHIFT, LV_STATE_DEFAULT);
    anim_run(label, anim_translate_y_cb, LABEL_REFRESH_SHIFT, 0, META_SLIDE_MS, delay, &meta_bezier, NULL);
}

static bool is_digit_str(const char *s, size_t len)
{
    for(size_t i = 0; i < len; i++) {
        if(s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

static void format_photo_caption(const char *image_path, char *buf, size_t buf_size)
{
    if(image_path == NULL || buf_size == 0) {
        if(buf_size > 0) buf[0] = '\0';
        return;
    }

    const char *name = image_path;
    if(name[0] == 'S' && name[1] == ':') name += 2;
    if(name[0] == '/') name += 1;

    if(strncmp(name, "IMG_", 4) == 0 && strlen(name) >= 21 &&
       name[8] == '_' && name[11] == '_' && name[14] == '_' &&
       is_digit_str(name + 4, 4) && is_digit_str(name + 9, 2) &&
       is_digit_str(name + 12, 2) && is_digit_str(name + 15, 4)) {
        snprintf(buf, buf_size, "%.4s.%.2s.%.2s %.2s:%.2s",
                 name + 4, name + 9, name + 12, name + 15, name + 17);
        return;
    }

    snprintf(buf, buf_size, "%s", name);
}

static void build_mirror_icon(void)
{
    for(uint8_t y = 0; y < ARROW_ICON_SIZE; y++) {
        for(uint8_t x = 0; x < ARROW_ICON_SIZE; x++) {
            icon_arrow_right_14_map[y * ARROW_ICON_SIZE + x] =
                icon_arrow_left_14_map[y * ARROW_ICON_SIZE + (ARROW_ICON_SIZE - 1 - x)];
        }
    }
}

static void photo_card_init(photo_card_t *c)
{
    memset(&c->dsc, 0, sizeof(c->dsc));
    c->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    c->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    c->dsc.header.w = PHOTO_W;
    c->dsc.header.h = PHOTO_H;
    c->dsc.header.stride = PHOTO_W * 2;
    c->dsc.data_size = sizeof(photo_px[0]);
    c->dsc.data = (const uint8_t *)c->px;
}

static void format_temp_value(int16_t raw, char *buf, size_t size)
{
    snprintf(buf, size, "%.1f", (double)raw / 100.0);
}

static bool photo_thermal_load(const char *path, photo_thermal_t *out)
{
    image_tail_t tail;
    bool has_value = false;
    int16_t vmin = 0;
    int16_t vmax = 0;
    int16_t center;
    int32_t center_index;
    uint16_t i;

    memset(out, 0, sizeof(*out));
    if(image_load_thermal(path, &tail, thermal_temps) != 0) return false;

    for(i = 0; i < IMAGE_TAIL_POINTS; i++) {
        int16_t v = thermal_temps[i];
        if(v == IMAGE_TAIL_TEMP_INVALID) continue;
        if(!has_value) {
            vmin = v;
            vmax = v;
            has_value = true;
        } else if(v < vmin) {
            vmin = v;
        } else if(v > vmax) {
            vmax = v;
        }
    }
    if(!has_value) return false;

    center_index = ((tail.flags & IMAGE_TAIL_FLAG_XFLIP) != 0U)
                   ? PHOTO_CENTER_INDEX : (PHOTO_CENTER_INDEX - 1);
    center = thermal_temps[center_index];
    if(center == IMAGE_TAIL_TEMP_INVALID) {
        int32_t best = 0x7FFFFFFF;
        center_index = -1;
        for(uint16_t row = 0; row < PHOTO_H; row++) {
            for(uint16_t col = 0; col < PHOTO_W; col++) {
                int32_t dx;
                int32_t dy;
                int32_t dist;
                uint16_t index = (uint16_t)(row * PHOTO_W + col);

                if(thermal_temps[index] == IMAGE_TAIL_TEMP_INVALID) continue;
                dx = (int32_t)col * 2 - (PHOTO_W - 1);
                dy = (int32_t)row * 2 - (PHOTO_H - 1);
                dist = dx * dx + dy * dy;
                if(dist < best) {
                    best = dist;
                    center_index = index;
                }
            }
        }
        if(center_index < 0) return false;
        center = thermal_temps[center_index];
    }

    out->valid = true;
    out->tmax = vmax;
    out->tmin = vmin;
    out->tcenter = center;
    out->ta_raw = tail.ta_raw;
    out->ta_used = tail.ta_used;
    out->emissivity_x1000 = tail.emissivity_x1000;
    return true;
}

static void photo_chip_create(photo_chip_t *c, lv_obj_t *parent, lv_align_t align, int32_t x_ofs,
                              int32_t y_ofs, const lv_image_dsc_t *icon, lv_color_t color)
{
    c->chip = lv_obj_create(parent);
    lv_obj_null_on_delete(&c->chip);
    lv_obj_remove_style_all(c->chip);
    lv_obj_remove_flag(c->chip, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(c->chip, LV_SIZE_CONTENT, CHIP_HEIGHT);
    lv_obj_set_layout(c->chip, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(c->chip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c->chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(c->chip, CHIP_PAD_HOR, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(c->chip, CHIP_ICON_GAP, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(c->chip, lv_color_hex(0x000000), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(c->chip, 150, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(c->chip, UI_RADIUS_CHIP, LV_STATE_DEFAULT);
    lv_obj_align(c->chip, align, x_ofs, y_ofs);

    if(icon != NULL) {
        lv_obj_t *img = lv_image_create(c->chip);
        lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
        lv_image_set_src(img, icon);
        lv_obj_set_style_image_recolor(img, color, LV_STATE_DEFAULT);
        lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, LV_STATE_DEFAULT);
    } else {
        lv_obj_t *ring = lv_obj_create(c->chip);
        lv_obj_remove_style_all(ring);
        lv_obj_remove_flag(ring, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(ring, 7, 7);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(ring, 1, LV_STATE_DEFAULT);
        lv_obj_set_style_border_color(ring, color, LV_STATE_DEFAULT);
        lv_obj_set_style_border_opa(ring, LV_OPA_COVER, LV_STATE_DEFAULT);
    }

    c->label = lv_label_create(c->chip);
    lv_obj_null_on_delete(&c->label);
    lv_obj_set_style_text_font(c->label, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(c->label, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    lv_label_set_text(c->label, "0.0");
}

static void photo_hud_create(photo_card_t *c)
{
    c->hud = lv_obj_create(c->card);
    lv_obj_null_on_delete(&c->hud);
    lv_obj_remove_style_all(c->hud);
    lv_obj_remove_flag(c->hud, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(c->hud, LV_PCT(100), LV_PCT(100));
    lv_obj_align(c->hud, LV_ALIGN_CENTER, 0, 0);

    photo_chip_create(&c->chip_max, c->hud, LV_ALIGN_TOP_LEFT,
                      CHIP_EDGE_GAP, CHIP_EDGE_GAP, &icon_temp_up, lv_color_hex(UI_COLOR_HOT));
    photo_chip_create(&c->chip_min, c->hud, LV_ALIGN_BOTTOM_LEFT,
                      CHIP_EDGE_GAP, -CHIP_EDGE_GAP, &icon_temp_down, lv_color_hex(UI_COLOR_COLD));
    photo_chip_create(&c->chip_center, c->hud, LV_ALIGN_TOP_RIGHT,
                      -CHIP_EDGE_GAP, CHIP_EDGE_GAP, NULL, lv_color_hex(UI_COLOR_TEXT));

    lv_obj_add_flag(c->hud, LV_OBJ_FLAG_HIDDEN);
}

static void photo_hud_apply(photo_card_t *c, const photo_thermal_t *t)
{
    char text[12];

    if(c->hud == NULL) return;

    if(t == NULL || !t->valid) {
        lv_obj_add_flag(c->hud, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    format_temp_value(t->tmax, text, sizeof(text));
    lv_label_set_text(c->chip_max.label, text);
    format_temp_value(t->tmin, text, sizeof(text));
    lv_label_set_text(c->chip_min.label, text);
    format_temp_value(t->tcenter, text, sizeof(text));
    lv_label_set_text(c->chip_center.label, text);
    lv_obj_remove_flag(c->hud, LV_OBJ_FLAG_HIDDEN);
}

static void photo_card_create(photo_card_t *c, lv_obj_t *parent)
{
    c->card = lv_obj_create(parent);
    lv_obj_null_on_delete(&c->card);
    lv_obj_remove_style_all(c->card);
    lv_obj_remove_flag(c->card, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(c->card, CARD_W, CARD_H);
    lv_obj_align(c->card, LV_ALIGN_TOP_MID, 0, CARD_Y);
    lv_obj_set_style_radius(c->card, CARD_RADIUS, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(c->card, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(c->card, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(c->card, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(c->card, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(c->card, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(c->card, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(c->card, CARD_PAD, LV_STATE_DEFAULT);

    c->img = lv_image_create(c->card);
    lv_obj_null_on_delete(&c->img);
    lv_obj_remove_flag(c->img, LV_OBJ_FLAG_CLICKABLE);
    lv_image_set_src(c->img, &c->dsc);
    lv_image_set_scale(c->img, PHOTO_SCALE);
    lv_image_set_antialias(c->img, false);
    lv_obj_align(c->img, LV_ALIGN_CENTER, 0, 0);

    photo_hud_create(c);
}

static bool photo_card_load(photo_card_t *c, const char *path)
{
    bool loaded = image_load_rgb565(path, c->px, PHOTO_W, PHOTO_H) == 0;

    memset(&current_thermal, 0, sizeof(current_thermal));
    if(!loaded) {
        lv_obj_add_flag(c->img, LV_OBJ_FLAG_HIDDEN);
        photo_hud_apply(c, NULL);
        return false;
    }

    lv_obj_remove_flag(c->img, LV_OBJ_FLAG_HIDDEN);
    photo_thermal_load(path, &current_thermal);
    photo_hud_apply(c, &current_thermal);
    lv_obj_invalidate(c->card);
    return true;
}

static void photo_card_reset_visual(photo_card_t *c)
{
    lv_anim_delete(c->card, NULL);
    lv_anim_delete(c->img, NULL);
    if(c->hud != NULL) {
        lv_anim_delete(c->hud, NULL);
        lv_obj_set_style_opa(c->hud, LV_OPA_COVER, LV_STATE_DEFAULT);
    }
    lv_obj_set_style_translate_x(c->card, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(c->card, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(c->card, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_image_opa(c->img, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_image_set_scale(c->img, PHOTO_SCALE);
}

static void nav_settle(void)
{
    photo_card_t *in;
    photo_card_t *out;

    if(!nav_running) return;

    in = &cards[front_card ^ 1];
    out = &cards[front_card];

    photo_card_reset_visual(in);
    photo_card_reset_visual(out);
    lv_obj_remove_flag(in->card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(out->card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(in->card);

    front_card ^= 1;
    nav_running = false;
}

static void nav_complete_cb(lv_anim_t *a)
{
    (void)a;
    nav_settle();
}

static void nav_begin(const char *path, int8_t dir)
{
    photo_card_t *in = &cards[front_card ^ 1];
    photo_card_t *out = &cards[front_card];

    photo_card_load(in, path);
    photo_card_reset_visual(in);
    photo_card_reset_visual(out);

    lv_obj_remove_flag(in->card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_translate_x(in->card, dir * CARD_NAV_SHIFT, LV_STATE_DEFAULT);
    lv_obj_move_foreground(in->card);

    lv_obj_set_style_translate_x(out->card, 0, LV_STATE_DEFAULT);

    nav_running = true;

    anim_run(in->card, anim_translate_x_cb, dir * CARD_NAV_SHIFT, 0,
             NAV_DURATION_MS, 0, &nav_bezier, nav_complete_cb);
    anim_run(out->card, anim_translate_x_cb, 0, -dir * CARD_NAV_PARALLAX,
             NAV_DURATION_MS, 0, &nav_bezier, NULL);
}

// 把进行中的切图直接落到终态，供快速连滚和页面收尾复用
static void nav_finish(void)
{
    nav_settle();
}

static void nav_bounce(int8_t dir)
{
    photo_card_t *c = &cards[front_card];
    lv_anim_t a;

    lv_anim_delete(c->card, anim_translate_x_cb);
    lv_obj_set_style_translate_x(c->card, 0, LV_STATE_DEFAULT);

    lv_anim_init(&a);
    lv_anim_set_var(&a, c->card);
    lv_anim_set_values(&a, 0, dir * BOUNCE_DISTANCE);
    lv_anim_set_duration(&a, BOUNCE_OUT_MS);
    lv_anim_set_playback_duration(&a, BOUNCE_BACK_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, anim_translate_x_cb);
    lv_anim_start(&a);
}

static void update_dots(bool animate)
{
    uint16_t total = image_get_total();
    uint16_t cur = image_get_current();

    if(dots_cont == NULL) return;

    if(total == 0) {
        lv_obj_add_flag(dots_cont, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(dots_cont, LV_OBJ_FLAG_HIDDEN);

    uint16_t active = (cur > 0) ? (uint16_t)((cur - 1) % PHOTO_DOT_COUNT) : 0;
    uint16_t base = (cur > 0) ? (uint16_t)(((cur - 1) / PHOTO_DOT_COUNT) * PHOTO_DOT_COUNT) : 0;
    uint16_t visible = (total > base) ? (uint16_t)(total - base) : 0;
    if(visible > PHOTO_DOT_COUNT) visible = PHOTO_DOT_COUNT;

    for(uint8_t i = 0; i < PHOTO_DOT_COUNT; i++) {
        lv_obj_t *dot = dots[i];
        int32_t target_width;
        bool is_active;

        if(dot == NULL) continue;

        if(i >= visible) {
            lv_anim_delete(dot, anim_width_cb);
            lv_obj_set_width(dot, DOT_W);
            lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        lv_obj_remove_flag(dot, LV_OBJ_FLAG_HIDDEN);
        is_active = (i == active);
        target_width = is_active ? DOT_ACTIVE_W : DOT_W;
        lv_obj_set_style_bg_color(dot,
                                  lv_color_hex(is_active ? UI_COLOR_ACCENT : UI_COLOR_TEXT_3),
                                  LV_STATE_DEFAULT);

        if(!animate) {
            lv_anim_delete(dot, anim_width_cb);
            lv_obj_set_width(dot, target_width);
        } else if(lv_obj_get_width(dot) != target_width) {
            anim_run(dot, anim_width_cb, lv_obj_get_width(dot), target_width,
                     DOT_DURATION_MS, 0, &meta_bezier, NULL);
        }
    }
}

// 侧卡只在对应方向还有照片时出现，避免"有卡片却翻不过去"的误导
static void update_side_card(lv_obj_t *box, lv_obj_t *icon, bool show, bool animate)
{
    lv_opa_t bg_opa = show ? SIDE_BG_OPA : LV_OPA_TRANSP;
    lv_opa_t border_opa = show ? SIDE_BORDER_OPA : LV_OPA_TRANSP;
    lv_opa_t icon_opa = show ? SIDE_ICON_OPA : LV_OPA_TRANSP;

    if(box == NULL || icon == NULL) return;

    if(!animate) {
        lv_anim_delete(box, anim_bg_opa_cb);
        lv_anim_delete(box, anim_border_opa_cb);
        lv_anim_delete(icon, anim_image_opa_cb);
        lv_obj_set_style_bg_opa(box, bg_opa, LV_STATE_DEFAULT);
        lv_obj_set_style_border_opa(box, border_opa, LV_STATE_DEFAULT);
        lv_obj_set_style_image_opa(icon, icon_opa, LV_STATE_DEFAULT);
        return;
    }

    anim_run(box, anim_bg_opa_cb, lv_obj_get_style_bg_opa(box, LV_STATE_DEFAULT),
             bg_opa, HINT_FADE_MS, 0, &meta_bezier, NULL);
    anim_run(box, anim_border_opa_cb, lv_obj_get_style_border_opa(box, LV_STATE_DEFAULT),
             border_opa, HINT_FADE_MS, 0, &meta_bezier, NULL);
    anim_run(icon, anim_image_opa_cb, lv_obj_get_style_image_opa(icon, LV_STATE_DEFAULT),
             icon_opa, HINT_FADE_MS, 0, &meta_bezier, NULL);
}

static void update_side_hints(bool animate)
{
    uint16_t total = image_get_total();
    uint16_t cur = image_get_current();

    update_side_card(side_left, side_left_icon, total > 1 && cur > 1, animate);
    update_side_card(side_right, side_right_icon, total > 1 && cur < total, animate);
}

static void update_carousel_meta(const char *image_path, bool animate)
{
    uint16_t total = image_get_total();
    uint16_t cur = image_get_current();
    bool thermal_meta = false;

    if(num != NULL) {
        if(total == 0) {
            lv_label_set_text(num, "0/0");
        } else {
            lv_label_set_text_fmt(num, "%u/%u", (unsigned)cur, (unsigned)total);
        }
    }

    if(date_label != NULL) {
        if(total == 0 || image_path == NULL) {
            lv_obj_add_flag(date_label, LV_OBJ_FLAG_HIDDEN);
        } else {
            char caption[48];
            format_photo_caption(image_path, caption, sizeof(caption));
            lv_label_set_text(date_label, caption);
            lv_obj_remove_flag(date_label, LV_OBJ_FLAG_HIDDEN);
            if(animate) label_refresh(date_label, META_SLIDE_DELAY_MS);
        }
    }

    if(meta_label != NULL) {
        char meta[40] = {0};

        if(total > 0 && image_path != NULL && current_thermal.valid) {
            int16_t ta = current_thermal.ta_used;
            bool has_ta;
            bool has_e = current_thermal.emissivity_x1000 > 0U;

            if(ta == IMAGE_TAIL_TEMP_INVALID) ta = current_thermal.ta_raw;
            has_ta = ta != IMAGE_TAIL_TEMP_INVALID;

            if(has_ta && has_e) {
                snprintf(meta, sizeof(meta), "Ta %.1f°C  E%.2f",
                         (double)ta / 100.0, (double)current_thermal.emissivity_x1000 / 1000.0);
                thermal_meta = true;
            } else if(has_ta) {
                snprintf(meta, sizeof(meta), "Ta %.1f°C", (double)ta / 100.0);
                thermal_meta = true;
            } else if(has_e) {
                snprintf(meta, sizeof(meta), "E%.2f", (double)current_thermal.emissivity_x1000 / 1000.0);
                thermal_meta = true;
            }
        }

        if(thermal_meta) {
            lv_label_set_text(meta_label, meta);
            lv_obj_remove_flag(meta_label, LV_OBJ_FLAG_HIDDEN);
            if(animate) label_refresh(meta_label, META_SLIDE_DELAY_MS + 20);
        } else {
            lv_obj_add_flag(meta_label, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if(date_label != NULL && total > 0 && image_path != NULL) {
        lv_obj_align(date_label, thermal_meta ? LV_ALIGN_TOP_LEFT : LV_ALIGN_TOP_MID,
                     thermal_meta ? 14 : 0, DATE_Y);
    }

    update_dots(animate);
    update_side_hints(animate);
}

static void intro_start(void)
{
    photo_card_t *c = &cards[front_card];

    lv_anim_delete(c->card, NULL);
    lv_anim_delete(c->img, NULL);
    lv_obj_set_style_bg_opa(c->card, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(c->card, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_style_image_opa(c->img, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_image_set_scale(c->img, CARD_INTRO_SCALE);

    anim_run(c->card, anim_bg_opa_cb, LV_OPA_TRANSP, LV_OPA_COVER,
             INTRO_DURATION_MS, INTRO_DELAY_MS, &intro_bezier, NULL);
    anim_run(c->card, anim_border_opa_cb, LV_OPA_TRANSP, LV_OPA_COVER,
             INTRO_DURATION_MS, INTRO_DELAY_MS, &intro_bezier, NULL);
    anim_run(c->img, anim_image_opa_cb, LV_OPA_TRANSP, LV_OPA_COVER,
             INTRO_DURATION_MS, INTRO_DELAY_MS, &intro_bezier, NULL);
    anim_run(c->img, anim_image_scale_cb, CARD_INTRO_SCALE, PHOTO_SCALE,
             INTRO_DURATION_MS, INTRO_DELAY_MS, &intro_bezier, NULL);

    if(c->hud != NULL) {
        lv_anim_delete(c->hud, NULL);
        lv_obj_set_style_opa(c->hud, LV_OPA_TRANSP, LV_STATE_DEFAULT);
        anim_run(c->hud, anim_obj_opa_cb, LV_OPA_TRANSP, LV_OPA_COVER,
                 INTRO_DURATION_MS, INTRO_DELAY_MS, &intro_bezier, NULL);
    }

    if(image_get_total() > 1 && side_left != NULL && side_right != NULL) {
        lv_obj_set_style_translate_x(side_left, -SIDE_INTRO_SHIFT, LV_STATE_DEFAULT);
        lv_obj_set_style_translate_x(side_right, SIDE_INTRO_SHIFT, LV_STATE_DEFAULT);
        anim_run(side_left, anim_translate_x_cb, -SIDE_INTRO_SHIFT, 0,
                 INTRO_DURATION_MS, INTRO_DELAY_MS + 30, &intro_bezier, NULL);
        anim_run(side_right, anim_translate_x_cb, SIDE_INTRO_SHIFT, 0,
                 INTRO_DURATION_MS, INTRO_DELAY_MS + 30, &intro_bezier, NULL);
    }
}

static void carousel_key_event_cb(lv_event_t *e)
{
    lv_key_t key;

    if(lv_event_get_code(e) != LV_EVENT_KEY) return;

    key = (lv_key_t)lv_event_get_key(e);
    if(key == LV_KEY_LEFT) {
        carousel_last();
    } else if(key == LV_KEY_RIGHT) {
        carousel_next();
    }
}

static void nav_go(int8_t dir)
{
    const char *image_path;

    if(!has_images) return;
    nav_finish();

    image_path = (dir > 0) ? image_get_next() : image_get_last();
    if(image_path == NULL) {
        nav_bounce(dir);
        return;
    }

    nav_begin(image_path, dir);
    update_carousel_meta(image_path, true);
}

static lv_obj_t *create_side_card(lv_obj_t *parent, const lv_image_dsc_t *icon, int32_t x_ofs,
                                  lv_align_t icon_align, int32_t icon_ofs, lv_obj_t **icon_out)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(box, SIDE_W, SIDE_H);
    lv_obj_align(box, LV_ALIGN_TOP_MID, x_ofs, SIDE_Y);
    lv_obj_set_style_radius(box, CARD_RADIUS, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(box, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(box, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(box, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(box, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(box, 0, LV_STATE_DEFAULT);

    *icon_out = lv_image_create(box);
    lv_obj_remove_flag(*icon_out, LV_OBJ_FLAG_CLICKABLE);
    lv_image_set_src(*icon_out, icon);
    lv_obj_set_style_image_recolor(*icon_out, lv_color_hex(UI_COLOR_TEXT_3), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(*icon_out, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_image_opa(*icon_out, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_align(*icon_out, icon_align, icon_ofs, 0);

    return box;
}

static void create_top_bar(lv_obj_t *parent)
{
    lv_obj_t *top_bar = lv_obj_create(parent);
    lv_obj_remove_style_all(top_bar);
    lv_obj_remove_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(top_bar, SCREEN_W, TOP_BAR_H);
    lv_obj_set_pos(top_bar, 0, 0);
    lv_obj_set_layout(top_bar, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(top_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(top_bar, 14, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(top_bar, 8, LV_STATE_DEFAULT);

    lv_obj_t *back_ico = lv_image_create(top_bar);
    lv_obj_remove_flag(back_ico, LV_OBJ_FLAG_CLICKABLE);
    lv_image_set_src(back_ico, &icon_arrow_left_14);
    lv_obj_set_style_image_recolor(back_ico, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(back_ico, LV_OPA_COVER, LV_STATE_DEFAULT);

    lv_obj_t *title = lv_label_create(top_bar);
    lv_label_set_text(title, i18n_get(I18N_STR_MENU_PHOTOS));
    lv_obj_set_style_text_color(title, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    lv_obj_set_flex_grow(title, 1);

    num = lv_label_create(top_bar);
    lv_obj_null_on_delete(&num);
    lv_label_set_text(num, "0/0");
    lv_obj_set_style_text_font(num, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(num, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(num, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(num, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(num, 9, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_hor(num, 8, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_ver(num, 2, LV_STATE_DEFAULT);

    lv_obj_t *divider = lv_obj_create(parent);
    lv_obj_remove_style_all(divider);
    lv_obj_remove_flag(divider, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(divider, SCREEN_W - DIVIDER_X * 2, 1);
    lv_obj_set_pos(divider, DIVIDER_X, DIVIDER_Y);
    lv_obj_set_style_radius(divider, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(divider, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(divider, 150, LV_STATE_DEFAULT);
}

static void create_empty_card(lv_obj_t *parent)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(card, CARD_W, CARD_H);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, CARD_Y);
    lv_obj_set_style_radius(card, CARD_RADIUS, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(card, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(card, 32, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(card, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(card, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(card, 80, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(card, 0, LV_STATE_DEFAULT);

    lv_obj_t *label = lv_label_create(card);
    lv_label_set_text(label, i18n_get(I18N_STR_NO_PHOTOS));
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
}

static void create_dots(lv_obj_t *parent)
{
    dots_cont = lv_obj_create(parent);
    lv_obj_null_on_delete(&dots_cont);
    lv_obj_remove_style_all(dots_cont);
    lv_obj_remove_flag(dots_cont, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(dots_cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_layout(dots_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(dots_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dots_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(dots_cont, 5, LV_STATE_DEFAULT);
    lv_obj_align(dots_cont, LV_ALIGN_TOP_MID, 0, DOTS_Y);

    for(uint8_t i = 0; i < PHOTO_DOT_COUNT; i++) {
        dots[i] = lv_obj_create(dots_cont);
        lv_obj_null_on_delete(&dots[i]);
        lv_obj_remove_style_all(dots[i]);
        lv_obj_remove_flag(dots[i], LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(dots[i], DOT_W, DOT_W);
        lv_obj_set_style_radius(dots[i], 3, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(dots[i], LV_OPA_COVER, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(dots[i], lv_color_hex(UI_COLOR_TEXT_3), LV_STATE_DEFAULT);
    }
}

lv_obj_t *carousel_creat(lv_obj_t *parent)
{
    char *image_path;

    image_init();

    front_card = 0;
    nav_running = false;
    has_images = false;
    memset(&current_thermal, 0, sizeof(current_thermal));
    num = NULL;
    date_label = NULL;
    meta_label = NULL;
    dots_cont = NULL;
    side_left = NULL;
    side_right = NULL;
    side_left_icon = NULL;
    side_right_icon = NULL;
    for(uint8_t i = 0; i < PHOTO_DOT_COUNT; i++) dots[i] = NULL;

    build_mirror_icon();

    carousel = lv_obj_create(parent);
    lv_obj_null_on_delete(&carousel);
    lv_obj_remove_style_all(carousel);
    lv_obj_remove_flag(carousel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(carousel, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_size(carousel, SCREEN_W, SCREEN_H);
    lv_obj_set_style_bg_opa(carousel, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(carousel, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(carousel, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(carousel, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(carousel, 0, LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY);
    lv_obj_align(carousel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_event_cb(carousel, carousel_key_event_cb, LV_EVENT_KEY, NULL);

    create_top_bar(carousel);

    side_left = create_side_card(carousel, &icon_arrow_left_14, -SIDE_X,
                                 LV_ALIGN_RIGHT_MID, -14, &side_left_icon);
    lv_obj_null_on_delete(&side_left);
    lv_obj_null_on_delete(&side_left_icon);
    side_right = create_side_card(carousel, &icon_arrow_right_14, SIDE_X,
                                  LV_ALIGN_LEFT_MID, 14, &side_right_icon);
    lv_obj_null_on_delete(&side_right);
    lv_obj_null_on_delete(&side_right_icon);

    photo_card_init(&cards[0]);
    photo_card_init(&cards[1]);
    photo_card_create(&cards[0], carousel);
    photo_card_create(&cards[1], carousel);
    lv_obj_add_flag(cards[1].card, LV_OBJ_FLAG_HIDDEN);

    date_label = lv_label_create(carousel);
    lv_obj_null_on_delete(&date_label);
    lv_obj_set_style_text_color(date_label, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(date_label, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_align(date_label, LV_ALIGN_TOP_MID, 0, DATE_Y);

    meta_label = lv_label_create(carousel);
    lv_obj_null_on_delete(&meta_label);
    lv_obj_set_style_text_color(meta_label, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);
    lv_obj_align(meta_label, LV_ALIGN_TOP_RIGHT, -14, DATE_Y);
    lv_obj_add_flag(meta_label, LV_OBJ_FLAG_HIDDEN);

    create_dots(carousel);

    image_path = image_get_next();
    if(image_path == NULL) {
        lv_obj_add_flag(cards[0].card, LV_OBJ_FLAG_HIDDEN);
        create_empty_card(carousel);
        update_carousel_meta(NULL, false);
        return carousel;
    }

    has_images = true;
    photo_card_load(&cards[0], image_path);
    update_carousel_meta(image_path, false);
    intro_start();

    return carousel;
}

void carousel_next(void)
{
    nav_go(1);
}

void carousel_last(void)
{
    nav_go(-1);
}
