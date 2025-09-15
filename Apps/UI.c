#include "UI.h"
#include "stdio.h"
#include "lvgl.h"
#include "log.h"


#include "task_thermal.h"
void create_task_thermal_UI();
void delete_task_thermal_UI();
static void ext_draw_size_event_cb(lv_event_t * e);
static void screen_key_event_cb(lv_event_t * e);

void create_menu();
void delete_menu();
void Thermal_button_event_cb();
void Settings_button_event_cb();
static void scroll_event_cb(lv_event_t * e);
void anim_menu_x_cb(void * var, int32_t v);

void create_settings();
void delete_settings();
void back_btn_event_cb(lv_event_t * e);
void max_switch_event_handler(lv_event_t * e);

static int32_t anim_path_bezier3_cb(const lv_anim_t * a);

lv_group_t *settings_layer_group;


/********************** 热成像 **********************/
lv_obj_t* thermal_layer;
lv_group_t* thermal_layer_group;
lv_obj_t * img;
lv_obj_t * max;
lv_obj_t* text1;

lv_image_dsc_t thermal_img = {
    .header.cf = LV_COLOR_FORMAT_RGB565,
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.w = 32*10,
    .header.h = 24*10,
    .data_size = 32*10*24*10*2,
    .data = (const uint8_t*)amplification_img_data,
};




void create_task_thermal_UI()
{

    //十字准星样式
    static lv_style_t style_line;
    lv_style_init(&style_line);
    lv_style_set_line_width(&style_line, 2);
    lv_style_set_line_color(&style_line, lv_color_hsv_to_rgb(0,0,0));
    lv_style_set_line_rounded(&style_line, true);

    //文字背景样式
    static lv_style_t text_bg;
    lv_style_init(&text_bg);
    lv_style_set_bg_color(&text_bg,  lv_color_hsv_to_rgb(0,0,0));
    lv_style_set_bg_opa(&text_bg,  LV_OPA_90);
    lv_style_set_border_opa(&text_bg,  LV_OPA_0);
    lv_style_set_radius(&text_bg,  5);
    lv_style_set_height(&text_bg,  16);
    lv_style_set_width(&text_bg,  LV_SIZE_CONTENT);

    //文字样式
    static lv_style_t text_style;
    lv_style_init(&text_style);
    lv_style_set_text_color(&text_style,  lv_color_hsv_to_rgb(0,0,95));
    lv_style_set_align(&text_style,  LV_ALIGN_LEFT_MID);
    
    //创建屏幕
    thermal_layer = lv_obj_create(NULL);
    lv_obj_set_pos(thermal_layer,0,0);
    lv_obj_set_size(thermal_layer,320,240);
    lv_obj_set_scrollbar_mode(thermal_layer, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(thermal_layer, screen_key_event_cb, LV_EVENT_CLICKED, NULL);

    //热成像图
    img = lv_image_create(thermal_layer);
    lv_image_set_src(img, &thermal_img);
    lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);

    //max指针
    max = lv_obj_create(thermal_layer);
    lv_obj_t * line1 = lv_line_create(max);
    lv_obj_t * line2 = lv_line_create(max);
    lv_obj_t * bg1 = lv_obj_create(max);
    text1 = lv_label_create(bg1);
    lv_obj_set_pos(max, 0, 0);
    lv_obj_remove_style_all(max);
    static lv_point_precise_t line1_points[] = {
        {0, 6},
        {12, 6}
    };
    static lv_point_precise_t line2_points[] = {
        {6, 0},
        {6, 12}
    };
    lv_line_set_points(line1, line1_points, 2);
    lv_line_set_points(line2, line2_points, 2);
    lv_obj_set_pos(line1, -3, -3);
    lv_obj_set_pos(line2, -3, -3);
    lv_obj_add_flag(max, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(max,  ext_draw_size_event_cb,  LV_EVENT_REFR_EXT_DRAW_SIZE,  NULL);
    lv_label_set_text(text1,"Max: 0.0");
    lv_obj_set_pos(bg1,5,5);
    lv_obj_set_scrollbar_mode(bg1, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(line1, &style_line, 0);
    lv_obj_add_style(line2, &style_line, 0);
    lv_obj_add_style(text1,  &text_style,  LV_STATE_DEFAULT);
    lv_obj_add_style(bg1,  &text_bg,  LV_STATE_DEFAULT);
    




    
    thermal_layer_group = lv_group_create();
    lv_group_add_obj(thermal_layer_group,  thermal_layer);
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  thermal_layer_group);
    

    lv_screen_load_anim(thermal_layer,  LV_SCR_LOAD_ANIM_MOVE_TOP,  100,  0,  true);
    
    
}

void delete_task_thermal_UI()
{
    lv_obj_delete(thermal_layer);
}


void updata_task_thermal_UI(temp_pos_t temp_pos,  temp_t temp)
{
    //更新UI
    lv_lock();
    lv_obj_set_pos(max,  temp_pos.max_x,  temp_pos.max_y);
    char string[20];
    sprintf(string,"Max: %0.2f",  temp.max);
    lv_label_set_text(text1,  string);
    lv_image_set_src(img, &thermal_img);
    lv_unlock();
}

static void ext_draw_size_event_cb(lv_event_t * e)
{
    
    lv_event_set_ext_draw_size(e, 12); /* 设置 widget 周围 30px 的额外绘制区域 */
}

static void screen_key_event_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_key_t key;

    if(code == LV_EVENT_CLICKED){
        create_menu();
        task_thermal_suspend();
    }else{
        log_warning("未定义事件[%d]\r\n",  code);
    }
}


