#include "lvgl.h"
#include "ui_theme.h"
#include "colour.h"
#include "bezier3.h"
#include "snackbar.h"
#include "i18n.h"

static lv_image_dsc_t * img_dsc_create(RGB888_t *picture_data);
static void anim_window_opa_completed_cd(lv_anim_t * a);
__attribute__((unused)) static void anim_window_y_completed_cd (lv_anim_t *a);
static void anim_flash_opa_completed_cd(lv_anim_t *a);
static void window_delete_event_cb(lv_event_t * e);

static lv_obj_t *active_window = NULL;

static void anim_flash_opa_cb(void *obj, int32_t value);
static void anim_up_cb(void * var, int32_t v);
static void anim_scale_cb(void *obj, int32_t value);
static void anim_x_cb(void * var, int32_t v);
static void anim_y_cb(void * var, int32_t v);
static void anim_opa_cb(void *obj, int32_t value);




/**
 * @brief 显示拍照结果窗口
 * 
 * @param picture_data  要显示的照片
 * @param state         状态(0=正常;1=未插入SD卡;)
 */
void show_photo_result_window(RGB888_t* picture_data,  char state) {
    (void)state;
    if (picture_data == NULL) return;

    if (active_window != NULL) {
        lv_obj_delete(active_window);
        active_window = NULL;
    }

    lv_image_dsc_t *img_dsc = img_dsc_create(picture_data);
    if(img_dsc == NULL) return;

    static bool styles_initialized = false;
    static lv_style_t bg;
    if (!styles_initialized) {
        lv_style_init(&bg);
        lv_style_set_bg_color(&bg,  lv_color_hex(UI_COLOR_SURFACE));
        lv_style_set_bg_opa(&bg,  LV_OPA_COVER);
        lv_style_set_border_color(&bg, lv_color_hex(UI_COLOR_DIVIDER));
        lv_style_set_border_width(&bg, 1);
        lv_style_set_border_opa(&bg,  LV_OPA_COVER);
        lv_style_set_radius(&bg, 10);
        lv_style_set_shadow_width(&bg, 0);
        lv_style_set_text_color(&bg, lv_color_hex(UI_COLOR_TEXT));
        lv_style_set_height(&bg,  24*2);
        lv_style_set_width(&bg,  32*2);
        styles_initialized = true;
    }
    

    lv_obj_t* window = lv_obj_create(lv_screen_active());
    active_window = window;
    lv_obj_null_on_delete(&active_window);
    lv_obj_set_user_data(window, img_dsc);
    lv_obj_add_event_cb(window, window_delete_event_cb, LV_EVENT_DELETE, NULL);
    lv_obj_align(window,  LV_ALIGN_CENTER,  0,  0);
    lv_obj_set_size(window,  1.5*32,  1.5*24);
    lv_obj_set_scrollbar_mode(window,  LV_SCROLLBAR_MODE_OFF);
    lv_obj_update_layout(window);
    lv_obj_set_style_transform_pivot_x(window,  lv_obj_get_width(window)/2,  LV_STATE_DEFAULT);
    lv_obj_set_style_transform_pivot_y(window,  lv_obj_get_height(window)/2,  LV_STATE_DEFAULT);
    lv_obj_set_style_bg_image_src(window,  img_dsc,  LV_STATE_DEFAULT);
    lv_obj_add_style(window,  &bg,  LV_STATE_DEFAULT);


    lv_anim_t scale;
    lv_anim_init(&scale);
    lv_anim_set_var(&scale,  window);
    lv_anim_set_values(&scale,  5*256,  2*256);
    lv_anim_set_duration(&scale, 1000);
    anim_path_bezier3_create(&scale, 0,20,0,1024);
    lv_anim_set_path_cb(&scale,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&scale,  anim_scale_cb);
    

    lv_anim_t x;
    lv_anim_init(&x);
    lv_anim_set_var(&x,  window);
    int32_t start_x = 0;
    int32_t end_x = (lv_obj_get_width(lv_obj_get_parent(window)) - lv_obj_get_width(window)*2)/2;
    lv_anim_set_values(&x,  start_x,  end_x);
    lv_anim_set_duration(&x, 1000);
    anim_path_bezier3_create(&x,0,200,0,1024);
    lv_anim_set_path_cb(&x,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&x,  anim_x_cb);


    lv_anim_t y;
    lv_anim_init(&y);
    lv_anim_set_var(&y,  window);
    int32_t start_y = 0;
    int32_t end_y = -((lv_obj_get_height(lv_obj_get_parent(window)) - lv_obj_get_height(window)*2)/2);
    lv_anim_set_values(&y,  start_y,  end_y);
    lv_anim_set_duration(&y, 1000);
    anim_path_bezier3_create(&y,100,0,300,1024);
    lv_anim_set_path_cb(&y,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&y,  anim_y_cb);

    lv_anim_t up;
    lv_anim_init(&up);
    lv_anim_set_var(&up, window);
    lv_anim_set_values(&up,  y.end_value,  y.end_value-100);
    lv_anim_set_duration(&up,  500);
    lv_anim_set_delay(&up, 1000);
    anim_path_bezier3_create(&up,  1024,0,1024,0);
    lv_anim_set_path_cb(&up,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&up,  anim_up_cb);

    lv_anim_t opa;
    lv_anim_init(&opa);
    lv_anim_set_var(&opa, window);
    lv_anim_set_values(&opa,  LV_OPA_100,  LV_OPA_0);
    lv_anim_set_duration(&opa,  1000);
    lv_anim_set_delay(&opa, 1000);
    anim_path_bezier3_create(&opa,1024,0,1024,0);
    lv_anim_set_path_cb(&opa,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&opa,  anim_opa_cb);
    lv_anim_set_completed_cb(&opa,  anim_window_opa_completed_cd);

    
    lv_obj_t* flash = lv_obj_create(lv_screen_active());
    lv_obj_set_size(flash,  lv_pct(100),  lv_pct(100));
    lv_obj_set_style_bg_color(flash,  lv_color_hsv_to_rgb(0,0,100),  LV_STATE_DEFAULT);

    lv_anim_t flash_opa;
    lv_anim_init(&flash_opa);
    lv_anim_set_var(&flash_opa,  flash);
    lv_anim_set_values(&flash_opa,  LV_OPA_100,  LV_OPA_0);
    lv_anim_set_duration(&flash_opa,  100);
    anim_path_bezier3_create(&flash_opa,0,200,0,1024);
    lv_anim_set_path_cb(&flash_opa,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&flash_opa,  anim_flash_opa_cb);
    lv_anim_set_completed_cb(&flash_opa,  anim_flash_opa_completed_cd);



    lv_anim_start(&flash_opa);
    lv_anim_start(&scale);
    lv_anim_start(&x);
    lv_anim_start(&y);
    lv_anim_start(&up);
    lv_anim_start(&opa);
}


