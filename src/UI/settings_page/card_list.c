#include "card_list.h"

static void btn_sw_cb(lv_event_t *e);
static void list_item_delete_cb(lv_event_t *e);

typedef struct {
    lv_obj_t *sw;
    lv_obj_t *text_obj;
    lv_obj_t *status_text_obj;
    lv_event_cb_t func_cb;
} list_item_data_t;

lv_obj_t *create_card(lv_obj_t *parent) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_size(card, LV_PCT(85), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(card, 16, 0); // 圆角半径
    lv_obj_set_style_bg_color(card, lv_color_hex(0xFFFFFF), 0); // 白色背景
    lv_obj_set_style_pad_all(card, 5, 0); // 内部无间距
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_shadow_width(card, 0, 0); // 无阴影（扁平化）
    lv_obj_set_align(card, LV_ALIGN_CENTER);
    
    // 垂直布局放置列表项
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    return card;
}

lv_obj_t *create_list_item(lv_obj_t *parent, const char *text, const char *status_text, list_item_mode_t mode, lv_event_cb_t func_cb) {
    lv_obj_t *status = NULL;
    lv_obj_t *sw = NULL;

    list_item_data_t *data = lv_malloc(sizeof(list_item_data_t));
    lv_memzero(data, sizeof(list_item_data_t));
    

    // 按钮作为列表项容器
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, LV_PCT(100), 56);
    lv_obj_set_style_radius(btn, 12, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_pad_hor(btn, 16, 0);
    lv_obj_set_user_data(btn, data);
    lv_obj_add_event_cb(btn, list_item_delete_cb, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(btn, btn_sw_cb, LV_EVENT_CLICKED, NULL);
    if(mode == LIST_ITEM_MODE_ARROW || mode == LIST_ITEM_MODE_PLAIN) {
        lv_obj_add_event_cb(btn, func_cb, LV_EVENT_CLICKED, NULL);
    } else if(mode == LIST_ITEM_MODE_SWITCH) {
        lv_obj_add_event_cb(btn, func_cb, LV_EVENT_VALUE_CHANGED, NULL);
    }

    // 水平弹性布局
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(btn, 12, 0);

    // 左侧：图标+文字（此处略去图标，仅保留文字）
    lv_obj_t *left_cont = lv_obj_create(btn);
    lv_obj_set_size(left_cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(left_cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(left_cont, 0, 0);
    lv_obj_set_flex_flow(left_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(left_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(left_cont, 12, 0);

    lv_obj_t *label = lv_label_create(left_cont);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(0x333333), 0);

    // 右侧：状态文字 + 箭头 / 开关
    lv_obj_t *right_cont = lv_obj_create(btn);
    lv_obj_set_height(right_cont, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(right_cont, 1);
    lv_obj_set_style_bg_opa(right_cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(right_cont, 0, 0);
    lv_obj_set_flex_flow(right_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(right_cont, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(right_cont, 8, 0);

    // 状态文本（如果提供）
    if (status_text) {
        status = lv_label_create(right_cont);
        lv_label_set_text(status, status_text);
        lv_obj_set_style_text_color(status, lv_color_hex(0x999999), 0);
        lv_obj_set_style_text_font(status, LV_FONT_DEFAULT, 0);
    }

    // 开关
    if (mode == LIST_ITEM_MODE_SWITCH) {
        sw = lv_switch_create(right_cont);
        lv_obj_set_size(sw, 42, 22);
        lv_group_remove_obj(sw);
    }

    // 箭头（仅当没有开关且明确要求显示箭头时）
    if (mode == LIST_ITEM_MODE_ARROW) {
        LV_IMG_DECLARE(img_arrow_right);
        lv_obj_t *arrow = lv_img_create(right_cont);
        lv_img_set_src(arrow, &img_arrow_right);
        lv_obj_set_style_img_recolor(arrow, lv_color_hex(0xCCCCCC), 0);
        lv_obj_set_style_img_recolor_opa(arrow, LV_OPA_COVER, 0);
    }

    data->sw = sw;
    data->text_obj = label;
    data->status_text_obj = status;

    return btn;
}

static void btn_sw_cb(lv_event_t *e) {
    lv_obj_t *btn =  lv_event_get_target_obj(e);
    list_item_data_t *data = (list_item_data_t*)lv_obj_get_user_data(btn);
    lv_event_code_t code = lv_event_get_code(e);

    if(code != LV_EVENT_CLICKED) return;

    if(data->sw != NULL) {
        bool state = lv_obj_has_state(data->sw, LV_STATE_CHECKED);
        lv_obj_set_state(data->sw, LV_STATE_CHECKED, !state);
        lv_obj_send_event(btn, LV_EVENT_VALUE_CHANGED, NULL);
    }

}

static void list_item_delete_cb(lv_event_t *e) {
    lv_obj_t *list_item = lv_event_get_target_obj(e);
    list_item_data_t *data = (list_item_data_t*)lv_obj_get_user_data(list_item);

    lv_free((void*)data);
}


void list_item_set_text(lv_obj_t *list_item, const char *text) {
    if (!list_item || !text) return;
    list_item_data_t *data = (list_item_data_t*)lv_obj_get_user_data(list_item);
    if (!data || !data->text_obj) return;

    lv_label_set_text(data->text_obj, text);
}

void list_item_set_status_text(lv_obj_t *list_item, const char *status_text) {
    list_item_data_t *data = (list_item_data_t*)lv_obj_get_user_data(list_item);
    if(!data) return;
    
    lv_obj_t *status = data->status_text_obj;
    
    if(status == NULL) return;
    if(status_text == NULL) return;

    lv_label_set_text(status, status_text);
}

/**
 * 获取列表项内的开关对象
 */
static lv_obj_t *list_item_get_switch(lv_obj_t *list_item) {
    list_item_data_t *data = (list_item_data_t*)lv_obj_get_user_data(list_item);

    return data->sw;
}

/**
 * 设置列表项开关的开启/关闭状态
 */
void list_item_set_switch_state(lv_obj_t *list_item, bool state) {
    lv_obj_t *sw = list_item_get_switch(list_item);
    if (sw == NULL) return;
    if(state) {
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    } else {
        lv_obj_remove_state(sw, LV_STATE_CHECKED);
    }
}

bool list_item_get_switch_state(lv_obj_t *list_item) {
    list_item_data_t *data = (list_item_data_t*)lv_obj_get_user_data(list_item);
    return lv_obj_has_state(data->sw, LV_STATE_CHECKED);
}

// 页面创建完成后调用：把当前焦点项立刻滚入视野，避免首帧视图与焦点不一致
void list_item_sync_focus_view(lv_group_t *group) {
    if(group == NULL) return;

    lv_obj_t *focused = lv_group_get_focused(group);
    if(focused == NULL) return;

    lv_obj_scroll_to_view_recursive(focused, LV_ANIM_OFF);
}