/********************** 热成像 **********************/

/********************** 菜单 **********************/

lv_obj_t * menu_layer = NULL;

void create_menu()
{
    static lv_style_t style_menu_layer;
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

    menu_layer = lv_obj_create(lv_scr_act());
    lv_obj_add_style(menu_layer,  &style_menu_layer,  0);
    lv_obj_add_event_cb(menu_layer, scroll_event_cb, LV_EVENT_SCROLL, NULL);
    lv_obj_set_flex_flow(menu_layer,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(menu_layer,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_snap_y(menu_layer,  LV_SCROLL_SNAP_CENTER);
    lv_obj_set_scrollbar_mode(menu_layer, LV_SCROLLBAR_MODE_OFF);

    static lv_group_t* group;
    group = lv_group_create();
    

    lv_obj_t * btn = lv_button_create(menu_layer);
    lv_obj_set_width(btn, lv_pct(40));
    lv_obj_t * label = lv_label_create(btn);
    lv_label_set_text(label,  "Thermal");
    lv_group_add_obj(group,  btn);
    lv_obj_add_event_cb(btn,  Thermal_button_event_cb,  LV_EVENT_CLICKED,  NULL);

    btn = lv_button_create(menu_layer);
    lv_obj_set_width(btn, lv_pct(40));
    label = lv_label_create(btn);
    lv_label_set_text(label,  "Settings");
    lv_group_add_obj(group,  btn);
    lv_obj_add_event_cb(btn,  Settings_button_event_cb,  LV_EVENT_CLICKED,  NULL);

    btn = lv_button_create(menu_layer);
    lv_obj_set_width(btn, lv_pct(40));
    label = lv_label_create(btn);
    lv_label_set_text(label,  "QwQ");
    lv_group_add_obj(group,  btn);

    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  group);

    lv_obj_send_event(menu_layer, LV_EVENT_SCROLL, NULL);
    
    /*确保第1个按钮位于容器中心*/
    lv_obj_scroll_to_view(lv_obj_get_child(menu_layer, 0), LV_ANIM_OFF);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  menu_layer);
    lv_anim_set_values(&a,  -240,  -120);
    lv_anim_set_duration(&a, 500);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_menu_x_cb);
    lv_anim_start(&a);
}



void delete_menu()
{
    //lv_obj_del(menu_layer);
    task_thermal_resume();
}


void Thermal_button_event_cb()
{

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  menu_layer);
    lv_anim_set_values(&a,  -120,  -240);
    lv_anim_set_duration(&a, 500);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_menu_x_cb);
    lv_anim_set_completed_cb(&a, delete_menu);
    lv_anim_start(&a);

    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  thermal_layer_group);
}

void Settings_button_event_cb()
{
    create_settings();
    delete_task_thermal_UI();
    

    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  settings_layer_group);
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

void anim_menu_x_cb(void * var, int32_t v)
{
    lv_obj_set_x(var,  v);
}

/********************** 菜单 **********************/

/********************** 设置 **********************/
lv_obj_t *settings_layer;

void create_settings()
{
    lv_obj_t *sw;
    lv_obj_t *label;
    lv_obj_t *btn;
    lv_obj_t *container;

    settings_layer = lv_obj_create(NULL);
    lv_obj_set_flex_flow(settings_layer,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(settings_layer,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);

    settings_layer_group = lv_group_create();

    btn = lv_button_create(settings_layer);
    label = lv_label_create(btn);
    lv_label_set_text(label,  "Back");
    lv_obj_add_event_cb(btn,  back_btn_event_cb,  LV_EVENT_CLICKED,  NULL);
    lv_group_add_obj(settings_layer_group,  btn);

    container = lv_obj_create(settings_layer);
    lv_obj_set_layout(container, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_ROW);
    label = lv_label_create(container);
    lv_label_set_text(label,  "Max");
    sw = lv_switch_create(container);
    lv_obj_add_event_cb(sw, max_switch_event_handler, LV_EVENT_ALL, NULL);
    lv_obj_add_flag(sw, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_group_add_obj(settings_layer_group,  sw);

    lv_screen_load_anim(settings_layer,  LV_SCR_LOAD_ANIM_MOVE_TOP,  150,  0,  true);
}

void delete_settings()
{
    lv_obj_delete(settings_layer);
}

void back_btn_event_cb(lv_event_t * e)
{
    task_thermal_resume();
    create_task_thermal_UI();
    
    //lv_screen_load(thermal_layer);
}

void max_switch_event_handler(lv_event_t * e)
{

}



/********************** 设置 **********************/

/********************** 动画 **********************/

static int32_t anim_path_bezier3_cb(const lv_anim_t * a)
{
    uint32_t t = lv_map(a->act_time, 0, a->duration, 0, 1024);
    
    int32_t step = lv_cubic_bezier(t, 0, 1024, 1024, 1024);
    
    int32_t new_value = step * (a->end_value - a->start_value);
    new_value = new_value >> 10;
    new_value += a->start_value;
    
    return new_value;
}


/********************** 动画 **********************/