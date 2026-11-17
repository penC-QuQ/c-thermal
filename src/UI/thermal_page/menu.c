#include "lvgl.h"
#include "bezier3.h"
#include "thermal_page.h"
#include "settings_page.h"
#include "photo_page.h"
#include "task_thermal.h"
#include "i18n.h"


void create_menu();
static void delete_menu(lv_anim_t * a);
static void Thermal_button_event_cb();
static void Settings_button_event_cb();
static void Photos_button_event_cb();
static void scroll_event_cb(lv_event_t * e);

static void menu_delete_event_cb(lv_event_t * e);

static void anim_x_cb(void * var, int32_t v);



static lv_obj_t * menu_layer = NULL;
static lv_group_t* group = NULL;
static lv_group_t* last_group = NULL;



void create_menu()
{
    if (menu_layer != NULL) return;

    static bool style_inited = false;
    static lv_style_t style_menu_layer;
    if (!style_inited) {
        lv_style_init(&style_menu_layer);
        lv_style_set_radius(&style_menu_layer,  LV_RADIUS_CIRCLE);
        lv_style_set_height(&style_menu_layer,  240);
        lv_style_set_width(&style_menu_layer,  240);
        lv_style_set_align(&style_menu_layer,  LV_ALIGN_LEFT_MID);
        lv_style_set_x(&style_menu_layer,  -120);
        // static lv_grad_dsc_t grad;
        // const lv_color_t colors[2] = {lv_color_hsv_to_rgb(0,0,5),  lv_color_hsv_to_rgb(0,0,5)};
        // const lv_opa_t opas[2] = {LV_OPA_90,  LV_OPA_0};
        // const uint8_t fras[2] = {100 ,230};
        // lv_gradient_init_stops(&grad,  colors,  opas,  fras,  2);
        // lv_grad_radial_init(&grad,  LV_GRAD_CENTER,  LV_GRAD_CENTER,  LV_GRAD_RIGHT, LV_GRAD_BOTTOM, LV_GRAD_EXTEND_PAD);
        // lv_style_set_bg_grad(&style_menu_layer,  &grad);
        lv_style_set_border_opa(&style_menu_layer,  LV_OPA_0);
        lv_style_set_bg_color(&style_menu_layer,  lv_color_hsv_to_rgb(0,0,5));
        style_inited = true;
    }

    menu_layer = lv_obj_create(lv_scr_act());
    lv_obj_null_on_delete(&menu_layer);
    lv_obj_add_style(menu_layer,  &style_menu_layer,  0);
    lv_obj_add_event_cb(menu_layer, scroll_event_cb, LV_EVENT_SCROLL, NULL);
    lv_obj_add_event_cb(menu_layer, menu_delete_event_cb, LV_EVENT_DELETE, NULL);
    lv_obj_set_flex_flow(menu_layer,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(menu_layer,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_snap_y(menu_layer,  LV_SCROLL_SNAP_CENTER);
    lv_obj_set_scrollbar_mode(menu_layer, LV_SCROLLBAR_MODE_OFF);

    group = lv_group_create();
    

    lv_obj_t * btn = lv_button_create(menu_layer);
    lv_obj_set_width(btn, lv_pct(40));
    lv_obj_t * label = lv_label_create(btn);
    lv_label_set_text(label, i18n_get(I18N_STR_MENU_THERMAL));
    lv_group_add_obj(group,  btn);
    lv_obj_add_event_cb(btn,  Thermal_button_event_cb,  LV_EVENT_CLICKED,  NULL);

    btn = lv_button_create(menu_layer);
    lv_obj_set_width(btn, lv_pct(40));
    label = lv_label_create(btn);
    lv_label_set_text(label, i18n_get(I18N_STR_MENU_SETTINGS));
    lv_group_add_obj(group,  btn);
    lv_obj_add_event_cb(btn,  Settings_button_event_cb,  LV_EVENT_CLICKED,  NULL);

    btn = lv_button_create(menu_layer);
    lv_obj_set_width(btn, lv_pct(40));
    label = lv_label_create(btn);
    lv_label_set_text(label, i18n_get(I18N_STR_MENU_PHOTOS));
    lv_group_add_obj(group,  btn);
    lv_obj_add_event_cb(btn,  Photos_button_event_cb,  LV_EVENT_CLICKED,  NULL);

    extern lv_indev_t * indev;
    last_group = lv_indev_get_group(indev);
    lv_indev_set_group(indev,  group);

    lv_obj_send_event(menu_layer, LV_EVENT_SCROLL, NULL);
    
    /*确保第1个按钮位于容器中心*/
    lv_obj_scroll_to_view(lv_obj_get_child(menu_layer, 0), LV_ANIM_OFF);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  menu_layer);
    lv_anim_set_values(&a,  -240,  -120);
    lv_anim_set_duration(&a, 500);
    anim_path_bezier3_create(&a, 0,1024,0,1024);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_x_cb);
    lv_anim_start(&a);
}



