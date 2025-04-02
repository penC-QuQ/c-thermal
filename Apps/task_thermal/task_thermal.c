#include "Apps.h"
#include "MLX90640_API.h"
#include "colour.h"
#include "scale.h"

lv_obj_t * img;

uint16_t  img_8bit[768]={0};
uint8_t img_rgb_24bit[2304];

float emissivity = 0.95; 
float tr; 
 uint16_t *eeMLX90640;  
uint16_t mlx90640Frame[834];  
paramsMLX90640 mlx90640; 
float mlx90640To[768]; 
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

void task_thermal_UI();

void task_thermal(){
	eeMLX90640 = (uint16_t*)pvPortMalloc(832*2);
	status = MLX90640_DumpEE (0x66, eeMLX90640);   
	status = MLX90640_ExtractParameters(eeMLX90640, &mlx90640); 
	vPortFree(eeMLX90640);
	MLX90640_SetRefreshRate(0x66,0x04);/* 0x00 – 0.5Hz
										o 0x01 – 1Hz
										o 0x02 – 2Hz
										o 0x03 – 4Hz
										o 0x04 – 8Hz
										o 0x05 – 16Hz
										o 0x06 – 32Hz
										o 0x07 – 64Hz */
	
	task_thermal_UI();
    while(1){
		status = MLX90640_GetFrameData (0x66, mlx90640Frame);   
		tr = MLX90640_GetTa(mlx90640Frame, &mlx90640) - 8;

		MLX90640_CalculateTo(mlx90640Frame, &mlx90640, emissivity, tr, mlx90640To);
	
		//寻找最小值
		float min = mlx90640To[0];
		for(uint32_t i=1; i<768; i++){
			if(mlx90640To[i] < min){
				min = mlx90640To[i];
			}
		}

		//寻找最大值
		float max = mlx90640To[0];
		for(uint32_t i=1; i<768; i++){
			if(mlx90640To[i] > max){
				max = mlx90640To[i];
			}
		}

		float k = ((1<<16) - 1)/(max-min);
		for(uint32_t i=0; i<768; i++){
			img_8bit[((i-1)/32*32-1) + (32-i%32)] = (mlx90640To[i]-min)*k;
		}

		Map_Gradient_Ramp(img_8bit,img_rgb_24bit);
		Scale_BilinearInterpolation(img_rgb_24bit,32,24,amplification_img_data,10.29);

		lv_lock();
		lv_image_set_src(img, &thermal_img);
		lv_unlock();

		//printf("max:%0.2f,min:%0.2f\r\n",max,min);
		
		

		vTaskDelay(5);
    }
}

void task_thermal_UI(){
	lv_lock();

	lv_obj_t* screen = lv_obj_create(NULL);
	lv_obj_set_pos(screen,0,0);
	lv_obj_set_size(screen,320,240);

	img = lv_image_create(screen);
	lv_image_set_src(img, &thermal_img);
	lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);

	lv_obj_t * btn = lv_button_create(screen);
	lv_obj_t* text1 = lv_label_create(btn);
	lv_label_set_text(text1,"开始");
	lv_obj_center(text1);
	lv_obj_set_pos(btn, 10, 190);

	lv_obj_set_size(btn, 120, 50);

	lv_obj_t * btn2 = lv_button_create(screen);
	lv_obj_t* text2 = lv_label_create(btn2);
	lv_label_set_text(text2,"温度");
	lv_obj_center(text2);
	lv_obj_set_pos(btn2, 150, 190);
	lv_obj_set_size(btn2, 120, 50);

	


	lv_group_t* group = lv_group_create();
	lv_group_add_obj(group,btn);
	lv_group_add_obj(group,btn2);
	extern lv_indev_t * indev;
	lv_indev_set_group(indev,group);
	

	lv_screen_load(screen);
	
	lv_unlock();
}

