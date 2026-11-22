#include "thermal_page.h"
#include "ui_theme.h"
#include "main.h"
#include "task_thermal.h"
#include "bezier3.h"
#include "gradient.h"
#include "menu.h"
#include "image.h"
#include "snackbar.h"
#include "photo_result_window.h"
#include "format_sdcard.h"
#include "status_bar.h"
#include "histogram_ui.h"
#include "i18n.h"

void create_task_thermal_UI();
void delete_task_thermal_UI();
static void create_pointer();
static void ext_draw_size_event_cb(lv_event_t * e);
static void screen_power_key_event_cb(lv_event_t * e);
static void screen_click_event_cb(lv_event_t * e);
static void take_photos();
static void thermal_refresh_event_cb(lv_event_t * e);
static void thermal_bg_draw_cb(lv_event_t * e);

static void anim_y_cb(void * var, int32_t v);




static lv_obj_t* thermal_layer;
static lv_group_t* thermal_layer_group = NULL;
static lv_obj_t * max = NULL;
static lv_obj_t* text_max;
static lv_obj_t * center = NULL;
static lv_obj_t* text_center;
static lv_obj_t * min = NULL;
static lv_obj_t* text_min;

#define THERMAL_UI_TEXT_INTERVAL_MS 200
//编辑模式下按下中键会先发 CLICKED、随后补发 LV_KEY_ENTER，用这个窗口吃掉第二次
#define CURVE_CLICK_SUPPRESS_MS 120

static uint32_t ui_text_tick = 0;
static uint32_t curve_collapse_tick = 0;
static int32_t bubble_w[3] = {0, 0, 0};
static uint8_t bubble_text_len[3] = {0, 0, 0};




void create_task_thermal_UI()
{
    ui_text_tick = 0;
    curve_collapse_tick = 0;
    
    //创建屏幕
    thermal_layer = lv_obj_create(NULL);
    lv_obj_null_on_delete(&thermal_layer);
    lv_obj_set_pos(thermal_layer,0,0);
    lv_obj_set_size(thermal_layer,320,240);
    lv_obj_set_style_bg_color(thermal_layer, lv_color_hex(UI_COLOR_BG), LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(thermal_layer, LV_OPA_TRANSP, LV_STATE_DEFAULT);
    lv_obj_remove_flag(thermal_layer, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SCROLL_WITH_ARROW);
    lv_obj_set_scrollbar_mode(thermal_layer, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(thermal_layer, thermal_bg_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(thermal_layer, screen_click_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(thermal_layer, screen_click_event_cb, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(thermal_layer, screen_power_key_event_cb, LV_EVENT_POWER_KEY_CLICKED, NULL);
    lv_obj_add_event_cb(thermal_layer, thermal_refresh_event_cb, LV_EVENT_REFRESH, NULL);

    status_bar_create();
    status_bar_set_visible(true);
    temperature_scale_create(thermal_layer);

    if(settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM) == SETTINGS_SWITCH_STATE_ON) {
        histogram_ui_create(thermal_layer);
    }

    create_pointer();

    if (thermal_layer_group == NULL) {
        thermal_layer_group = lv_group_create();
    }
    lv_group_add_obj(thermal_layer_group,  thermal_layer);
    extern lv_indev_t * indev;
    lv_indev_set_group(indev,  thermal_layer_group);
    lv_group_focus_obj(thermal_layer);
    lv_group_set_editing(thermal_layer_group,  true);
    
    lv_obj_set_y(thermal_layer, -240);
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

// 热图直接画进当前条带缓冲，屏幕本身不产生背景绘制任务
static void thermal_bg_draw_cb(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    if(layer->color_format != LV_COLOR_FORMAT_RGB565 || layer->draw_buf == NULL) return;

    lv_obj_t *scr = lv_event_get_target(e);
    lv_area_t sc;
    lv_obj_get_coords(scr, &sc);
    task_thermal_draw_layer(layer, &sc);
}





static lv_style_t style_line;
static lv_style_t text_style;
static lv_style_t text_bg;
LV_FONT_DECLARE(ui_font_mono_14);

typedef enum {
    POINTER_CENTER = 0,
    POINTER_MAX,
    POINTER_MIN,
} pointer_kind_t;

static const uint8_t icon_temp_up_map[10 * 10] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x90, 0x90, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x30, 0xff, 0xff, 0x30, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xc0, 0xff, 0xff, 0xc0, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x50, 0xff, 0xff, 0xff, 0xff, 0x50, 0x00, 0x00,
    0x00, 0x00, 0xd0, 0xff, 0xff, 0xff, 0xff, 0xd0, 0x00, 0x00,
    0x00, 0x60, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x60, 0x00,
    0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xe0, 0x00,
    0x60, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x60,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_temp_up = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 10,
    .header.h = 10,
    .header.stride = 10,
    .data_size = sizeof(icon_temp_up_map),
    .data = icon_temp_up_map,
};

static const uint8_t icon_temp_down_map[10 * 10] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x60, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x60,
    0x00, 0xe0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xe0, 0x00,
    0x00, 0x60, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x60, 0x00,
    0x00, 0x00, 0xd0, 0xff, 0xff, 0xff, 0xff, 0xd0, 0x00, 0x00,
    0x00, 0x00, 0x50, 0xff, 0xff, 0xff, 0xff, 0x50, 0x00, 0x00,
    0x00, 0x00, 0x00, 0xc0, 0xff, 0xff, 0xc0, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x30, 0xff, 0xff, 0x30, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x90, 0x90, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_temp_down = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 10,
    .header.h = 10,
    .header.stride = 10,
    .data_size = sizeof(icon_temp_down_map),
    .data = icon_temp_down_map,
};

static void init_pointer_style();
static void _create_pointer(lv_obj_t** pointer_obj, lv_obj_t** pointer_text_label, pointer_kind_t kind);

static void create_pointer()
{
    init_pointer_style();

    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX) == SETTINGS_SWITCH_STATE_ON) {
        _create_pointer(&max, &text_max, POINTER_MAX);
    }
    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN) == SETTINGS_SWITCH_STATE_ON) {
        _create_pointer(&min, &text_min, POINTER_MIN);
    }
    if((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER) == SETTINGS_SWITCH_STATE_ON) {
        _create_pointer(&center, &text_center, POINTER_CENTER);
    }    
}

