#include "task_thermal.h"
#include "Apps.h"
#include "MLX90640_API.h"
#include "colour.h"
#include "gradient.h"
#include "scale.h"
#include "temperature.h"
#include "FreeRTOS.h"
#include "task.h"
#include "settings.h"
#include "task_usb.h"
#include "thermal_page.h"
#include "dialog.h"


static void Map_Gradient_Ramp(uint16_t *gray_16bit,  RGB888_t *rgb_24bit);
static void MLX90640_init();

extern TaskHandle_t task_thermal_handle;



int32_t max_x,max_y;

uint16_t  img_16bit[768]={0};
RGB888_t img_rgb_24bit[768];    //bgr的顺序
YUYV_t img_uvc_yuyv[32*24/2];
const float scale_factor = 10;

float emissivity = 0.95; 
float tr; 
uint16_t *eeMLX90640;  
uint16_t mlx90640Frame[834];  
paramsMLX90640 mlx90640; 
float mlx90640To[768];   //MLX90640温度数据缓冲区
temp_t temp;
temp_pos_t temp_pos;

int status; 

uint16_t amplification_img_data[24*10][32*10];
uint8_t amplification_img_data_is_busy = 0;





void task_thermal(){
    lv_lock();
    create_task_thermal_UI();
    int result = MLX90640_SelfTest(0x66);
    if(result != MLX90640_NO_ERROR) {
        log_error("MLX90640热成像传感器 通信失败[%d]\r\n", result);
        confirm_dialog_show("Error", "MLX90640, error", NULL, NULL);
    }
    lv_unlock();
    
    MLX90640_init();
    
    while(1){
        status = MLX90640_GetFrameData(0x66, mlx90640Frame);

        //临时解决SD卡上电浪涌导致电源跌落，热成像传感器掉电复位
        if(MLX90640_GetRefreshRate(0x66) != (uint8_t)settings_get_config(SETTINGS_CONFIG_U32_FPS)) {
            vTaskDelay(200/portTICK_PERIOD_MS);
    
            log_warning("MLX90640配置被更改 重新初始化\r\n");
            MLX90640_init();
            continue;
        }

        if(status < 0) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        
        tr = MLX90640_GetTa(mlx90640Frame, &mlx90640) - 8;

        MLX90640_CalculateTo(mlx90640Frame, &mlx90640, emissivity, tr, mlx90640To);
    
        temp = temperature_get(mlx90640To,  768);

        //转换为16位灰度图像（同时进行坐标反转处理）
        float delta = temp.max - temp.min;
        float k = (delta > 0.0001f) ? (((1 << 16) - 1) / delta) : 0.0f;
        for(uint32_t i=0; i<768; i++){
            float scaled = (mlx90640To[i] - temp.min) * k;
            if(scaled < 0.0f) scaled = 0.0f;
            if(scaled > 65535.0f) scaled = 65535.0f;
            img_16bit[i/32*32 + (31 - i%32)] = (uint16_t)scaled;
        }

        Map_Gradient_Ramp(img_16bit, img_rgb_24bit);

        for(uint16_t i=0;  i<768;  i+=2){
           img_uvc_yuyv[i/2] = RGB_To_YUYV_Q((img_rgb_24bit)[i],(img_rgb_24bit)[i+1]);
        }
        task_usb_frame_finish();

        amplification_img_data_is_busy = 1;
        Scale_Image(img_rgb_24bit,  32,  24,  amplification_img_data,  scale_factor,  SCALE_ALGORITHM_NEAREST_NEIGHBOR);
        amplification_img_data_is_busy = 0;

        temp_pos = temperature_get_pos(img_16bit);

        updata_task_thermal_UI(temp_pos,  temp);

        //printf("max:%0.2f,min:%0.2f\r\n",max,min);
        
        

        vTaskDelay(pdMS_TO_TICKS(5));
    }
}


static void MLX90640_init() {
    eeMLX90640 = (uint16_t*)pvPortMalloc(832*2);
    if(eeMLX90640 == NULL) {
        log_error("MLX90640 EEPROM 内存申请失败\r\n");
        return;
    }
    status = MLX90640_DumpEE (0x66, eeMLX90640);   
    if(status == 0) {
        status = MLX90640_ExtractParameters(eeMLX90640, &mlx90640); 
    }
    vPortFree(eeMLX90640);
    eeMLX90640 = NULL;
    MLX90640_SetRefreshRate(0x66,(uint8_t)settings_get_config(SETTINGS_CONFIG_U32_FPS));
}



/**
 * @brief 色彩映射
 * 
 * @param gray_16bit 输入
 * @param rgb_24bit 输出
 */
static void Map_Gradient_Ramp(uint16_t *gray_16bit,  RGB888_t *rgb_24bit) {
    gradient_style_t style;

    style = (gradient_style_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);
    for(uint32_t i = 0;    i<768;    i++){
        *rgb_24bit = Gradient_Ramp_Pixel(*gray_16bit,  style);
        rgb_24bit++;
        gray_16bit++;
    }
}





void task_thermal_suspend()
{
    if(task_thermal_handle == NULL) return;
    vTaskSuspend(task_thermal_handle);
}

void task_thermal_resume()
{   
    if(task_thermal_handle == NULL) return;
    vTaskResume(task_thermal_handle);
}

uint8_t task_thermal_amplification_img_data_is_busy()
{
    return amplification_img_data_is_busy;
}


