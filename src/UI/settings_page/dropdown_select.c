#include "dropdown_select.h"
#include "bezier3.h"
#include "i18n.h"
#include "ui_theme.h"
#include "string.h"

static void init_styles();
static void item_click_cb(lv_event_t *e);
static void overlay_click_cb(lv_event_t *e);
static void root_delete_cb(lv_event_t *e);
static void anim_y_cb(void *var, int32_t v);
static bool is_numeric_text(const char *text);

#ifndef LV_ATTRIBUTE_MEM_ALIGN
#define LV_ATTRIBUTE_MEM_ALIGN
#endif

#ifndef LV_ATTRIBUTE_LARGE_CONST
#define LV_ATTRIBUTE_LARGE_CONST
#endif

static const LV_ATTRIBUTE_MEM_ALIGN LV_ATTRIBUTE_LARGE_CONST uint8_t icon_check_map[] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x37, 0x1d, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x51, 0xff, 0x91, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x44, 0xfe, 0xde, 0x20, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x37, 0xf6, 0xe9, 0x27, 0x00, 0x00,
    0x00, 0x2c, 0x55, 0x00, 0x00, 0x00, 0x00, 0x2b, 0xec, 0xf2, 0x32, 0x00, 0x00, 0x00,
    0x00, 0x90, 0xff, 0x67, 0x00, 0x00, 0x20, 0xe2, 0xfb, 0x3f, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x12, 0xc0, 0xff, 0x59, 0x11, 0xd8, 0xff, 0x4d, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x0d, 0xcb, 0xff, 0xda, 0xff, 0x5d, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x15, 0xce, 0xff, 0x6b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x3c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const lv_image_dsc_t icon_check = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_A8,
    .header.flags = 0,
    .header.w = 14,
    .header.h = 14,
    .header.stride = 14,
    .data_size = sizeof(icon_check_map),
    .data = icon_check_map,
};

static lv_obj_t *root;
static lv_group_t *group;
static lv_group_t *last_group;
static dropdown_select_cb_t select_callback;

static lv_style_t style_overlay;
static lv_style_t style_window;
__attribute__((unused)) static lv_style_t style_title;
static lv_style_t style_item;
static lv_style_t style_item_focus;

/**
 * 关闭下拉选择窗口
 */
static void close_dropdown(void) {
    extern lv_indev_t *indev;
    lv_indev_set_group(indev, last_group);
    lv_group_delete(group);
    lv_obj_delete(root);
}

static bool is_numeric_text(const char *text) {
    bool has_digit = false;
    if (!text || text[0] == '\0') return false;
    for (const char *p = text; *p != '\0'; p++) {
        char c = *p;
        if (c >= '0' && c <= '9') {
            has_digit = true;
        } else if (c != '.' && c != '-' && c != '+') {
            return false;
        }
    }
    return has_digit;
}