static lv_image_dsc_t * img_dsc_create(RGB888_t *picture_data) {
    lv_image_dsc_t *img_dsc = pvPortMalloc(sizeof(lv_image_dsc_t));
    if(img_dsc == NULL) {
        log_warning("img_dsc 请求内存失败\r\n");
        snackbar_show(i18n_get(I18N_STR_OUT_OF_MEMORY), 500);
        return NULL;
    }

    *img_dsc = (lv_image_dsc_t){
        .header.cf = LV_COLOR_FORMAT_RGB888,
        .header.magic = LV_IMAGE_HEADER_MAGIC,
        .header.w = 32,
        .header.h = 24,
        .data_size = 32*24*3,
    };

    img_dsc->data = (uint8_t*)pvPortMalloc(32*24*3);

    if(img_dsc->data == NULL) {
        vPortFree(img_dsc);
        log_warning("img_dsc->data 请求内存失败\r\n");
        snackbar_show(i18n_get(I18N_STR_OUT_OF_MEMORY), 500);
        return NULL;
    }

    lv_memcpy((void*)img_dsc->data,  (void*)picture_data,  32*24*3);

    return img_dsc;
}

static void window_delete_event_cb(lv_event_t * e) {
    lv_obj_t *obj = lv_event_get_target(e);
    lv_image_dsc_t *img_dsc = (lv_image_dsc_t*)lv_obj_get_user_data(obj);
    if(img_dsc != NULL) {
        vPortFree((void*)(img_dsc->data));
        vPortFree((void*)img_dsc);
        lv_obj_set_user_data(obj, NULL);
    }
}

static void anim_window_opa_completed_cd (lv_anim_t *a){
    lv_mem_monitor_t mem_monitor;
    lv_obj_t *obj = (lv_obj_t*)(a->var);

    lv_mem_monitor(&mem_monitor);
    lv_obj_delete(obj);
}


static void anim_flash_opa_completed_cd(lv_anim_t *a) {
    lv_obj_t *flash = (lv_obj_t*)a->var;
    lv_obj_delete(flash);
}

static void anim_flash_opa_cb(void *obj, int32_t value)
{
    lv_obj_set_style_opa(obj,  value,  LV_STATE_DEFAULT);
}

static void anim_up_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}

static void anim_scale_cb(void *obj, int32_t value)
{
    lv_obj_set_style_transform_scale(obj,  value,  LV_STATE_DEFAULT);
}

static void anim_x_cb(void * var, int32_t v)
{
    lv_obj_set_x(var,  v);
}

static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}

static void anim_opa_cb(void *obj, int32_t value)
{
    lv_obj_set_style_opa(obj,  value,  LV_STATE_DEFAULT);
}
