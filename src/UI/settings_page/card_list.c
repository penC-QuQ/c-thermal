#include "card_list.h"
#include "ui_theme.h"

static void btn_sw_cb(lv_event_t *e);
static void item_focus_event_cb(lv_event_t *e);
static void list_item_delete_cb(lv_event_t *e);
static void init_styles(void);
static bool is_mono_status_text(const char *text);
static void sync_focus_colors(lv_obj_t *btn);

#ifndef LV_ATTRIBUTE_MEM_ALIGN
#define LV_ATTRIBUTE_MEM_ALIGN
#endif

#ifndef LV_ATTRIBUTE_LARGE_CONST
#define LV_ATTRIBUTE_LARGE_CONST
#endif

static const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST uint8_t icon_chevron_left_map[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x39, 0x75, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0xfd, 0xe7, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x43, 0xfe, 0xd1, 0x19, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x4e, 0xff, 0xce, 0x13, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x55, 0xff, 0xc5, 0x0f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x56, 0xff, 0xb4, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x5e, 0xff, 0xac, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x5f, 0xff, 0xbf, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x54, 0xff, 0xc7, 0x13, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4b, 0xff, 0xcf, 0x17, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x42, 0xff, 0xe7, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x39, 0x75, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_chevron_left = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 14,
    .header.h = 14,
    .header.stride = 14,
    .data_size = sizeof(icon_chevron_left_map),
    .data = icon_chevron_left_map,
};

static lv_style_t style_item_focus;

typedef struct {
    lv_obj_t *sw;
    lv_obj_t *text_obj;
    lv_obj_t *status_text_obj;
    lv_obj_t *arrow_obj;
    lv_event_cb_t func_cb;
    bool is_header;
} list_item_data_t;