void dropdown_select_show(lv_obj_t *parent, const char *options, uint32_t selected, dropdown_select_cb_t on_select) {
    if (root != NULL) return;

    init_styles();
    select_callback = on_select;

    /* 保存当前编码器组，创建新组 */
    group = lv_group_create();
    lv_group_set_default(group);
    extern lv_indev_t *indev;
    last_group = lv_indev_get_group(indev);
    lv_indev_set_group(indev, group);

    /* 半透明遮罩层，创建于 lv_layer_top */
    root = lv_obj_create(lv_layer_top());
    lv_obj_null_on_delete(&root);
    lv_obj_remove_style_all(root);
    lv_obj_add_style(root, &style_overlay, LV_STATE_DEFAULT);
    lv_obj_add_event_cb(root, root_delete_cb, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(root, overlay_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_scrollbar_mode(root, LV_SCROLLBAR_MODE_OFF);

    /* 窗口容器 */
    lv_obj_t *window = lv_obj_create(root);
    lv_obj_add_style(window, &style_window, LV_STATE_DEFAULT);
    lv_obj_set_size(window, 136, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(window, 224, LV_STATE_DEFAULT);
    lv_obj_set_flex_flow(window, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(window, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollbar_mode(window, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_y(window, LV_SCROLL_SNAP_NONE);

    /* 逐项解析 options（以 '\n' 分隔）并创建按钮 */
    /* 先拷贝一份 options，因为我们需要 strtok */
    size_t opts_len = strlen(options);
    char *opts_buf = lv_malloc(opts_len + 1);
    lv_memcpy(opts_buf, options, opts_len + 1);

    uint32_t idx = 0;
    lv_obj_t *btn_selected = NULL;
    char *token = opts_buf;
    while (token && *token) {
        /* 找到下一个 '\n' */
        char *next = strchr(token, '\n');
        if (next) {
            *next = '\0';
        }

        /* 创建选项按钮 */
        lv_obj_t *btn = lv_btn_create(window);
        lv_obj_set_size(btn, lv_pct(100), 30);
        lv_obj_add_style(btn, &style_item, LV_STATE_DEFAULT);
        lv_obj_add_style(btn, &style_item_focus, LV_STATE_FOCUSED);
        lv_obj_add_style(btn, &style_item_focus, LV_STATE_FOCUS_KEY);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        /* 存储索引到 user_data */
        lv_obj_set_user_data(btn, (void *)(uintptr_t)idx);
        lv_obj_add_event_cb(btn, item_click_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, token);
        lv_obj_set_style_text_font(lbl, is_numeric_text(token) ? &ui_font_mono_14 : LV_FONT_DEFAULT, 0);

        if (idx == selected) {
            btn_selected = btn;
            lv_obj_t *ck = lv_image_create(btn);
            lv_image_set_src(ck, &icon_check);
            lv_obj_set_style_image_recolor(ck, lv_color_hex(UI_COLOR_ACCENT), 0);
            lv_obj_set_style_image_recolor_opa(ck, LV_OPA_COVER, 0);
        }

        idx++;
        token = next ? (next + 1) : NULL;
    }

    lv_free(opts_buf);

    int32_t panel_h = (int32_t)(idx * 30U + 10U);
    if (panel_h > 224) panel_h = 224;
    int32_t target_y = (240 - panel_h) / 2;
    if (parent != NULL) {
        lv_area_t area;
        lv_obj_get_coords(parent, &area);
        target_y = area.y2 + 2;
        if (target_y + panel_h > 234) {
            target_y = 234 - panel_h;
        }
        if (target_y < 6) {
            target_y = 6;
        }
    }
    lv_obj_set_pos(window, 168, target_y);
    lv_obj_update_layout(window);

    if (btn_selected != NULL) {
        lv_group_focus_obj(btn_selected);
        lv_obj_scroll_to_view_recursive(btn_selected, LV_ANIM_OFF);
    }

    /* 弹出动画 */
    int32_t start_y = target_y + 36;
    if (start_y > 240) start_y = 240;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, window);
    lv_anim_set_values(&a, start_y, target_y);
    lv_anim_set_duration(&a, 240);
    anim_path_bezier3_create(&a, 0, 1600, 300, 1024);
    lv_anim_set_path_cb(&a, anim_path_bezier3_cb);
    lv_anim_set_exec_cb(&a, anim_y_cb);
    lv_anim_start(&a);
}

static void init_styles() {
    static bool inited = false;
    if (inited) return;

    /* 遮罩层 */
    lv_style_init(&style_overlay);
    lv_style_set_bg_color(&style_overlay, lv_color_hex(0x000000));
    lv_style_set_bg_opa(&style_overlay, LV_OPA_40);
    lv_style_set_size(&style_overlay, lv_pct(100), lv_pct(100));

    /* 窗口 */
    lv_style_init(&style_window);
    lv_style_set_radius(&style_window, UI_RADIUS_ROW);
    lv_style_set_bg_color(&style_window, lv_color_hex(UI_COLOR_SURFACE_2));
    lv_style_set_bg_opa(&style_window, LV_OPA_COVER);
    lv_style_set_border_width(&style_window, 1);
    lv_style_set_border_color(&style_window, lv_color_hex(UI_COLOR_DIVIDER));
    lv_style_set_border_opa(&style_window, LV_OPA_COVER);
    lv_style_set_pad_ver(&style_window, 4);
    lv_style_set_pad_hor(&style_window, 0);
    lv_style_set_pad_row(&style_window, 0);
    lv_style_set_shadow_width(&style_window, 0);

    /* 选项按钮默认 */
    lv_style_init(&style_item);
    lv_style_set_radius(&style_item, 0);
    lv_style_set_bg_color(&style_item, lv_color_hex(UI_COLOR_SURFACE_2));
    lv_style_set_bg_opa(&style_item, LV_OPA_TRANSP);
    lv_style_set_pad_left(&style_item, 14);
    lv_style_set_pad_right(&style_item, 10);
    lv_style_set_pad_ver(&style_item, 0);
    lv_style_set_shadow_width(&style_item, 0);
    lv_style_set_border_width(&style_item, 0);
    lv_style_set_outline_width(&style_item, 0);
    lv_style_set_text_color(&style_item, lv_color_hex(UI_COLOR_TEXT));

    /* 选项按钮聚焦（编码器导航时） */
    lv_style_init(&style_item_focus);
    lv_style_set_outline_width(&style_item_focus, 0);
    lv_style_set_outline_opa(&style_item_focus, LV_OPA_TRANSP);
    lv_style_set_bg_color(&style_item_focus, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_bg_opa(&style_item_focus, UI_ACCENT_FOCUS_OPA);
    lv_style_set_border_width(&style_item_focus, 3);
    lv_style_set_border_side(&style_item_focus, LV_BORDER_SIDE_LEFT);
    lv_style_set_border_color(&style_item_focus, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_border_opa(&style_item_focus, LV_OPA_COVER);

    inited = true;
}

static void item_click_cb(lv_event_t *e) {
    lv_obj_t *btn = lv_event_get_target_obj(e);
    uint32_t idx = (uint32_t)(uintptr_t)lv_obj_get_user_data(btn);

    /* 获取按钮上的文本 */
    lv_obj_t *lbl = lv_obj_get_child(btn, 0);
    const char *text = lv_label_get_text(lbl);

    if (select_callback) {
        select_callback(idx, text);
    }

    close_dropdown();
}

static void overlay_click_cb(lv_event_t *e) {
    lv_obj_t *target = lv_event_get_target_obj(e);
    /* 只有点击遮罩层本身（非子对象）才关闭 */
    if (target == root) {
        close_dropdown();
    }
}

static void root_delete_cb(lv_event_t *e) {
    LV_UNUSED(e);
    select_callback = NULL;
}

static void anim_y_cb(void *var, int32_t v) {
    lv_obj_set_y(var, v);
}
