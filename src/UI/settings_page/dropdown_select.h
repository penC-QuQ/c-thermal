#ifndef __DROPDOWN_SELECT_H_
#define __DROPDOWN_SELECT_H_

#include "lvgl.h"

/**
 * 下拉选择回调函数类型
 * @param index 选中项的索引（从0开始）
 * @param text  选中项的文本
 */
typedef void (*dropdown_select_cb_t)(uint32_t index, const char *text);

/**
 * 显示下拉选择窗口（创建于 lv_layer_top）
 * 
 * @param options     选项列表，使用 '\n' 分隔（例如 "Iron\nRainbow\nWhite Hot\nBlack Hot"）
 * @param selected    当前选中项的索引（从0开始）
 * @param on_select   选中回调，选中后调用并关闭窗口
 */
void dropdown_select_show(lv_obj_t *parent, const char *options, uint32_t selected, dropdown_select_cb_t on_select);

#endif
