#include "UI.h"
#include "stdio.h"
#include "log.h"
#include "settings.h"
#include "task_thermal.h"
#include "image.h"
#include "colour.h"
#include "string.h"
#include "bezier3.h"
#include "snackbar.h"
#include "dialog.h"
#include "ff.h"
#include "main.h"
#include <stdbool.h>
#include "status_bar.h"
#include "temperature_scale.h"
#include "gradient.h"
#include "MLX90640_API.h"
#include "rtc.h"


typedef enum {
    POINTER_MAX = 0,
    POINTER_MIN,
    POINTER_CENTER
}pointer_t;

void create_task_thermal_UI();
void delete_task_thermal_UI();
static void create_pointer();
static void ext_draw_size_event_cb(lv_event_t * e);
static void screen_power_key_event_cb(lv_event_t * e);
static void screen_click_event_cb(lv_event_t * e);
static void take_photos();

void create_menu();
void delete_menu(lv_anim_t * a);
static void Thermal_button_event_cb();
static void Settings_button_event_cb();
static void scroll_event_cb(lv_event_t * e);

void create_settings();
void delete_settings();
static void back_btn_event_cb(lv_event_t * e);
static void max_switch_event_handler(lv_event_t * e);
static void min_switch_event_handler(lv_event_t * e);
static void center_switch_event_handler(lv_event_t * e);
static void thermal_style_event_handler(lv_event_t *e);
static void fps_event_handler(lv_event_t *e);


static void anim_y_cb(void * var, int32_t v);
static void anim_x_cb(void * var, int32_t v);
static void anim_scale_cb(void *obj, int32_t value);
static void anim_opa_cb(void *obj, int32_t value);

lv_group_t *settings_layer_group;


/******************************************** 热成像 ********************************************/
static lv_obj_t* thermal_layer;
static lv_group_t* thermal_layer_group = NULL;
static lv_obj_t * img;
static lv_obj_t * max = NULL;
static lv_obj_t* text_max;
static lv_obj_t * center = NULL;
static lv_obj_t* text_center;
static lv_obj_t * min = NULL;
static lv_obj_t* text_min;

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
    
    //创建屏幕
    thermal_layer = lv_obj_create(NULL);
    lv_obj_set_pos(thermal_layer,0,0);
    lv_obj_set_size(thermal_layer,320,240);
    lv_obj_set_scrollbar_mode(thermal_layer, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(thermal_layer, screen_click_event_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(thermal_layer, screen_power_key_event_cb, LV_EVENT_POWER_KEY_CLICKED, NULL);

    //热成像图
    img = lv_image_create(thermal_layer);
    lv_image_set_src(img, &thermal_img);
    lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);

    create_pointer();
    status_bar_create();
    temperature_scale_create(thermal_layer);

    if (thermal_layer_group == NULL) {
        thermal_layer_group = lv_group_create();
    }
    lv_group_add_obj(thermal_layer_group,  thermal_layer);
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  thermal_layer_group);
    lv_group_focus_obj(thermal_layer);
    lv_group_set_editing(thermal_layer_group,  true);
    
    lv_screen_load_anim(thermal_layer,  LV_SCR_LOAD_ANIM_NONE,  0,  0,  true);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  thermal_layer);
    lv_anim_set_values(&a,  -240,  0);
    lv_anim_set_duration(&a, 500);
    anim_path_bezier3_create(&a, 0,1024,0,1024);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_y_cb);
    lv_anim_set_completed_cb(&a,  task_thermal_resume);
    lv_anim_start(&a);
    
    
}

void delete_task_thermal_UI()
{
    task_thermal_suspend();
    lv_obj_delete(thermal_layer);
}





static lv_style_t style_line;
static lv_style_t text_style;
static lv_style_t text_bg;
static void init_pointer_style();
static void _create_pointer(lv_obj_t** pointer_obj,  lv_obj_t** pointer_text_label);