static void init_pointer_style() {
    static bool styles_initialized = false;

    if (styles_initialized)return;

    //十字准星样式
    lv_style_init(&style_line);
    lv_style_set_line_width(&style_line, 2);
    lv_style_set_line_color(&style_line, lv_color_hex(0xFFFFFF));
    lv_style_set_line_rounded(&style_line, true);

    //文字背景样式
    lv_style_init(&text_bg);
    lv_style_set_bg_color(&text_bg, lv_color_hex(0x000000));
    lv_style_set_bg_opa(&text_bg, 150);
    lv_style_set_border_width(&text_bg, 0);
    lv_style_set_shadow_width(&text_bg, 0);
    lv_style_set_radius(&text_bg, UI_RADIUS_CHIP);
    lv_style_set_pad_ver(&text_bg, 0);
    lv_style_set_pad_hor(&text_bg, 5);
    lv_style_set_pad_column(&text_bg, 3);
    lv_style_set_height(&text_bg, 18);
    lv_style_set_width(&text_bg, LV_SIZE_CONTENT);

    //文字样式
    lv_style_init(&text_style);
    lv_style_set_text_color(&text_style, lv_color_hex(UI_COLOR_TEXT));
    lv_style_set_text_font(&text_style, &ui_font_mono_14);

    styles_initialized = true;
}

static void thermal_refresh_event_cb(lv_event_t * e) {
    (void)e;
    if ((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX) == SETTINGS_SWITCH_STATE_ON) {
        if (max == NULL) _create_pointer(&max, &text_max, POINTER_MAX);
    } else {
        if (max != NULL) {
            lv_obj_delete(max);
            max = NULL;
            text_max = NULL;
        }
    }
    if ((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN) == SETTINGS_SWITCH_STATE_ON) {
        if (min == NULL) _create_pointer(&min, &text_min, POINTER_MIN);
    } else {
        if (min != NULL) {
            lv_obj_delete(min);
            min = NULL;
            text_min = NULL;
        }
    }
    if ((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER) == SETTINGS_SWITCH_STATE_ON) {
        if (center == NULL) _create_pointer(&center, &text_center, POINTER_CENTER);
    } else {
        if (center != NULL) {
            lv_obj_delete(center);
            center = NULL;
            text_center = NULL;
        }
    }
    if ((settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM) == SETTINGS_SWITCH_STATE_ON) {
        histogram_ui_create(thermal_layer);
    } else {
        histogram_ui_destroy();
    }
    status_bar_refresh_text();
}

