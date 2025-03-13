#include "Apps.h"

void task_thermal_UI();

void task_thermal(){
	task_thermal_UI();
    while(1){
    }
}

void task_thermal_UI(){
	lv_lock();

	lv_obj_t* screen = lv_obj_create(NULL);
	lv_obj_set_pos(screen,0,0);
	lv_obj_set_size(screen,320,240);
	lv_obj_set_style_bg_opa(screen, LV_OPA_100,LV_PART_MAIN);//设置颜色覆盖度100%，数值越低，颜色越透。
	lv_obj_set_style_bg_color(screen,lv_color_hsv_to_rgb(0,100,50) ,LV_PART_MAIN);

	lv_obj_t * btn = lv_button_create(screen);
	lv_obj_set_pos(btn, 10, 190);
	lv_obj_set_size(btn, 120, 50);

	lv_obj_t * label = lv_label_create(btn);
	lv_label_set_text(label, "Button");
	lv_obj_center(label);

	lv_screen_load(screen);
	
	lv_unlock();
}