static void create_pointer()
{
    init_pointer_style();

    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX) == SETTINGS_SWITCH_STATE_ON) {
        _create_pointer(&max,  &text_max);
    }
    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN) == SETTINGS_SWITCH_STATE_ON) {
        _create_pointer(&min,  &text_min);
    }
    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER) == SETTINGS_SWITCH_STATE_ON) {
        _create_pointer(&center,  &text_center);
    }    
}

static void init_pointer_style() {
    static bool styles_initialized = false;

    if (styles_initialized)return;

    //十字准星样式
    lv_style_init(&style_line);
    lv_style_set_line_width(&style_line, 2);
    lv_style_set_line_color(&style_line, lv_color_hsv_to_rgb(0,0,0));
    lv_style_set_line_rounded(&style_line, true);

    //文字背景样式
    lv_style_init(&text_bg);
    lv_style_set_bg_color(&text_bg,  lv_color_hsv_to_rgb(0,0,0));
    lv_style_set_bg_opa(&text_bg,  LV_OPA_90);
    lv_style_set_border_opa(&text_bg,  LV_OPA_0);
    lv_style_set_radius(&text_bg,  5);
    lv_style_set_height(&text_bg,  16);
    lv_style_set_width(&text_bg,  LV_SIZE_CONTENT);

    //文字样式
    lv_style_init(&text_style);
    lv_style_set_text_color(&text_style,  lv_color_hsv_to_rgb(0,0,95));
    lv_style_set_align(&text_style,  LV_ALIGN_LEFT_MID);

    styles_initialized = true;
}

static void _create_pointer(lv_obj_t** pointer_obj,  lv_obj_t** pointer_text_label) {
    *pointer_obj = lv_obj_create(thermal_layer);
    lv_obj_t * line1 = lv_line_create(*pointer_obj);
    lv_obj_t * line2 = lv_line_create(*pointer_obj);
    lv_obj_t * bg1 = lv_obj_create(*pointer_obj);
    *pointer_text_label = lv_label_create(bg1);
    lv_obj_set_pos(*pointer_obj, 0, 0);
    lv_obj_remove_style_all(*pointer_obj);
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
    lv_obj_add_flag(*pointer_obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(*pointer_obj,  ext_draw_size_event_cb,  LV_EVENT_REFR_EXT_DRAW_SIZE,  NULL);
    lv_label_set_text(*pointer_text_label,"Max: 0.0");
    lv_obj_set_pos(bg1,5,5);
    lv_obj_set_scrollbar_mode(bg1, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(line1, &style_line, 0);
    lv_obj_add_style(line2, &style_line, 0);
    lv_obj_add_style(*pointer_text_label,  &text_style,  LV_STATE_DEFAULT);
    lv_obj_add_style(bg1,  &text_bg,  LV_STATE_DEFAULT);
}


void updata_task_thermal_UI(temp_pos_t temp_pos,  temp_t temp)
{
    //更新UI
    lv_lock();

    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX) == SETTINGS_SWITCH_STATE_ON){
        lv_obj_set_pos(max,  temp_pos.max_x,  temp_pos.max_y);
        char string[20];
        sprintf(string,"Max: %0.2f",  temp.max);
        lv_label_set_text(text_max,  string);
    }
    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN) == SETTINGS_SWITCH_STATE_ON){
        lv_obj_set_pos(min,  temp_pos.min_x,  temp_pos.min_y);
        char string[20];
        sprintf(string,"Min: %0.2f",  temp.min);
        lv_label_set_text(text_min,  string);
    }
    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER) == SETTINGS_SWITCH_STATE_ON){
        lv_obj_set_pos(center,  159,  119);
        char string[20];
        sprintf(string,"Center: %0.2f",  temp.center);
        lv_label_set_text(text_center,  string);
    }

    temperature_scale_update(temperature_get_last_temp());
    
    lv_image_set_src(img, &thermal_img);


    lv_unlock();
}