static void _create_pointer(lv_obj_t** pointer_obj, lv_obj_t** pointer_text_label, pointer_kind_t kind) {
    bubble_w[kind] = 0;
    bubble_text_len[kind] = 0;
    *pointer_obj = lv_obj_create(thermal_layer);
    lv_obj_null_on_delete(pointer_obj);
    lv_obj_remove_style_all(*pointer_obj);
    lv_obj_remove_flag(*pointer_obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(*pointer_obj, 1, 1);
    lv_obj_set_pos(*pointer_obj, 0, 0);
    lv_obj_add_flag(*pointer_obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_add_event_cb(*pointer_obj, ext_draw_size_event_cb, LV_EVENT_REFR_EXT_DRAW_SIZE, NULL);
    lv_obj_refresh_ext_draw_size(*pointer_obj);

    if (kind == POINTER_CENTER) {
        static lv_point_precise_t line1_points[] = {
            {0, 7},
            {14, 7}
        };
        static lv_point_precise_t line2_points[] = {
            {7, 0},
            {7, 14}
        };
        lv_obj_t * line1 = lv_line_create(*pointer_obj);
        lv_obj_t * line2 = lv_line_create(*pointer_obj);
        lv_line_set_points(line1, line1_points, 2);
        lv_line_set_points(line2, line2_points, 2);
        lv_obj_set_pos(line1, -7, -7);
        lv_obj_set_pos(line2, -7, -7);
        lv_obj_add_style(line1, &style_line, 0);
        lv_obj_add_style(line2, &style_line, 0);
    } else {
        lv_color_t c = lv_color_hex((kind == POINTER_MAX) ? UI_COLOR_HOT : UI_COLOR_COLD);
        lv_obj_t * dot = lv_obj_create(*pointer_obj);
        lv_obj_remove_style_all(dot);
        lv_obj_remove_flag(dot, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(dot, 12, 12);
        lv_obj_set_pos(dot, -6, -6);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(dot, 2, 0);
        lv_obj_set_style_border_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(dot, c, 0);
        lv_obj_set_style_bg_color(dot, c, 0);
        lv_obj_set_style_bg_opa(dot, 45, 0);
    }

    lv_obj_t * bg1 = lv_obj_create(*pointer_obj);
    lv_obj_remove_style_all(bg1);
    lv_obj_remove_flag(bg1, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scrollbar_mode(bg1, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_style(bg1, &text_bg, LV_STATE_DEFAULT);
    lv_obj_set_layout(bg1, LV_LAYOUT_FLEX);
    lv_obj_set_flex_flow(bg1, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bg1, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    if (kind != POINTER_CENTER) {
        lv_color_t c = lv_color_hex((kind == POINTER_MAX) ? UI_COLOR_HOT : UI_COLOR_COLD);
        lv_obj_t * tri = lv_image_create(bg1);
        lv_image_set_src(tri, (kind == POINTER_MAX) ? &icon_temp_up : &icon_temp_down);
        lv_obj_set_style_image_recolor(tri, c, 0);
        lv_obj_set_style_image_recolor_opa(tri, LV_OPA_COVER, 0);
    }

    *pointer_text_label = lv_label_create(bg1);
    lv_obj_add_style(*pointer_text_label, &text_style, LV_STATE_DEFAULT);
    lv_label_set_text(*pointer_text_label, "0.0");

    if (kind == POINTER_CENTER) {
        lv_obj_set_pos(bg1, 8, 6);
        lv_obj_set_pos(*pointer_obj, 160, 120);
    } else {
        lv_obj_set_pos(bg1, 9, -9);
    }
}

static void update_ext_pointer(lv_obj_t * pointer, lv_obj_t * label, pointer_kind_t kind, int32_t raw_x, int32_t raw_y, float value, bool refresh_text) {
    int32_t px = raw_x + 5;
    int32_t py = raw_y + 5;
    int32_t bg_w;
    int32_t bx;
    int32_t by;
    lv_obj_t * bg = lv_obj_get_parent(label);

    if (refresh_text) {
        char string[16];
        int len = snprintf(string, sizeof(string), "%.1f", value);
        lv_label_set_text(label, string);
        //等宽字体下气泡宽度只随字符数变化，仅在字符数改变时重新布局
        if (bubble_w[kind] == 0 || len != bubble_text_len[kind]) {
            lv_obj_update_layout(bg);
            bubble_w[kind] = lv_obj_get_width(bg);
            bubble_text_len[kind] = (uint8_t)len;
        }
    }

    if (bubble_w[kind] == 0) {
        lv_obj_update_layout(bg);
        bubble_w[kind] = lv_obj_get_width(bg);
    }
    bg_w = bubble_w[kind];

    bx = (px > 220) ? (-bg_w - 8) : 9;
    if (px > 220 && px + bx + bg_w > 270) {
        bx = 270 - px - bg_w;
    }
    by = (py > 205) ? -22 : ((py < 10) ? 2 : -9);
    lv_obj_set_pos(bg, bx, by);
    lv_obj_set_pos(pointer, px, py);
}

void updata_task_thermal_UI(temp_pos_t temp_pos, temp_t temp)
{
    uint32_t now = lv_tick_get();
    bool refresh_text;

    //更新UI
    lv_lock();

    //页面切换时热成像任务可能刚好收尾到这一帧，不能再操作已随旧页面释放的控件
    if (task_thermal_is_suspended()) {
        lv_unlock();
        return;
    }

    task_thermal_commit_frame();

    //温度文本与温度条按 5 Hz 刷新，指针位置保持逐帧更新
    refresh_text = (uint32_t)(now - ui_text_tick) >= THERMAL_UI_TEXT_INTERVAL_MS;
    if (refresh_text) {
        ui_text_tick = now;
    }

    if(max != NULL && (settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX) == SETTINGS_SWITCH_STATE_ON){
        update_ext_pointer(max, text_max, POINTER_MAX, temp_pos.max_x, temp_pos.max_y, temp.max, refresh_text);
    }
    if(min != NULL && (settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN) == SETTINGS_SWITCH_STATE_ON){
        update_ext_pointer(min, text_min, POINTER_MIN, temp_pos.min_x, temp_pos.min_y, temp.min, refresh_text);
    }
    if(center != NULL && (settings_switch_state_t)settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER) == SETTINGS_SWITCH_STATE_ON){
        lv_obj_set_pos(center, 160, 120);
        if (refresh_text) {
            char string[16];
            snprintf(string, sizeof(string), "%.1f", temp.center);
            lv_label_set_text(text_center, string);
        }
    }

    if (refresh_text) {
        temperature_scale_update(temperature_get_last_temp());
    }

    //直方图 UI 关闭时完全不计算，避免无谓开销
    if (histogram_ui_is_active()) {
        histogram_t histogram = {0};
        histogram_compute_range(&histogram, mlx90640To, sizeof(mlx90640To)/sizeof(float), temp.min, temp.max);
        histogram_ui_update(&histogram);
    }
    
    lv_obj_invalidate(thermal_layer);


    lv_unlock();
}

static void ext_draw_size_event_cb(lv_event_t * e)
{
    
    lv_event_set_ext_draw_size(e, 110);
}

static void screen_click_event_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);

    if(code == LV_EVENT_CLICKED) {
        if(temperature_scale_is_expanded()) {
            temperature_scale_set_expanded(false);
            curve_collapse_tick = lv_tick_get();
            return;
        }
        create_menu();
        return;
    }

    if(code != LV_EVENT_KEY) {
        log_warning("未定义事件[%d]\r\n",  code);
        return;
    }

    lv_key_t key = lv_event_get_key(e);
    if(temperature_scale_handle_key(key)) return;

    if(key == LV_KEY_ENTER) {
        if(temperature_scale_is_expanded()) {
            temperature_scale_set_expanded(false);
            curve_collapse_tick = lv_tick_get();
            return;
        }
        if((uint32_t)(lv_tick_get() - curve_collapse_tick) < CURVE_CLICK_SUPPRESS_MS) return;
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

    snprintf(path_buffer,  size,  "IMG_20%02d_%02d_%02d_%02d%02d%02d.bmp",  time.year, time.month, time.day, time.hour, time.min, time.sec);

    while(1) {
        fr = f_stat(path_buffer, &fno);
        if(fr == FR_NO_FILE) return;

        if(fr != FR_OK) {
            log_error("generate_unique_filename [%d]\r\n", fr);
            return;
        }

        snprintf(path_buffer,  size,  "IMG_20%02d_%02d_%02d_%02d%02d%02d_%d.bmp",  time.year, time.month, time.day, time.hour, time.min, time.sec, cnt);
        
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
        snackbar_show(i18n_get(I18N_STR_NO_SD_CARD), 500);
        return;
    } else if (fr != FR_OK) {
        log_info("保存图片错误[%d]\r\n",  fr);
        char buffer[48];
        snprintf(buffer, sizeof(buffer), i18n_get(I18N_STR_ERR_SAVE_IMAGE_FMT), fr);
        snackbar_show(buffer,  500);
        return;
    }

    show_photo_result_window(origin,  0);
}




__attribute__((unused)) static void anim_thermal_y_cb(void *obj, int32_t y)
{
    lv_obj_set_y(obj,  y);
}

static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}

lv_obj_t* get_thermal_layer() {
    return thermal_layer;
}

lv_group_t* get_thermal_layer_group() {
    return thermal_layer_group;
}