static void menu_delete_event_cb(lv_event_t * e)
{
    (void)e;
    if (group != NULL) {
        lv_group_delete(group);
        group = NULL;
    }
    menu_layer = NULL;
}

static void delete_menu(lv_anim_t * a)
{
    lv_obj_del(a->var);
    // task_thermal_resume();
}

static void close_menu() {
    if (menu_layer == NULL) return;

    lv_anim_t a;
    
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  last_group);

    lv_anim_init(&a);
    lv_anim_set_var(&a,  menu_layer);
    lv_anim_set_values(&a,  -120,  -240);
    lv_anim_set_duration(&a, 500);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_x_cb);
    anim_path_bezier3_create(&a,  0,1024,0,1024);
    lv_anim_set_completed_cb(&a, delete_menu);
    lv_anim_start(&a);
}

static void Thermal_button_event_cb()
{
    if(lv_screen_active() == get_thermal_layer()) {
        close_menu();
    } else {
        create_task_thermal_UI();
    }
}

static void Settings_button_event_cb()
{
    task_thermal_suspend();
    create_settings();
}

static void Photos_button_event_cb() {
    if(lv_screen_active() == get_photo_layer()) {
        close_menu();
    } else {
        task_thermal_suspend();
        create_photo();
    }
}



/**
 * @brief 滚动事件回调函数，实现环形滚动
 * 
 * @param e 事件对象指针，包含事件相关数据
 */
static void scroll_event_cb(lv_event_t * e)
{
    // 获取触发事件的对象（即容器）
    lv_obj_t * cont = lv_event_get_target(e);
    
    // 获取容器的坐标区域
    lv_area_t cont_a;
    lv_obj_get_coords(cont, &cont_a);
    
    // 计算容器的垂直中心点
    int32_t cont_y_center = cont_a.y1 + lv_area_get_height(&cont_a) / 2;
    
    // 计算圆形路径的半径，为容器高度的70%
    int32_t r = lv_obj_get_height(cont) * 5 / 10;
    
    uint32_t i;
    // 获取容器的子元素数量
    uint32_t child_cnt = lv_obj_get_child_count(cont);
    
    // 遍历所有子元素
    for(i = 0; i < child_cnt; i++) {
        // 获取当前子元素
        lv_obj_t * child = lv_obj_get_child(cont, i);
        
        // 获取子元素的坐标区域
        lv_area_t child_a;
        lv_obj_get_coords(child, &child_a);
        
        // 计算子元素的垂直中心点
        int32_t child_y_center = child_a.y1 + lv_area_get_height(&child_a) / 2;
        
        // 计算子元素中心与容器中心的垂直距离（绝对值）
        int32_t diff_y = child_y_center - cont_y_center;
        diff_y = LV_ABS(diff_y);
        
        /*计算圆形路径上的x坐标*/
        int32_t x;
        
        /*如果垂直距离超出半径，则使用半径作为x坐标*/
        if(diff_y >= r) {
            x = r;
        }
        else {
            /*使用勾股定理计算x坐标：x? + y? = r?，所以x = sqrt(r? - y?)*/
            uint32_t x_sqr = r * r - diff_y * diff_y;
            lv_sqrt_res_t res;
            lv_sqrt(x_sqr, &res, 0x8000);   /*使用LVGL内置的平方根函数*/
            x = r - res.i -50;
        }
        
        /*根据计算的x坐标平移子元素*/
        lv_obj_set_style_translate_x(child, -x, 0);
        
        /*根据平移距离设置透明度，平移距离越大，透明度越高*/
        lv_opa_t opa = lv_map(x, 0, r, LV_OPA_TRANSP, LV_OPA_COVER);
        lv_obj_set_style_opa(child, LV_OPA_COVER - opa, 0);
    }
}

static void anim_x_cb(void * var, int32_t v)
{
    lv_obj_set_x(var,  v);
}
