#ifndef __CARD_LIST_H_
#define __CARD_LIST_H_

#include "lvgl.h"

typedef enum {
    LIST_ITEM_MODE_PLAIN,   // 无开关、无箭头
    LIST_ITEM_MODE_SWITCH,  // 显示开关
    LIST_ITEM_MODE_ARROW    // 显示箭头
} list_item_mode_t;

lv_obj_t *create_card(lv_obj_t *parent);
lv_obj_t *create_page_header(lv_obj_t *parent, const char *title, const char *right_text, lv_event_cb_t back_cb);
lv_obj_t *create_section_header(lv_obj_t *parent, const char *title);
void section_header_set_text(lv_obj_t *sec, const char *title);
lv_obj_t *create_list_item(lv_obj_t *parent, const char *text, const char *status_text, list_item_mode_t mode, lv_event_cb_t func_cb);

void list_item_set_text(lv_obj_t *list_item, const char *text);
void list_item_set_text_color(lv_obj_t *list_item, lv_color_t color);
void list_item_set_status_text(lv_obj_t *list_item, const char *status_text);
void list_item_set_switch_state(lv_obj_t *list_item, bool state);
bool list_item_get_switch_state(lv_obj_t *list_item);

void list_item_sync_focus_view(lv_group_t *group);

#endif
