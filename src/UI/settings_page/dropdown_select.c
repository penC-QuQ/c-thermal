#include "dropdown_select.h"
#include "bezier3.h"
#include "i18n.h"
#include "string.h"

static void init_styles();
static void item_click_cb(lv_event_t *e);
static void cancel_click_cb(lv_event_t *e);
static void overlay_click_cb(lv_event_t *e);
static void root_delete_cb(lv_event_t *e);
static void anim_y_cb(void *var, int32_t v);

static lv_obj_t *root;
static lv_group_t *group;
static lv_group_t *last_group;
static dropdown_select_cb_t select_callback;

static lv_style_t style_overlay;
static lv_style_t style_window;
__attribute__((unused)) static lv_style_t style_title;
static lv_style_t style_item;
static lv_style_t style_item_focus;
static lv_style_t style_item_selected;

/**
 * 关闭下拉选择窗口
 */
static void close_dropdown(void) {
    extern lv_indev_t *indev;
    lv_indev_set_group(indev, last_group);
    lv_group_delete(group);
    lv_obj_delete(root);
}

void dropdown_select_show(lv_obj_t *parent, const char *options, uint32_t selected, dropdown_select_cb_t on_select) {
    (void)parent;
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
    lv_obj_set_size(window, lv_pct(75), lv_pct(65));
    lv_obj_set_style_max_height(window, lv_pct(85), LV_STATE_DEFAULT);
    lv_obj_align(window, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_flex_flow(window, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(window, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(window, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_snap_y(window, LV_SCROLL_SNAP_CENTER);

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
        lv_obj_set_size(btn, lv_pct(100), 48);
        lv_obj_add_style(btn, &style_item, LV_STATE_DEFAULT);
        lv_obj_add_style(btn, &style_item_focus, LV_STATE_FOCUSED);

        /* 选中项高亮 */
        if (idx == selected) {
            lv_obj_add_style(btn, &style_item_selected, LV_STATE_DEFAULT);
            btn_selected = btn;
        }

        /* 存储索引到 user_data */
        lv_obj_set_user_data(btn, (void *)(uintptr_t)idx);
        lv_obj_add_event_cb(btn, item_click_cb, LV_EVENT_CLICKED, NULL);

        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, token);
        lv_obj_set_style_text_font(lbl, LV_FONT_DEFAULT, 0);
        lv_obj_center(lbl);

        idx++;
        token = next ? (next + 1) : NULL;
    }

    /* 底部取消按钮 */
    lv_obj_t *btn_cancel = lv_btn_create(window);
    lv_obj_set_size(btn_cancel, lv_pct(100), 44);
    lv_obj_add_style(btn_cancel, &style_item, LV_STATE_DEFAULT);
    lv_obj_add_style(btn_cancel, &style_item_focus, LV_STATE_FOCUSED);
    lv_obj_set_style_bg_color(btn_cancel, lv_color_hex(0xE0E0E0), LV_STATE_DEFAULT);
    lv_obj_add_event_cb(btn_cancel, cancel_click_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *lbl_cancel = lv_label_create(btn_cancel);
    lv_label_set_text(lbl_cancel, i18n_get(I18N_STR_CANCEL));
    lv_obj_set_style_text_font(lbl_cancel, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(lbl_cancel, lv_color_hex(0x666666), LV_STATE_DEFAULT);
    lv_obj_center(lbl_cancel);

    lv_free(opts_buf);

    if (btn_selected != NULL) {
        lv_group_focus_obj(btn_selected);
        lv_obj_scroll_to_view_recursive(btn_selected, LV_ANIM_OFF);
    }

    /* 弹出动画 */
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, window);
    lv_anim_set_values(&a, 240, 0);
    lv_anim_set_duration(&a, 500);
    lv_anim_set_delay(&a, 50);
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
    lv_style_set_bg_color(&style_overlay, lv_color_hsv_to_rgb(0, 0, 0));
    lv_style_set_bg_opa(&style_overlay, LV_OPA_40);
    lv_style_set_size(&style_overlay, lv_pct(100), lv_pct(100));

    /* 窗口 */
    lv_style_init(&style_window);
    lv_style_set_radius(&style_window, 20);
    lv_style_set_bg_color(&style_window, lv_color_hsv_to_rgb(0,0,90));
    lv_style_set_border_width(&style_window, 0);
    lv_style_set_pad_all(&style_window, 30);
    lv_style_set_pad_row(&style_window, 12);
    lv_style_set_shadow_width(&style_window, 0);

    /* 选项按钮默认 */
    lv_style_init(&style_item);
    lv_style_set_radius(&style_item, 12);
    lv_style_set_bg_color(&style_item, lv_color_hex(0xF5F5F5));
    lv_style_set_shadow_width(&style_item, 0);
    lv_style_set_border_width(&style_item, 0);
    lv_style_set_text_color(&style_item, lv_color_hex(0x333333));

    /* 选项按钮聚焦（编码器导航时） */
    lv_style_init(&style_item_focus);


    /* 当前选中项标记 */
    lv_style_init(&style_item_selected);
    lv_style_set_bg_color(&style_item_selected, lv_color_hex(0xE3F2FD));
    lv_style_set_border_width(&style_item_selected, 2);
    lv_style_set_border_color(&style_item_selected, lv_color_hex(0x2196F3));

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

static void cancel_click_cb(lv_event_t *e) {
    LV_UNUSED(e);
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