static void ext_draw_size_event_cb(lv_event_t * e)
{
    
    lv_event_set_ext_draw_size(e, 12); /* 设置 widget 周围 30px 的额外绘制区域 */
}

static void screen_click_event_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_key_t key =  lv_event_get_key(e);

    if(code != LV_EVENT_KEY) {
        log_warning("未定义事件[%d]\r\n",  code);
        return;
    }

    if(key == LV_KEY_ENTER) {
        create_menu();
    }
}

static void screen_power_key_event_cb(lv_event_t * e) {
    lv_event_code_t code;

    code = lv_event_get_code(e);
    if(code != LV_EVENT_POWER_KEY_CLICKED)return;

    take_photos();
}


void generate_unique_filename(char *path_buffer, uint32_t size) {
    rtc_time_t time;
    FRESULT fr;
    FILINFO fno;
    uint16_t cnt = 1;

    time = rtc_get_time();

    snprintf(path_buffer,  size,  "1:IMG_20%02d_%02d_%02d_%02d%02d%02d.jpg",  time.year, time.month, time.day, time.hour, time.min, time.sec);

    while(1) {
        fr = f_stat(path_buffer, &fno);
        if(fr == FR_NO_FILE) return;

        if(fr != FR_OK) {
            log_error("generate_unique_filename [%d]\r\n", fr);
            return;
        }

        snprintf(path_buffer,  size,  "1:IMG_20%02d_%02d_%02d_%02d%02d%02d_%d.jpg",  time.year, time.month, time.day, time.hour, time.min, time.sec, cnt);
        
        cnt++;
    }
}


static void take_photos() {
    char path[50];
    FRESULT fr;
    extern uint8_t img_rgb_24bit[2304];
    RGB888_t* origin = (RGB888_t*)img_rgb_24bit;
    struct {
        unsigned char r;
        unsigned char g;
        unsigned char b;
    } img_rgb[32*24];

    //将BGR顺序换成RGB
    for (uint16_t i=0;  i<(32*24);  i++) {
        img_rgb[i].r = origin[i].r;
        img_rgb[i].g = origin[i].g;
        img_rgb[i].b = origin[i].b;
    }
    
    generate_unique_filename(path, sizeof(path));
    fr = image_save(path,  (void*)img_rgb);
    if (fr == FR_NO_FILESYSTEM) {
        log_info("SD卡没有有效的FAT文件系统\r\n");
        show_format_SDcard_dialog();
        return;
    } else if (fr == FR_NOT_ENABLED) {
        log_info("未插入SD卡\r\n");
        snackbar_show("No SD card inserted",  500);
        return;
    } else if (fr != FR_OK) {
        log_info("保存图片错误[%d]\r\n",  fr);
        char buffer[35];
        snprintf(buffer,  35,  "Error saving image [%d]",  fr);
        snackbar_show(buffer,  500);
        return;
    }

    show_photo_result_window(origin,  0);
}




static void anim_thermal_y_cb(void *obj, int32_t y)
{
    lv_obj_set_y(obj,  y);
}

lv_obj_t* get_thermal_layer() {
    return thermal_layer;
}





/******************************************** 热成像 ********************************************/

/******************************************** 菜单 ********************************************/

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
    anim_path_bezier3_create(&a, 0,1024,0,1024);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_x_cb);
    lv_anim_start(&a);
}



void delete_menu(lv_anim_t * a)
{
    lv_obj_del(a->var);
    // task_thermal_resume();
}


static void Thermal_button_event_cb()
{

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  menu_layer);
    lv_anim_set_values(&a,  -120,  -240);
    lv_anim_set_duration(&a, 500);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_x_cb);
    anim_path_bezier3_create(&a,  0,1024,0,1024);
    lv_anim_set_completed_cb(&a, delete_menu);
    lv_anim_start(&a);

    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  thermal_layer_group);
}