static void init_styles(void) {
    static bool inited = false;
    if (inited) return;

    lv_style_init(&style_item_focus);
    lv_style_set_outline_width(&style_item_focus, 0);
    lv_style_set_outline_opa(&style_item_focus, LV_OPA_TRANSP);
    lv_style_set_bg_color(&style_item_focus, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_bg_opa(&style_item_focus, UI_ACCENT_FOCUS_OPA);
    lv_style_set_border_color(&style_item_focus, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_border_width(&style_item_focus, 3);
    lv_style_set_border_side(&style_item_focus, LV_BORDER_SIDE_LEFT);
    lv_style_set_border_opa(&style_item_focus, LV_OPA_COVER);

    inited = true;
}

static bool is_mono_status_text(const char *text) {
    bool has_digit = false;
    if (!text || text[0] == '\0') return false;
    for (const char *p = text; *p != '\0'; p++) {
        char c = *p;
        if (c >= '0' && c <= '9') {
            has_digit = true;
        } else if (!(c == '.' || c == ':' || c == '%' || c == '-' || c == '+' || c == '/' || c == ' ' || c == 'H' || c == 'z')) {
            return false;
        }
    }
    return has_digit;
}

static void sync_focus_colors(lv_obj_t *btn) {
    list_item_data_t *data = (list_item_data_t *)lv_obj_get_user_data(btn);
    if (!data) return;

    bool focused = lv_obj_has_state(btn, LV_STATE_FOCUSED) || lv_obj_has_state(btn, LV_STATE_FOCUS_KEY);
    if (data->is_header) {
        lv_color_t fg = lv_color_hex(focused ? UI_COLOR_ACCENT : UI_COLOR_TEXT);
        if (data->text_obj) {
            lv_obj_set_style_text_color(data->text_obj, fg, 0);
        }
        if (data->arrow_obj) {
            lv_obj_set_style_image_recolor(data->arrow_obj, fg, 0);
        }
    } else {
        if (data->status_text_obj) {
            lv_obj_set_style_text_color(data->status_text_obj, lv_color_hex(focused ? UI_COLOR_ACCENT : UI_COLOR_TEXT_2), 0);
        }
        if (data->arrow_obj) {
            lv_obj_set_style_image_recolor(data->arrow_obj, lv_color_hex(focused ? UI_COLOR_ACCENT : UI_COLOR_TEXT_3), 0);
        }
    }
}

lv_obj_t *create_card(lv_obj_t *parent) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_size(card, LV_PCT(92), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(card, UI_RADIUS_CARD, 0); // 圆角半径
    lv_obj_set_style_bg_color(card, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(card, 0, 0); // 内部无间距
    lv_obj_set_style_pad_row(card, 0, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_shadow_width(card, 0, 0); // 无阴影（扁平化）
    lv_obj_set_scrollbar_mode(card, LV_SCROLLBAR_MODE_OFF);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_align(card, LV_ALIGN_CENTER);
    
    // 垂直布局放置列表项
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    return card;
}

lv_obj_t *create_page_header(lv_obj_t *parent, const char *title, const char *right_text, lv_event_cb_t back_cb) {
    init_styles();

    list_item_data_t *data = lv_malloc(sizeof(list_item_data_t));
    lv_memzero(data, sizeof(list_item_data_t));
    data->is_header = true;

    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, LV_PCT(94), 36);
    lv_obj_set_style_radius(btn, UI_RADIUS_ROW, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_outline_width(btn, 0, 0);
    lv_obj_set_style_pad_hor(btn, 12, 0);
    lv_obj_set_style_pad_ver(btn, 0, 0);
    lv_obj_add_style(btn, &style_item_focus, LV_STATE_FOCUSED);
    lv_obj_add_style(btn, &style_item_focus, LV_STATE_FOCUS_KEY);
    lv_obj_set_user_data(btn, data);
    lv_obj_add_event_cb(btn, list_item_delete_cb, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(btn, item_focus_event_cb, LV_EVENT_FOCUSED, NULL);
    lv_obj_add_event_cb(btn, item_focus_event_cb, LV_EVENT_DEFOCUSED, NULL);
    if (back_cb) {
        lv_obj_add_event_cb(btn, back_cb, LV_EVENT_CLICKED, NULL);
    }

    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(btn, 6, 0);

    lv_obj_t *arrow = lv_image_create(btn);
    lv_image_set_src(arrow, &icon_chevron_left);
    lv_obj_set_style_image_recolor(arrow, lv_color_hex(UI_COLOR_TEXT), 0);
    lv_obj_set_style_image_recolor_opa(arrow, LV_OPA_COVER, 0);

    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text(label, title ? title : "");
    lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), 0);
    lv_obj_set_flex_grow(label, 1);

    lv_obj_t *status = NULL;
    if (right_text) {
        status = lv_label_create(btn);
        lv_label_set_text(status, right_text);
        lv_obj_set_style_text_font(status, &ui_font_mono_14, 0);
        lv_obj_set_style_text_color(status, lv_color_hex(UI_COLOR_TEXT_3), 0);
    }

    data->arrow_obj = arrow;
    data->text_obj = label;
    data->status_text_obj = status;
    sync_focus_colors(btn);

    return btn;
}

lv_obj_t *create_section_header(lv_obj_t *parent, const char *title) {
    lv_obj_t *sec = lv_obj_create(parent);
    lv_obj_remove_style_all(sec);
    lv_obj_set_size(sec, LV_PCT(92), 22);
    lv_obj_set_style_pad_left(sec, 8, 0);
    lv_obj_set_flex_flow(sec, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sec, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(sec, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_group_remove_obj(sec);

    lv_obj_t *label = lv_label_create(sec);
    lv_label_set_text(label, title ? title : "");
    lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT_3), 0);
    return sec;
}

void section_header_set_text(lv_obj_t *sec, const char *title) {
    if (!sec || !title) return;
    lv_obj_t *label = lv_obj_get_child(sec, 0);
    if (label) {
        lv_label_set_text(label, title);
    }
}

lv_obj_t *create_list_item(lv_obj_t *parent, const char *text, const char *status_text, list_item_mode_t mode, lv_event_cb_t func_cb) {
    lv_obj_t *status = NULL;
    lv_obj_t *sw = NULL;
    lv_obj_t *arrow = NULL;

    init_styles();

    list_item_data_t *data = lv_malloc(sizeof(list_item_data_t));
    lv_memzero(data, sizeof(list_item_data_t));
    

    // 按钮作为列表项容器
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, LV_PCT(100), UI_ROW_HEIGHT);
    lv_obj_set_style_radius(btn, 0, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_outline_width(btn, 0, 0);
    lv_obj_set_style_pad_left(btn, 14, 0);
    lv_obj_set_style_pad_right(btn, 12, 0);
    lv_obj_set_style_pad_ver(btn, 0, 0);
    if (lv_obj_get_child_count(parent) > 1) {
        lv_obj_set_style_border_side(btn, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_border_color(btn, lv_color_hex(UI_COLOR_DIVIDER), 0);
        lv_obj_set_style_border_opa(btn, LV_OPA_COVER, 0);
    }
    lv_obj_add_style(btn, &style_item_focus, LV_STATE_FOCUSED);
    lv_obj_add_style(btn, &style_item_focus, LV_STATE_FOCUS_KEY);
    lv_obj_set_user_data(btn, data);
    lv_obj_add_event_cb(btn, list_item_delete_cb, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(btn, item_focus_event_cb, LV_EVENT_FOCUSED, NULL);
    lv_obj_add_event_cb(btn, item_focus_event_cb, LV_EVENT_DEFOCUSED, NULL);
    lv_obj_add_event_cb(btn, btn_sw_cb, LV_EVENT_CLICKED, NULL);
    if(mode == LIST_ITEM_MODE_ARROW || mode == LIST_ITEM_MODE_PLAIN) {
        lv_obj_add_event_cb(btn, func_cb, LV_EVENT_CLICKED, NULL);
    } else if(mode == LIST_ITEM_MODE_SWITCH) {
        lv_obj_add_event_cb(btn, func_cb, LV_EVENT_VALUE_CHANGED, NULL);
    }

    // 水平弹性布局
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(btn, 8, 0);

    // 左侧：图标+文字（此处略去图标，仅保留文字）
    lv_obj_t *left_cont = lv_obj_create(btn);
    lv_obj_set_size(left_cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(left_cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(left_cont, 0, 0);
    lv_obj_set_style_pad_all(left_cont, 0, 0);
    lv_obj_remove_flag(left_cont, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(left_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(left_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(left_cont, 12, 0);

    lv_obj_t *label = lv_label_create(left_cont);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_COLOR_TEXT), 0);

    // 右侧：状态文字 + 箭头 / 开关
    lv_obj_t *right_cont = lv_obj_create(btn);
    lv_obj_set_height(right_cont, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(right_cont, 1);
    lv_obj_set_style_bg_opa(right_cont, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(right_cont, 0, 0);
    lv_obj_set_style_pad_all(right_cont, 0, 0);
    lv_obj_remove_flag(right_cont, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(right_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(right_cont, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(right_cont, 8, 0);

    // 状态文本（如果提供）
    if (status_text) {
        status = lv_label_create(right_cont);
        lv_label_set_text(status, status_text);
        lv_obj_set_style_text_color(status, lv_color_hex(UI_COLOR_TEXT_2), 0);
        lv_obj_set_style_text_font(status, is_mono_status_text(status_text) ? &ui_font_mono_14 : LV_FONT_DEFAULT, 0);
    }

    // 开关
    if (mode == LIST_ITEM_MODE_SWITCH) {
        sw = lv_switch_create(right_cont);
        lv_obj_set_size(sw, 42, 22);
        lv_obj_set_style_bg_color(sw, lv_color_hex(UI_COLOR_SURFACE_2), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(sw, lv_color_hex(UI_COLOR_SURFACE_2), LV_PART_INDICATOR | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(sw, lv_color_hex(UI_COLOR_ACCENT), LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(sw, lv_color_hex(UI_COLOR_TEXT), LV_PART_KNOB | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_KNOB | LV_STATE_DEFAULT);
        lv_group_remove_obj(sw);
    }

    // 箭头（仅当没有开关且明确要求显示箭头时）
    if (mode == LIST_ITEM_MODE_ARROW) {
        LV_IMG_DECLARE(img_arrow_right);
        arrow = lv_img_create(right_cont);
        lv_img_set_src(arrow, &img_arrow_right);
        lv_obj_set_style_img_recolor(arrow, lv_color_hex(UI_COLOR_TEXT_3), 0);
        lv_obj_set_style_img_recolor_opa(arrow, LV_OPA_COVER, 0);
    }

    data->sw = sw;
    data->text_obj = label;
    data->status_text_obj = status;
    data->arrow_obj = arrow;
    sync_focus_colors(btn);

    return btn;
}

static void item_focus_event_cb(lv_event_t *e) {
    sync_focus_colors(lv_event_get_target_obj(e));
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

void list_item_set_text_color(lv_obj_t *list_item, lv_color_t color) {
    if (!list_item) return;
    list_item_data_t *data = (list_item_data_t*)lv_obj_get_user_data(list_item);
    if (!data || !data->text_obj) return;

    lv_obj_set_style_text_color(data->text_obj, color, 0);
}

void list_item_set_status_text(lv_obj_t *list_item, const char *status_text) {
    list_item_data_t *data = (list_item_data_t*)lv_obj_get_user_data(list_item);
    if(!data) return;
    
    lv_obj_t *status = data->status_text_obj;
    
    if(status == NULL) return;
    if(status_text == NULL) return;

    lv_obj_set_style_text_font(status, is_mono_status_text(status_text) ? &ui_font_mono_14 : LV_FONT_DEFAULT, 0);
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
