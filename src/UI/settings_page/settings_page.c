#include "lvgl.h"
#include "settings.h"
#include "bezier3.h"
#include "snackbar.h"
#include "date.h"
#include "time.h"
#include "MLX90640_API.h"
#include "thermal_page.h"



static void back_btn_event_cb(lv_event_t * e);
static void max_switch_event_handler(lv_event_t * e);
static void min_switch_event_handler(lv_event_t * e);
static void center_switch_event_handler(lv_event_t * e);
static void thermal_style_event_handler(lv_event_t *e);
static void fps_event_handler(lv_event_t *e);
static void date_btn_event_cb(lv_event_t *e);
static void time_btn_event_cb(lv_event_t *e);

static void anim_y_cb(void * var, int32_t v);



static lv_obj_t *settings_layer;
static lv_group_t *settings_layer_group;

void create_settings()
{
    lv_obj_t *div;
    lv_obj_t *sw;
    lv_obj_t *label;
    lv_obj_t *btn;
    lv_obj_t *dropdown;
    lv_obj_t *container;
    const char *list;

    settings_layer = lv_obj_create(NULL);
    div = lv_obj_create(settings_layer);
    lv_obj_set_flex_flow(div,  LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(div,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER,  LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_snap_y(div,  LV_SCROLL_SNAP_CENTER);
    lv_obj_set_size(div, 280, 240);
    lv_obj_align(div, LV_ALIGN_CENTER, 0, 0);

    settings_layer_group = lv_group_create();
    lv_group_set_default(settings_layer_group);

    btn = lv_button_create(div);
    label = lv_label_create(btn);
    lv_label_set_text(label,  "Back");
    lv_obj_add_event_cb(btn,  back_btn_event_cb,  LV_EVENT_CLICKED,  NULL);
    lv_group_add_obj(settings_layer_group,  btn);

    container = lv_obj_create(div);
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

    container = lv_obj_create(div);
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

    container = lv_obj_create(div);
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

    container = lv_obj_create(div);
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

    container = lv_obj_create(div);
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

    btn = lv_button_create(div);
    label = lv_label_create(btn);
    lv_label_set_text(label,  "Date");
    lv_obj_add_event_cb(btn,  date_btn_event_cb,  LV_EVENT_CLICKED,  NULL);
    lv_group_add_obj(settings_layer_group,  btn);

    btn = lv_button_create(div);
    label = lv_label_create(btn);
    lv_label_set_text(label,  "Time");
    lv_obj_add_event_cb(btn,  time_btn_event_cb,  LV_EVENT_CLICKED,  NULL);
    lv_group_add_obj(settings_layer_group,  btn);

    lv_screen_load_anim(settings_layer,  LV_SCR_LOAD_ANIM_NONE,  0,  0,  true);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,  settings_layer);
    lv_anim_set_values(&a,  -240,  0);
    lv_anim_set_duration(&a, 500);
    anim_path_bezier3_create(&a,  0,1024,0,1024);
    lv_anim_set_path_cb(&a,  anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a,  anim_y_cb);
    lv_anim_start(&a);
}

 static void delete_settings()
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

static void date_btn_event_cb(lv_event_t *e) {
    show_setting_date_window(settings_layer);
}

static void time_btn_event_cb(lv_event_t *e) {
    show_setting_time_window(settings_layer);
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


static void anim_y_cb(void * var, int32_t v)
{
    lv_obj_set_y(var,  v);
}

lv_group_t* get_settings_layer_group() {
    return settings_layer_group;
}

