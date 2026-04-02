#include "photo_page.h"
#include "lvgl.h"
#include "ff.h"
#include "bezier3.h"
#include "image.h"

static void photo_layer_delete_event_cb(lv_event_t * e);
static void anim_y_cb(void * var, int32_t v);


static uint8_t img_dsc_data[32*24*2] = {0};
static lv_img_dsc_t img_dsc = {
  .header.cf = LV_COLOR_FORMAT_RGB565,
  .header.magic = LV_IMAGE_HEADER_MAGIC,
  .header.w = 32,
  .header.h = 24,
  .data_size = 32*24*2,
  .data = img_dsc_data,
};

static lv_obj_t *photo_layer;
static lv_group_t *photo_layer_group;

static lv_obj_t *img;

static void updata_img_cb() {
    char *image_path;

    image_path = image_get_next();
    if(image_path != NULL) {
        lv_image_set_src(img, image_path);
    }
}

void create_photo() {
    
    DIR dir;
    FRESULT res;
    FILINFO fno;
    char *image_path;

    image_init();

    photo_layer = lv_obj_create(NULL);
    lv_obj_add_event_cb(photo_layer, photo_layer_delete_event_cb, LV_EVENT_DELETE, NULL);

    photo_layer_group = lv_group_create();
    lv_group_set_default(photo_layer_group);

    img = lv_image_create(photo_layer);
    image_path = image_get_next();
    if(image_path != NULL) {
        lv_image_set_src(img, image_path);
    }
    lv_timer_create(updata_img_cb,  1000,  NULL);
    
    lv_screen_load_anim(photo_layer,  LV_SCR_LOAD_ANIM_NONE,  0,  0,  true);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  photo_layer);
    lv_anim_set_values(&a,  -240,  0);
    lv_anim_set_duration(&a, 500);
    anim_path_bezier3_create(&a,  0,1024,0,1024);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_y_cb);
    lv_anim_start(&a);
}

static void photo_layer_delete_event_cb(lv_event_t * e) {
    lv_group_delete(photo_layer_group);
}

static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}