static void Settings_button_event_cb()
{
    task_thermal_suspend();
    create_settings();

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



/******************************************** 菜单 ********************************************/

/******************************************** 设置 ********************************************/
lv_obj_t *settings_layer;

void create_settings()
{
    lv_obj_t *sw;
    lv_obj_t *label;
    lv_obj_t *btn;
    lv_obj_t *dropdown;
    lv_obj_t *container;
    const char *list;

    settings_layer = lv_obj_create(NULL);
    lv_obj_set_flex_flow(settings_layer,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(settings_layer,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_snap_y(settings_layer,  LV_SCROLL_SNAP_CENTER);

    settings_layer_group = lv_group_create();
    lv_group_set_default(settings_layer_group);

    btn = lv_button_create(settings_layer);
    label = lv_label_create(btn);
    lv_label_set_text(label,  "Back");
    lv_obj_add_event_cb(btn,  back_btn_event_cb,  LV_EVENT_CLICKED,  NULL);
    lv_group_add_obj(settings_layer_group,  btn);

    container = lv_obj_create(settings_layer);
    lv_obj_set_layout(container, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_ROW);
    lv_obj_set_size(container,  LV_SIZE_CONTENT,  LV_SIZE_CONTENT);
    label = lv_label_create(container);
    lv_label_set_text(label,  "Max");
    sw = lv_switch_create(container);
    lv_obj_add_event_cb(sw, max_switch_event_handler, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_flag(sw, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_group_add_obj(settings_layer_group,  sw);
    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX) == SETTINGS_SWITCH_STATE_ON){
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }

    container = lv_obj_create(settings_layer);
    lv_obj_set_layout(container, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_ROW);
    lv_obj_set_size(container,  LV_SIZE_CONTENT,  LV_SIZE_CONTENT);
    label = lv_label_create(container);
    lv_label_set_text(label,  "Min");
    sw = lv_switch_create(container);
    lv_obj_add_event_cb(sw, min_switch_event_handler, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_flag(sw, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_group_add_obj(settings_layer_group,  sw);
    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN) == SETTINGS_SWITCH_STATE_ON){
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }

    container = lv_obj_create(settings_layer);
    lv_obj_set_layout(container, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_ROW);
    lv_obj_set_size(container,  LV_SIZE_CONTENT,  LV_SIZE_CONTENT);
    label = lv_label_create(container);
    lv_label_set_text(label,  "Center");
    sw = lv_switch_create(container);
    lv_obj_add_event_cb(sw, center_switch_event_handler, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_flag(sw, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_group_add_obj(settings_layer_group,  sw);
    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER) == SETTINGS_SWITCH_STATE_ON){
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }

    container = lv_obj_create(settings_layer);
    lv_obj_set_layout(container, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_ROW);
    lv_obj_set_size(container,  LV_SIZE_CONTENT,  LV_SIZE_CONTENT);
    label = lv_label_create(container);
    lv_label_set_text(label,  "style");
    dropdown = lv_dropdown_create(container);
    lv_obj_set_style_text_font(dropdown,  &lv_font_montserrat_14,  LV_STATE_DEFAULT);
    list = "Iron\nRainbow\nWhite hot\nBlack hot";
    lv_dropdown_set_options_static(dropdown,  list);
    lv_dropdown_set_selected(dropdown,  (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE));
    lv_obj_add_event_cb(dropdown, thermal_style_event_handler, LV_EVENT_VALUE_CHANGED, NULL);

    container = lv_obj_create(settings_layer);
    lv_obj_set_layout(container, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_ROW);
    lv_obj_set_size(container,  LV_SIZE_CONTENT,  LV_SIZE_CONTENT);
    label = lv_label_create(container);
    lv_label_set_text(label,  "FPS");
    dropdown = lv_dropdown_create(container);
    lv_obj_set_style_text_font(dropdown,  &lv_font_montserrat_14,  LV_STATE_DEFAULT);
    list = "0.5Hz\n1Hz\n2Hz\n4Hz\n8Hz\n16Hz\n32Hz\n64Hz";
    lv_dropdown_set_options_static(dropdown,  list);
    lv_dropdown_set_selected(dropdown,  (uint32_t)settings_get_config(SETTINGS_CONFIG_U32_FPS));
    lv_obj_add_event_cb(dropdown, fps_event_handler, LV_EVENT_VALUE_CHANGED, NULL);

    lv_screen_load_anim(settings_layer,  LV_SCR_LOAD_ANIM_NONE,  0,  0,  true);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  settings_layer);
    lv_anim_set_values(&a,  -240,  0);
    lv_anim_set_duration(&a, 500);
    anim_path_bezier3_create(&a,  0,1024,0,1024);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_thermal_y_cb);
    lv_anim_start(&a);
}

void delete_settings()
{
    lv_obj_delete(settings_layer);
}

static void back_btn_event_cb(lv_event_t * e)
{
    create_task_thermal_UI();
}

static void max_switch_event_handler(lv_event_t * e)
{
    lv_obj_t *obj = (lv_obj_t*)lv_event_get_target(e);
    bool state = lv_obj_has_state(obj, LV_STATE_CHECKED);
    if(state == true){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX,  (settings_u32_t)SETTINGS_SWITCH_STATE_ON);
    }else if(state == false){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX,  (settings_u32_t)SETTINGS_SWITCH_STATE_OFF);
    }else{
        log_warning("未知状态[%d]\r\n",  state);
    }
}

