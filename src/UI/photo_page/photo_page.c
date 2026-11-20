#include "photo_page.h"
#include "ui_theme.h"
#include "thermal_page.h"
#include "status_bar.h"
#include "ff.h"
#include "bezier3.h"
#include "image.h"
#include "carousel.h"
#include "menu.h"

static void photo_layer_delete_event_cb(lv_event_t * e);
static void carousel_clicked_event_cb(lv_event_t * e);
__attribute__((unused)) static void back_btn_event_cb(lv_event_t * e);
static void anim_y_cb(void * var, int32_t v);


static uint8_t img_dsc_data[32*24*2] = {0};
__attribute__((unused)) static lv_img_dsc_t img_dsc = {
  .header.cf = LV_COLOR_FORMAT_RGB565,
  .header.magic = LV_IMAGE_HEADER_MAGIC,
  .header.w = 32,
  .header.h = 24,
  .data_size = 32*24*2,
  .data = img_dsc_data,
};

static lv_obj_t *photo_layer;
static lv_group_t *photo_layer_group;

void create_photo() {
    __attribute__((unused)) DIR dir;
    __attribute__((unused)) FRESULT res;
    __attribute__((unused)) FILINFO fno;
    __attribute__((unused)) char *image_path;

    photo_layer = lv_obj_create(NULL);
    lv_obj_null_on_delete(&photo_layer);
    lv_obj_set_style_bg_color(photo_layer, lv_color_hex(UI_COLOR_BG), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(photo_layer, LV_OPA_COVER, LV_STATE_DEFAULT);
    lv_obj_remove_flag(photo_layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scrollbar_mode(photo_layer, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(photo_layer, photo_layer_delete_event_cb, LV_EVENT_DELETE, NULL);

    photo_layer_group = lv_group_create();
    lv_group_set_default(photo_layer_group);
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  photo_layer_group);
    
    lv_obj_t *carousel = carousel_creat(photo_layer);
    lv_group_add_obj(photo_layer_group, carousel);
    lv_group_set_editing(photo_layer_group, true);
    lv_obj_add_event_cb(carousel, carousel_clicked_event_cb, LV_EVENT_CLICKED, NULL);

    if (!menu_is_closing()) {
        status_bar_set_visible(false);
    }

    lv_obj_set_y(photo_layer, -240);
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
    (void)e;
    lv_group_delete(photo_layer_group);
}

static void back_btn_event_cb(lv_event_t * e) {
    (void)e;
    create_task_thermal_UI();
}

static void carousel_clicked_event_cb(lv_event_t * e)  {
    (void)e;
    create_menu();
}


static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}


lv_group_t* get_photo_layer_group() {
    return photo_layer_group;
}

lv_obj_t* get_photo_layer() {
    return photo_layer;
}