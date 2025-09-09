#include "Apps.h"
#include "MLX90640_API.h"
#include "colour.h"
#include "scale.h"
#include "temperature.h"
#include "FreeRTOS.h"
#include "task.h"

int32_t x(uint32_t index, float scale_factor);
int32_t y(uint32_t index, float scale_factor);
static void ext_draw_size_event_cb(lv_event_t * e);
void task_thermal_UI();
void screen_key_event_cb(lv_event_t * e);
static void scroll_event_cb(lv_event_t * e);

extern TaskHandle_t task_thermal_handle;


lv_obj_t * img;
lv_obj_t * max;
lv_obj_t* text1;
int32_t max_x,max_y;

uint16_t  img_8bit[768]={0};
uint8_t img_rgb_24bit[2304];
const float scale_factor = 10;

float emissivity = 0.95; 
float tr; 
 uint16_t *eeMLX90640;  
uint16_t mlx90640Frame[834];  
paramsMLX90640 mlx90640; 
float mlx90640To[768];   //MLX90640温度数据缓冲区
temp_t temp;
temp_pos_t temp_pos;

int status; 
uint16_t amplification_img_data[24*10][32*10];

lv_image_dsc_t thermal_img = {
    .header.cf = LV_COLOR_FORMAT_RGB565,
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.w = 32*10,
    .header.h = 24*10,
    .data_size = 32*10*24*10*2,
    .data = (const uint8_t*)amplification_img_data,
};



void task_thermal(){
    eeMLX90640 = (uint16_t*)pvPortMalloc(832*2);
    status = MLX90640_DumpEE (0x66, eeMLX90640);   
    status = MLX90640_ExtractParameters(eeMLX90640, &mlx90640); 
    vPortFree(eeMLX90640);
    MLX90640_SetRefreshRate(0x66,0x04);
    
    task_thermal_UI();
    while(1){
        status = MLX90640_GetFrameData (0x66, mlx90640Frame);   
        tr = MLX90640_GetTa(mlx90640Frame, &mlx90640) - 8;

        MLX90640_CalculateTo(mlx90640Frame, &mlx90640, emissivity, tr, mlx90640To);
    
        temp = temperature_get(mlx90640To,  768);

        //转换为8位灰度图像（同时进行坐标反转处理）
        float k = ((1<<16) - 1)/(temp.max-temp.min);
        for(uint32_t i=0; i<768; i++){
            img_8bit[i/32*32 + (31 - i%32)] = (mlx90640To[i]-temp.min)*k;
        }

        Map_Gradient_Ramp(img_8bit,img_rgb_24bit);
        Scale_BilinearInterpolation(img_rgb_24bit,  32,  24,  amplification_img_data,  scale_factor);

        temp_pos = temperature_get_pos(amplification_img_data);

        //更新UI
        lv_lock();
        lv_obj_set_pos(max,  temp_pos.max_x,  temp_pos.max_y);
        char string[20];
        sprintf(string,"Max: %0.2f",  temp.max);
        lv_label_set_text(text1,  string);
        lv_image_set_src(img, &thermal_img);
        lv_unlock();

        //printf("max:%0.2f,min:%0.2f\r\n",max,min);
        
        

        vTaskDelay(20);
    }
}

void task_thermal_UI(){
    lv_lock();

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
    lv_obj_t* screen = lv_obj_create(NULL);
    lv_obj_set_pos(screen,0,0);
    lv_obj_set_size(screen,320,240);
    lv_obj_set_scrollbar_mode(screen, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(screen, screen_key_event_cb, LV_EVENT_KEY, NULL);

    //热成像图
    img = lv_image_create(screen);
    lv_image_set_src(img, &thermal_img);
    lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);

    //max指针
    max = lv_obj_create(screen);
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
    




    static lv_group_t* group;
    group = lv_group_create();
    lv_group_add_obj(group,  screen);
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  group);
    

    lv_screen_load(screen);
    
    lv_unlock();
}



int32_t x(uint32_t index, float scale_factor) 
{
    return (index%32)*scale_factor;
}

int32_t y(uint32_t index, float scale_factor) 
{
    return index/32*scale_factor;
}


static void ext_draw_size_event_cb(lv_event_t * e)
{
    
    lv_event_set_ext_draw_size(e, 12); /* 设置 widget 周围 30px 的额外绘制区域 */
}




lv_obj_t * menu_layer = NULL;

void show_menu()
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
    lv_obj_set_width(btn, lv_pct(30));
    lv_obj_t * label = lv_label_create(btn);
    lv_label_set_text(label,  "Setting");
    lv_group_add_obj(group,  btn);

    btn = lv_button_create(menu_layer);
    lv_obj_set_width(btn, lv_pct(30));
    label = lv_label_create(btn);
    lv_label_set_text(label,  "Thermal");
    lv_group_add_obj(group,  btn);

    btn = lv_button_create(menu_layer);
    lv_obj_set_width(btn, lv_pct(30));
    label = lv_label_create(btn);
    lv_label_set_text(label,  "QwQ");
    lv_group_add_obj(group,  btn);

    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  group);

    lv_obj_send_event(menu_layer, LV_EVENT_SCROLL, NULL);
    
    /*确保第一个按钮位于容器中心*/
    lv_obj_scroll_to_view(lv_obj_get_child(menu_layer, 0), LV_ANIM_OFF);
}


void screen_key_event_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_key_t key;

    if(code == LV_EVENT_KEY){
        key = (lv_key_t)lv_indev_get_key(lv_indev_active());
        if(key == LV_KEY_ENTER){
            show_menu();
            vTaskSuspend(task_thermal_handle);
        }else{
            log_warning("未定义按键[%d]\r\n",  key);
        }
    }else{
        log_warning("未定义事件[%d]\r\n",  code);
    }
}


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
            /*使用勾股定理计算x坐标：x² + y² = r²，所以x = sqrt(r² - y²)*/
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