static void min_switch_event_handler(lv_event_t * e)
{
    lv_obj_t *obj = (lv_obj_t*)lv_event_get_target(e);
    bool state = lv_obj_has_state(obj, LV_STATE_CHECKED);
    if(state == true){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN,  (settings_u32_t)SETTINGS_SWITCH_STATE_ON);
    }else if(state == false){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN,  (settings_u32_t)SETTINGS_SWITCH_STATE_OFF);
    }else{
        log_warning("未知状态[%d]\r\n",  state);
    }
}

static void center_switch_event_handler(lv_event_t * e)
{
    lv_obj_t *obj = (lv_obj_t*)lv_event_get_target(e);
    bool state = lv_obj_has_state(obj, LV_STATE_CHECKED);
    if(state == true){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER,  (settings_u32_t)SETTINGS_SWITCH_STATE_ON);
    }else if(state == false){
        settings_set_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER,  (settings_u32_t)SETTINGS_SWITCH_STATE_OFF);
    }else{
        log_warning("未知状态[%d]\r\n",  state);
    }
}

static void thermal_style_event_handler(lv_event_t *e) {
    char buffer[10];
    uint32_t index = 0;

    lv_obj_t *obj = lv_event_get_target_obj(e);

    lv_dropdown_get_selected_str(obj,  buffer,  sizeof(buffer));
    log_info("设置热成像显示风格 [%s]\r\n",  buffer);

    index = lv_dropdown_get_selected(obj);
    settings_set_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE,  (settings_u32_t)index);
}

static int32_t mlx90640_set_fps_with_retry(uint8_t fps_index) {
    int32_t err = -1;
    uint8_t retry_count;

    for(retry_count=1;  retry_count<=10;  retry_count++){
        err = MLX90640_SetRefreshRate(0x66, (settings_u32_t)fps_index);
        if(err == 0) return 0;
        log_error("MLX90640_SetRefreshRate failed, err: %d, retry count: %d/10\r\n", err, retry_count);
    }

    return err;
}

static void fps_event_handler(lv_event_t *e) {
    char buffer[10];
    uint32_t index = 0;

    lv_obj_t *obj = lv_event_get_target_obj(e);

    lv_dropdown_get_selected_str(obj,  buffer,  sizeof(buffer));
    log_info("设置刷新率 [%s]\r\n",  buffer);

    index = lv_dropdown_get_selected(obj);
    settings_set_config(SETTINGS_CONFIG_U32_FPS,  (settings_u32_t)index);

    if(mlx90640_set_fps_with_retry((uint8_t)index) != 0) {
        log_error("尝试 10 次后仍无法设置刷新率\r\n");
        snackbar_show("Failed to set sensor FPS!",  500);
    }
}




