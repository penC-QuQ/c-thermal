#include "snackbar.h"
#include "lvgl.h"
#include "FreeRTOS.h"
#include "bezier3.h"
#include "ui_theme.h"

static void anim_snackbar_width2_completed_cd(lv_anim_t * a);
static void anim_width_cb(void * var, int32_t v);
static void anim_y_cb(void * var, int32_t v);

static void timer_anim_end_cb(lv_timer_t * t);
static void snackbar_delete_event_cb(lv_event_t * e);

void snackbar_show(const char* text,  uint32_t time) {
    (void)time;

    static bool styles_initialized = false;
    static lv_style_t style_snackbar;

    if (!styles_initialized) {
        lv_style_init(&style_snackbar);
        lv_style_set_radius(&style_snackbar, 16);
        lv_style_set_bg_color(&style_snackbar, lv_color_hex(UI_COLOR_SURFACE_2));
        lv_style_set_bg_opa(&style_snackbar, LV_OPA_COVER);
        lv_style_set_border_width(&style_snackbar, 1);
        lv_style_set_border_color(&style_snackbar, lv_color_hex(UI_COLOR_DIVIDER));
        lv_style_set_border_opa(&style_snackbar, LV_OPA_COVER);
        lv_style_set_pad_hor(&style_snackbar, 14);
        lv_style_set_pad_ver(&style_snackbar, 8);
        lv_style_set_shadow_width(&style_snackbar, 0);
        lv_style_set_height(&style_snackbar, LV_SIZE_CONTENT);
        lv_style_set_width(&style_snackbar, LV_SIZE_CONTENT);
        lv_style_set_align(&style_snackbar, LV_ALIGN_TOP_MID);

        styles_initialized = true;
    }
    
    lv_obj_t* null = lv_obj_create(lv_screen_active());
    lv_obj_align(null,  LV_ALIGN_TOP_MID,  0,  0);
    lv_obj_set_size(null,  LV_SIZE_CONTENT,  LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(null,  LV_OPA_0,  LV_STATE_DEFAULT);
    lv_obj_set_style_border_opa(null,  LV_OPA_0,  LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(null, 0, LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(null, LV_SCROLLBAR_MODE_OFF);


    lv_obj_t* snackbar = lv_obj_create(null);
    lv_obj_set_scrollbar_mode(snackbar,  LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(snackbar,  &style_snackbar,  LV_STATE_DEFAULT);
    
    lv_obj_t* label = lv_label_create(snackbar);
    lv_label_set_text(label,  text);
    lv_obj_set_style_text_color(label,  lv_color_hex(UI_COLOR_TEXT),  LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, 0);
    lv_obj_center(label);

    lv_obj_update_layout(snackbar);

    lv_anim_t y;
    lv_anim_init(&y);
    lv_anim_set_var(&y,  null);
    lv_anim_set_values(&y,  lv_obj_get_height(lv_obj_get_parent(null))*0.3,  lv_obj_get_height(lv_obj_get_parent(null))*0.7);
    lv_anim_set_duration(&y, 3000);
    lv_anim_set_path_cb(&y,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&y,  anim_y_cb);
    anim_path_bezier3_create(&y,  0,  800,  1024,  1024-800);
    

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  snackbar);
    lv_anim_set_values(&a,  10,  lv_obj_get_width(snackbar));
    lv_anim_set_duration(&a, 1000);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_width_cb);
    anim_path_bezier3_create(&a,  0,800,0,1024);
    // lv_anim_start(&a);


    lv_anim_start(&a);
    lv_anim_start(&y);

    lv_timer_t* anim_end = lv_timer_create(timer_anim_end_cb,  2000,  (void*)snackbar);
    lv_obj_set_user_data(snackbar, (void*)anim_end);
    lv_obj_add_event_cb(snackbar, snackbar_delete_event_cb, LV_EVENT_DELETE, NULL);
}


static void snackbar_delete_event_cb(lv_event_t * e) {
    lv_obj_t* snackbar = lv_event_get_target(e);
    lv_timer_t* anim_end = (lv_timer_t*)lv_obj_get_user_data(snackbar);
    if (anim_end != NULL) {
        lv_timer_delete(anim_end);
        lv_obj_set_user_data(snackbar, NULL);
    }
}

static void anim_snackbar_width2_completed_cd(lv_anim_t * a) {
    lv_obj_t* obj = a->var;
    lv_obj_delete(lv_obj_get_parent(obj));
}

static void anim_width_cb(void * var, int32_t v)
{
    lv_obj_set_width(var,  v);
}

static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}

static void timer_anim_end_cb(lv_timer_t * t) {
    lv_obj_t* snackbar = lv_timer_get_user_data(t);

    if (snackbar != NULL) {
        lv_obj_set_user_data(snackbar, NULL);

        lv_anim_t width2;
        lv_anim_init(&width2);
        lv_anim_set_var(&width2,  snackbar);
        lv_anim_set_values(&width2,  lv_obj_get_width(snackbar),  10);
        lv_anim_set_duration(&width2, 1000);
        lv_anim_set_path_cb(&width2,  anim_path_bezier3_cb);
        lv_anim_set_exec_cb(&width2,  anim_width_cb);
        lv_anim_set_completed_cb(&width2,  anim_snackbar_width2_completed_cd);
        anim_path_bezier3_create(&width2,  1024,  0,  1024,  1024-800);
        lv_anim_start(&width2);
    }
    
    lv_timer_delete(t);
}



