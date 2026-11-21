#include "carousel.h"
#include "ui_theme.h"
#include "image.h"
#include "string.h"
#include "photo_page.h"
#include "i18n.h"
#include <stdio.h>

#define PHOTO_DOT_COUNT 5
#define PHOTO_W 32
#define PHOTO_H 24

static const uint8_t icon_arrow_left_14_map[14 * 14] = {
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
    .header.w = 14,
    .header.h = 14,
    .header.stride = 14,
    .data_size = sizeof(icon_arrow_left_14_map),
    .data = icon_arrow_left_14_map,
};

static uint16_t photo_px[PHOTO_W * PHOTO_H];
static lv_image_dsc_t photo_dsc = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_RGB565,
    .header.w = PHOTO_W,
    .header.h = PHOTO_H,
    .header.stride = PHOTO_W * 2,
    .data_size = sizeof(photo_px),
    .data = (const uint8_t *)photo_px,
};

static lv_obj_t *carousel;
static lv_obj_t *img_container;
static lv_obj_t *photo_obj;
static lv_obj_t *num;
static lv_obj_t *date_label;
static lv_obj_t *side_left;
static lv_obj_t *side_right;
static lv_obj_t *dots_cont;
static lv_obj_t *dots[PHOTO_DOT_COUNT];

static void carousel_key_event_cb(lv_event_t * e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_key_t key =  lv_event_get_key(e);

    if(code != LV_EVENT_KEY) {
        log_warning("未定义事件[%d]\r\n",  code);
        return;
    }

    if(key == LV_KEY_ENTER) {

    } else if(key == LV_KEY_LEFT) {
        carousel_last();
    } else if(key == LV_KEY_RIGHT) {
        carousel_next();
    }
}