/******************************************** 设置 ********************************************/

/******************************************** 拍照结果窗口 ********************************************/
static lv_image_dsc_t * img_dsc_create(RGB888_t *picture_data);
static void anim_window_opa_completed_cd(lv_anim_t * a);
static void anim_window_y_completed_cd (lv_anim_t *a);
static void anim_flash_opa_completed_cd(lv_anim_t *a);
static void anim_flash_opa_cb(void *obj, int32_t value);
static void anim_up_cb(void * var, int32_t v);

/**
 * @brief 显示拍照结果窗口
 * 
 * @param picture_data  要显示的照片
 * @param state         状态(0=正常;1=未插入SD卡;)
 */
void show_photo_result_window(RGB888_t* picture_data,  char state) {
    lv_image_dsc_t *img_dsc = img_dsc_create(picture_data);
    if(img_dsc == NULL) return;

    static lv_style_t bg;
    lv_style_init(&bg);
    lv_style_set_bg_color(&bg,  lv_color_hsv_to_rgb(0,0,0));
    lv_style_set_bg_opa(&bg,  LV_OPA_100);
    lv_style_set_border_opa(&bg,  LV_OPA_0);
    lv_style_set_height(&bg,  24*2);
    lv_style_set_width(&bg,  32*2);
    

    lv_obj_t* window = lv_obj_create(lv_screen_active());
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
        snackbar_show("Out of memory", 500);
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
        snackbar_show("Out of memory", 500);
        return NULL;
    }

    lv_memcpy((void*)img_dsc->data,  (void*)picture_data,  32*24*3);

    return img_dsc;
}

static void anim_window_opa_completed_cd (lv_anim_t *a){
    lv_mem_monitor_t mem_monitor;
    lv_obj_t *obj = (lv_obj_t*)(a->var);

    lv_image_dsc_t* img_dsc = (lv_image_dsc_t*)lv_obj_get_style_bg_image_src(obj,  LV_STATE_DEFAULT);
    if(img_dsc != NULL) {
        vPortFree((void*)(img_dsc->data));
        vPortFree((void*)img_dsc);
    }else{
        log_info("lv_image_dsc_t* img_dsc == NULL\r\n");
    }

    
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





/******************************************** 拍照结果窗口 ********************************************/
/******************************************** 格式化SD卡对话框 ********************************************/

static void format_sdcard();
static void not_format_sdcard();
void show_format_SDcard_dialog() {
    confirm_dialog_show("Invalid File System",  "SD card lacks valid FAT. Format it?",  format_sdcard,  not_format_sdcard);
}

static void format_sdcard() {
    uint8_t work[FF_MAX_SS];
    FRESULT fr;

    log_info("确认格式化SD卡\r\n");

    fr = f_mkfs("1:",  NULL,  work,  FF_MAX_SS);
    if (fr == FR_OK) {
        log_info("格式化SD卡,成功!\r\n");
    } else {
        log_info("格式化SD卡,失败[%d]\r\n",  fr);
    }
}

static void not_format_sdcard() {
    log_info("取消格式化SD卡\r\n");
}

/******************************************** 格式化SD卡对话框 ********************************************/
/******************************************** 动画 ********************************************/



static void anim_x_cb(void * var, int32_t v)
{
    lv_obj_set_x(var,  v);
}

static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}

static void anim_scale_cb(void *obj, int32_t value)
{
    lv_obj_set_style_transform_scale(obj,  value,  LV_STATE_DEFAULT);
}

static void anim_opa_cb(void *obj, int32_t value)
{
    lv_obj_set_style_opa(obj,  value,  LV_STATE_DEFAULT);
}


/******************************************** 动画 ********************************************/