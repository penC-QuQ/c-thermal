#include "carousel.h"
#include "image.h"
#include "string.h"
#include "photo_page.h"
#include "i18n.h"

static lv_obj_t *carousel;
static lv_obj_t *img;
static lv_obj_t *num;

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

static void img_delete_event_cb(lv_event_t * e) {
    lv_obj_t * obj = lv_event_get_target(e);
    char *path = (char*)lv_obj_get_user_data(obj);
    if(path) {
        lv_free(path);
        lv_obj_set_user_data(obj, NULL);
    }
}

static lv_obj_t* create_img(char *image_path) {
    lv_obj_t* img;

    if(image_path == NULL) return NULL;

    lv_obj_t *img_container = lv_obj_create(carousel);
    lv_obj_set_size(img_container,  4*32,  4*24);
    lv_obj_align(img_container,  LV_ALIGN_CENTER,  0,  0);
    
    img = lv_obj_create(img_container);
    lv_obj_align(img,  LV_ALIGN_CENTER,  0,  0);
    lv_obj_set_size(img,  1.5*32,  1.5*24);
    lv_obj_set_scrollbar_mode(img,  LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_border_width(img, 0, LV_STATE_DEFAULT);
    lv_obj_update_layout(img);
    lv_obj_set_style_transform_pivot_x(img,  lv_obj_get_width(img)/2,  LV_STATE_DEFAULT);
    lv_obj_set_style_transform_pivot_y(img,  lv_obj_get_height(img)/2,  LV_STATE_DEFAULT);
    
    char *path_copy = (char*)lv_malloc(strlen(image_path) + 1);
    if(path_copy) {
        strcpy(path_copy, image_path);
        lv_obj_set_style_bg_image_src(img, path_copy, LV_STATE_DEFAULT);
        lv_obj_set_user_data(img, path_copy);
        lv_obj_add_event_cb(img, img_delete_event_cb, LV_EVENT_DELETE, NULL);
    } else {
        lv_obj_set_style_bg_image_src(img, image_path, LV_STATE_DEFAULT);
    }

    lv_obj_set_style_transform_scale(img,  256*3,  LV_STATE_DEFAULT);

    return img_container;
}

lv_obj_t * carousel_creat(lv_obj_t* parent) {
    char *image_path;

    image_init();

    carousel = lv_obj_create(parent);
    lv_obj_set_flex_flow(carousel,  LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(carousel,  LV_FLEX_ALIGN_SPACE_EVENLY,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(carousel, lv_pct(90), lv_pct(70));
    lv_obj_align(carousel,  LV_ALIGN_CENTER,  0,  0);
    lv_obj_add_event_cb(carousel, carousel_key_event_cb, LV_EVENT_KEY, NULL);

    num = lv_label_create(carousel);

    image_path = image_get_next();
    if(image_path == NULL) {
        lv_obj_t *empty_label = lv_label_create(carousel);
        lv_label_set_text(empty_label, i18n_get(I18N_STR_NO_PHOTOS));
        lv_label_set_text(num, "0/0");
        img = NULL;
        return carousel;
    }

    img = create_img(image_path);

    lv_label_set_text_fmt(num, "%d/%d", image_get_current(), image_get_total());
    
    return carousel;
}

void carousel_next() {
    char *image_path;

    log_info("carousel_next\r\n");

    image_path = image_get_next();
    if(image_path == NULL) return;

    if(img != NULL) {
        lv_obj_delete(img);
    }
    img = create_img(image_path);
    lv_label_set_text_fmt(num, "%d/%d", image_get_current(), image_get_total());
}

void carousel_last() {
    char *image_path;
    
    log_info("carousel_last\r\n");

    image_path = image_get_last();
    if(image_path == NULL) return;

    if(img != NULL) {
        lv_obj_delete(img);
    }
    img = create_img(image_path);
    lv_label_set_text_fmt(num, "%d/%d", image_get_current(), image_get_total());
}