static bool is_digit_str(const char *s, size_t len) {
    for(size_t i = 0; i < len; i++) {
        if(s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

static void format_photo_caption(const char *image_path, char *buf, size_t buf_size) {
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

static lv_obj_t* create_side_box(int32_t x_ofs) {
    lv_obj_t *box = lv_obj_create(carousel);
    lv_obj_remove_style_all(box);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(box, 120, 90);
    lv_obj_align(box, LV_ALIGN_TOP_MID, x_ofs, 59);
    lv_obj_set_style_radius(box, 8, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(box, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(box, 90, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(box, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(box, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(box, 90, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(box, 0, LV_STATE_DEFAULT);
    return box;
}

static void update_carousel_meta(const char *image_path) {
    uint16_t total = image_get_total();
    uint16_t cur = image_get_current();

    if(num != NULL) {
        if(total == 0) {
            lv_label_set_text(num, "0/0");
        } else {
            lv_label_set_text_fmt(num, "%d/%d", cur, total);
        }
    }

    if(side_left != NULL && side_right != NULL) {
        if(total > 1) {
            lv_obj_remove_flag(side_left, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(side_right, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(side_left, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(side_right, LV_OBJ_FLAG_HIDDEN);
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
        }
    }

    if(dots_cont != NULL) {
        if(total == 0) {
            lv_obj_add_flag(dots_cont, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(dots_cont, LV_OBJ_FLAG_HIDDEN);
            uint16_t active = (cur > 0) ? ((cur - 1) % PHOTO_DOT_COUNT) : 0;
            /* 点按每屏 PHOTO_DOT_COUNT 张滑动，末屏不足一屏时按实际张数收起多余点 */
            uint16_t base = (cur > 0) ? (((cur - 1) / PHOTO_DOT_COUNT) * PHOTO_DOT_COUNT) : 0;
            uint16_t visible = (total > base) ? (total - base) : 0;
            if(visible > PHOTO_DOT_COUNT) visible = PHOTO_DOT_COUNT;
            for(uint8_t i = 0; i < PHOTO_DOT_COUNT; i++) {
                if(dots[i] == NULL) continue;
                if(i >= visible) {
                    lv_obj_add_flag(dots[i], LV_OBJ_FLAG_HIDDEN);
                    continue;
                }
                lv_obj_remove_flag(dots[i], LV_OBJ_FLAG_HIDDEN);
                if(i == active) {
                    lv_obj_set_width(dots[i], 14);
                    lv_obj_set_style_bg_color(dots[i], lv_color_hex(UI_COLOR_ACCENT), LV_STATE_DEFAULT);
                } else {
                    lv_obj_set_width(dots[i], 5);
                    lv_obj_set_style_bg_color(dots[i], lv_color_hex(UI_COLOR_TEXT_3), LV_STATE_DEFAULT);
                }
            }
        }
    }
}

static lv_obj_t* create_img_card(void) {
    img_container = lv_obj_create(carousel);
    lv_obj_null_on_delete(&img_container);
    lv_obj_remove_style_all(img_container);
    lv_obj_remove_flag(img_container, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(img_container, 160, 120);
    lv_obj_set_scrollbar_mode(img_container, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_bg_color(img_container, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(img_container, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(img_container, lv_color_hex(UI_COLOR_DIVIDER), LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(img_container, 1, LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(img_container, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_border_post(img_container, true, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(img_container, 10, LV_STATE_DEFAULT);
    lv_obj_set_style_clip_corner(img_container, false, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(img_container, 0, LV_STATE_DEFAULT);
    lv_obj_align(img_container, LV_ALIGN_TOP_MID, 0, 44);

    photo_obj = lv_obj_create(img_container);
    lv_obj_null_on_delete(&photo_obj);
    lv_obj_remove_style_all(photo_obj);
    lv_obj_remove_flag(photo_obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(photo_obj, PHOTO_W, PHOTO_H);
    lv_obj_align(photo_obj, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_scrollbar_mode(photo_obj, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_bg_color(photo_obj, lv_color_hex(UI_COLOR_SURFACE_2), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(photo_obj, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_image_src(photo_obj, &photo_dsc, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(photo_obj, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(photo_obj, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_radius(photo_obj, 2, LV_STATE_DEFAULT);
    lv_obj_update_layout(photo_obj);
    lv_obj_set_style_transform_pivot_x(photo_obj, 16, LV_STATE_DEFAULT);
    lv_obj_set_style_transform_pivot_y(photo_obj, 12, LV_STATE_DEFAULT);
    lv_obj_set_style_transform_scale(photo_obj, 1216, LV_STATE_DEFAULT);

    return img_container;
}

static void show_photo(const char *image_path) {
    if(photo_obj == NULL) return;
    if(image_path != NULL && image_load_rgb565(image_path, photo_px, PHOTO_W, PHOTO_H) == 0) {
        lv_obj_remove_flag(photo_obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(photo_obj, LV_OBJ_FLAG_HIDDEN);
    }
    // photo_obj 带 4.75 倍缩放，自身失效区只有 32x24，必须失效整个容器才能覆盖放大后的显示范围
    lv_obj_invalidate(img_container);
}

lv_obj_t * carousel_creat(lv_obj_t* parent) {
    char *image_path;

    image_init();

    carousel = lv_obj_create(parent);
    lv_obj_null_on_delete(&carousel);
    lv_obj_remove_style_all(carousel);
    lv_obj_remove_flag(carousel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(carousel, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_size(carousel, 320, 240);
    lv_obj_set_style_bg_opa(carousel, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(carousel, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(carousel, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(carousel, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_outline_width(carousel, 0, LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY);
    lv_obj_align(carousel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_event_cb(carousel, carousel_key_event_cb, LV_EVENT_KEY, NULL);

    lv_obj_t *top_bar = lv_obj_create(carousel);
    lv_obj_remove_style_all(top_bar);
    lv_obj_remove_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(top_bar, 320, 32);
    lv_obj_set_pos(top_bar, 0, 0);
    lv_obj_set_layout(top_bar, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(top_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(top_bar, 14, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(top_bar, 6, LV_STATE_DEFAULT);

    lv_obj_t *back_ico = lv_image_create(top_bar);
    lv_image_set_src(back_ico, &icon_arrow_left_14);
    lv_obj_set_style_image_recolor(back_ico, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    lv_obj_set_style_image_recolor_opa(back_ico, LV_OPA_COVER, LV_STATE_DEFAULT);

    lv_obj_t *title = lv_label_create(top_bar);
    lv_label_set_text(title, i18n_get(I18N_STR_MENU_PHOTOS));
    lv_obj_set_style_text_color(title, lv_color_hex(UI_COLOR_TEXT), LV_STATE_DEFAULT);
    lv_obj_set_flex_grow(title, 1);

    num = lv_label_create(top_bar);
    lv_obj_null_on_delete(&num);
    lv_obj_set_style_text_color(num, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(num, &ui_font_mono_14, LV_STATE_DEFAULT);

    side_left = create_side_box(-162);
    lv_obj_null_on_delete(&side_left);
    side_right = create_side_box(162);
    lv_obj_null_on_delete(&side_right);

    date_label = lv_label_create(carousel);
    lv_obj_null_on_delete(&date_label);
    lv_obj_set_style_text_color(date_label, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(date_label, &ui_font_mono_14, LV_STATE_DEFAULT);
    lv_obj_align(date_label, LV_ALIGN_TOP_MID, 0, 174);

    dots_cont = lv_obj_create(carousel);
    lv_obj_null_on_delete(&dots_cont);
    lv_obj_remove_style_all(dots_cont);
    lv_obj_remove_flag(dots_cont, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(dots_cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_layout(dots_cont, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(dots_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dots_cont, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(dots_cont, 5, LV_STATE_DEFAULT);
    lv_obj_align(dots_cont, LV_ALIGN_TOP_MID, 0, 204);

    for(uint8_t i = 0; i < PHOTO_DOT_COUNT; i++) {
        dots[i] = lv_obj_create(dots_cont);
        lv_obj_null_on_delete(&dots[i]);
        lv_obj_remove_style_all(dots[i]);
        lv_obj_remove_flag(dots[i], LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(dots[i], 5, 5);
        lv_obj_set_style_radius(dots[i], 3, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(dots[i], LV_OPA_COVER, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(dots[i], lv_color_hex(UI_COLOR_TEXT_3), LV_STATE_DEFAULT);
    }

    image_path = image_get_next();
    if(image_path == NULL) {
        lv_obj_t *empty_label = lv_label_create(carousel);
        lv_obj_set_style_text_color(empty_label, lv_color_hex(UI_COLOR_TEXT_2), LV_STATE_DEFAULT);
        lv_label_set_text(empty_label, i18n_get(I18N_STR_NO_PHOTOS));
        lv_obj_align(empty_label, LV_ALIGN_CENTER, 0, 0);
        update_carousel_meta(NULL);
        return carousel;
    }

    img_container = create_img_card();
    show_photo(image_path);
    update_carousel_meta(image_path);
    
    return carousel;
}

void carousel_next() {
    char *image_path;

    if(photo_obj == NULL) return;

    image_path = image_get_next();
    if(image_path == NULL) return;

    show_photo(image_path);
    update_carousel_meta(image_path);
}

void carousel_last() {
    char *image_path;
    
    if(photo_obj == NULL) return;

    image_path = image_get_last();
    if(image_path == NULL) return;

    show_photo(image_path);
    update_carousel_meta(image_path);
}