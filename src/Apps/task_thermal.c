#include "task_thermal.h"
#include "Apps.h"
#include "MLX90640_API.h"
#include "MLX90640_I2C_Driver.h"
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
#include "i18n.h"
#include "watchdog.h"
#include <stdbool.h>
#include <string.h>
#include <math.h>

static inline bool is_finite_f32(float v) {
    uint32_t bits;
    memcpy(&bits, &v, sizeof(bits));
    return (bits & 0x7F800000U) != 0x7F800000U;
}

// 坏点与偶发 sqrtf 负值产生的非有限像素，优先用邻域有限均值插值修复
static void sanitize_thermal_frame(float *temps, uint16_t count, float fallback) {
    for (uint16_t i = 0; i < count; i++) {
        if (is_finite_f32(temps[i])) continue;

        float sum = 0.0f;
        uint8_t n = 0;
        uint16_t row = i / 32U;
        uint16_t col = i % 32U;
        if (col > 0U && is_finite_f32(temps[i - 1U])) { sum += temps[i - 1U]; n++; }
        if (col < 31U && is_finite_f32(temps[i + 1U])) { sum += temps[i + 1U]; n++; }
        if (row > 0U && is_finite_f32(temps[i - 32U])) { sum += temps[i - 32U]; n++; }
        if (row < 23U && is_finite_f32(temps[i + 32U])) { sum += temps[i + 32U]; n++; }
        temps[i] = (n > 0U) ? (sum / (float)n) : fallback;
    }
}


static void Map_Gradient_Ramp(uint16_t *gray_16bit,  RGB888_t *rgb_24bit);
static void MLX90640_init();

//调色板：把 16 位灰度按高 8 位量化成 256 级，避免逐像素浮点伪彩运算
#define PALETTE_LEVELS 256
static RGB888_t palette_888[PALETTE_LEVELS];
static RGB565_t palette_565[PALETTE_LEVELS];
static int32_t palette_style = -1;

static void palette_build(gradient_style_t style) {
    for(uint32_t i = 0; i < PALETTE_LEVELS; i++) {
        uint16_t level = (uint16_t)((i * 65535U) / (PALETTE_LEVELS - 1));
        palette_888[i] = Gradient_Ramp_Pixel(level, style);
        palette_565[i] = RGB888_To_RGB565(palette_888[i]);
    }
    palette_style = (int32_t)style;
}

static void palette_ensure(void) {
    gradient_style_t style;

    style = (gradient_style_t)settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);
    if((uint32_t)style > GRADIENT_STYLE_BLACK_HOT) {
        style = GRADIENT_STYLE_IRON;
    }
    if((int32_t)style != palette_style) {
        palette_build(style);
    }
}

static bool mlx90640_ee_loaded = false;

static volatile bool thermal_suspended = false;

#define THERMAL_SNAPSHOT_STALE_MS 2000

/* 0x07 原始温度快照：写非活动缓冲，提交时切 active，USB 侧只读活动缓冲 */
static int16_t thermal_snapshot_buf[2][768];
static volatile uint8_t thermal_snapshot_active = 0;
static volatile bool thermal_snapshot_valid = false;
static volatile bool thermal_snapshot_stale = true;
static volatile uint32_t thermal_snapshot_seq = 0;
static volatile TickType_t thermal_snapshot_tick = 0;
static thermal_snapshot_t thermal_snapshot_info;

static int16_t thermal_celsius_to_s16(float celsius)
{
    long value;
    if (!is_finite_f32(celsius)) return -32768;
    value = lroundf(celsius * 100.0f);
    if (value > 32767) value = 32767;
    if (value < -32767) value = -32767;
    return (int16_t)value;
}

// 发布完整成对帧的原始温度，按 UVC/BMP 相同的 31-col 规则做 X 翻转
static void thermal_snapshot_publish(const float *temps, float ta_raw, float ta_used, const temp_t *t)
{
    uint8_t staging = (uint8_t)(thermal_snapshot_active ^ 1U);
    int16_t *dst = thermal_snapshot_buf[staging];
    thermal_snapshot_t info;
    TickType_t now;

    for (uint16_t row = 0; row < 24U; row++) {
        for (uint16_t col = 0; col < 32U; col++) {
            dst[row * 32U + col] = thermal_celsius_to_s16(temps[row * 32U + (31U - col)]);
        }
    }

    info.seq = thermal_snapshot_seq + 1U;
    info.ta_raw = thermal_celsius_to_s16(ta_raw);
    info.ta_used = thermal_celsius_to_s16(ta_used);
    info.tmin = thermal_celsius_to_s16(t->min);
    info.tmax = thermal_celsius_to_s16(t->max);
    info.tcenter = thermal_celsius_to_s16(t->center);
    info.flags = THERMAL_SNAPSHOT_FLAG_XFLIP;

    now = xTaskGetTickCount();
    taskENTER_CRITICAL();
    thermal_snapshot_info = info;
    thermal_snapshot_seq = info.seq;
    thermal_snapshot_tick = now;
    thermal_snapshot_active = staging;
    thermal_snapshot_valid = true;
    if (!thermal_suspended) {
        thermal_snapshot_stale = false;
    }
    taskEXIT_CRITICAL();
}

bool task_thermal_snapshot_read(thermal_snapshot_t *info, int16_t *dst, uint16_t count)
{
    TickType_t now = xTaskGetTickCount();
    bool valid;

    taskENTER_CRITICAL();
    valid = thermal_snapshot_valid;
    if (info != NULL) {
        *info = thermal_snapshot_info;
        if (thermal_snapshot_stale || thermal_suspended ||
            (TickType_t)(now - thermal_snapshot_tick) > pdMS_TO_TICKS(THERMAL_SNAPSHOT_STALE_MS)) {
            info->flags |= THERMAL_SNAPSHOT_FLAG_STALE;
        }
    }
    if (valid && dst != NULL && count > 0U) {
        if (count > 768U) count = 768U;
        memcpy(dst, thermal_snapshot_buf[thermal_snapshot_active], (size_t)count * sizeof(int16_t));
    }
    taskEXIT_CRITICAL();

    return valid;
}



int32_t max_x,max_y;

uint16_t  img_16bit[768]={0};
static uint16_t img_16bit_display[768];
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

uint8_t amplification_img_data_is_busy = 0;





//按传感器刷新率降低 DATA_READY 轮询频率，间隔约为子帧周期的 1/8
static const uint8_t data_ready_poll_interval_ms[8] = {125, 62, 31, 15, 7, 3, 2, 1};

void task_thermal(){
    lv_lock();
    create_task_thermal_UI();
    int result = MLX90640_SelfTest(0x66);
    if(result != MLX90640_NO_ERROR) {
        log_error("MLX90640热成像传感器 通信失败[%d]\r\n", result);
        confirm_dialog_show(i18n_get(I18N_STR_ERROR), i18n_get(I18N_STR_MLX90640_ERR_MSG), NULL, NULL);
    }
    lv_unlock();
    
    MLX90640_init();

    int8_t last_subpage = -1;
    uint8_t subpage_pair_mask = 0;
    bool is_recovering = false;

    while(1){
        watchdog_task_alive(WDG_TASK_THERMAL);
        if(thermal_suspended) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        uint16_t status_reg = 0;
        uint8_t expected_fps = (uint8_t)settings_get_config(SETTINGS_CONFIG_U32_FPS);
        TickType_t wait_start, poll_ticks;
        //先间隔等待期望的异号子帧DATA_READY，避免同号锁相与死等占用I2C总线
        if(expected_fps > 7U) expected_fps = 7U;
        poll_ticks = pdMS_TO_TICKS(data_ready_poll_interval_ms[expected_fps]);
        if(poll_ticks == 0) poll_ticks = 1;

        wait_start = xTaskGetTickCount();
        while((TickType_t)(xTaskGetTickCount() - wait_start) < pdMS_TO_TICKS(2500)) {
            if(MLX90640_I2CRead(0x66, MLX90640_STATUS_REG, 1, &status_reg) != MLX90640_NO_ERROR) {
                break;
            }
            if(MLX90640_GET_DATA_READY(status_reg) != 0) {
                int8_t ready_subpage = (int8_t)MLX90640_GET_FRAME(status_reg);
                if(last_subpage < 0 || ready_subpage != last_subpage) {
                    break;
                }
                //跨周期落回同号子帧：仅清DATA_READY，等待下一拍异号子帧
                MLX90640_I2CWrite(0x66, MLX90640_STATUS_REG, MLX90640_INIT_STATUS_VALUE);
            }
            vTaskDelay(poll_ticks);
        }

        status = MLX90640_GetFrameData(0x66, mlx90640Frame);

        //临时解决SD卡上电浪涌导致电源跌落，热成像传感器掉电复位（EEPROM参数已缓存，仅需快速恢复寄存器配置）
        if(status < 0) {
            if(MLX90640_GetRefreshRate(0x66) != expected_fps) {
                if(!is_recovering) {
                    log_warning("MLX90640配置被更改 快速恢复\r\n");
                    is_recovering = true;
                }
                MLX90640_init();
                last_subpage = -1;
                subpage_pair_mask = 0;
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        //直接复用GetFrameData已读回的0x800D寄存器，避免每帧额外I2C读
        uint8_t current_fps = (uint8_t)((mlx90640Frame[832] & ~MLX90640_CTRL_REFRESH_MASK) >> MLX90640_CTRL_REFRESH_SHIFT);
        if(current_fps != expected_fps) {
            if(!is_recovering) {
                log_warning("MLX90640配置被更改 快速恢复\r\n");
                is_recovering = true;
            }
            MLX90640_init();
            last_subpage = -1;
            subpage_pair_mask = 0;
            continue;
        }
        is_recovering = false;

        //二次确认：若预检与GetFrameData之间恰好发生子帧翻转导致同号，则跳过等待异号子帧
        if(last_subpage >= 0 && status == last_subpage) {
            continue;
        }

        float ta_raw = MLX90640_GetTa(mlx90640Frame, &mlx90640);
        tr = ta_raw - 8.0f;

        MLX90640_CalculateTo(mlx90640Frame, &mlx90640, emissivity, tr, mlx90640To);
        int meas_mode = (mlx90640Frame[832] & MLX90640_CTRL_MEAS_MODE_MASK) >> MLX90640_CTRL_MEAS_MODE_SHIFT;
        MLX90640_BadPixelsCorrection(mlx90640.brokenPixels, mlx90640To, meas_mode, &mlx90640);
        MLX90640_BadPixelsCorrection(mlx90640.outlierPixels, mlx90640To, meas_mode, &mlx90640);
        sanitize_thermal_frame(mlx90640To, 768, tr);

        last_subpage = (int8_t)status;
        subpage_pair_mask |= (uint8_t)(1U << ((uint8_t)status & 0x01U));

        //高帧率(>=16Hz, 索引>=5)下凑齐Subpage 0与1成对更新后再渲染，消除半幅残影并减半后处理负载
        if(expected_fps >= 5 && subpage_pair_mask != 0x03) {
            continue;
        }
        subpage_pair_mask = 0;
    
        temp = temperature_get(mlx90640To,  768);
        thermal_snapshot_publish(mlx90640To, ta_raw, tr, &temp);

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

        temp_pos = temperature_get_pos(img_16bit);

        updata_task_thermal_UI(temp_pos,  temp);

        //printf("max:%0.2f,min:%0.2f\r\n",max,min);
        
        

        taskYIELD();
    }
}


static void MLX90640_init() {
    if(!mlx90640_ee_loaded) {
        eeMLX90640 = (uint16_t*)pvPortMalloc(832*2);
        if(eeMLX90640 == NULL) {
            log_error("MLX90640 EEPROM 内存申请失败\r\n");
            return;
        }
        status = MLX90640_DumpEE (0x66, eeMLX90640);   
        if(status == 0) {
            status = MLX90640_ExtractParameters(eeMLX90640, &mlx90640); 
            mlx90640_ee_loaded = true;
        }
        vPortFree(eeMLX90640);
        eeMLX90640 = NULL;
    }
    MLX90640_SetRefreshRate(0x66,(uint8_t)settings_get_config(SETTINGS_CONFIG_U32_FPS));
}



/**
 * @brief 色彩映射
 * 
 * @param gray_16bit 输入
 * @param rgb_24bit 输出
 */
static void Map_Gradient_Ramp(uint16_t *gray_16bit,  RGB888_t *rgb_24bit) {
    palette_ensure();

    for(uint32_t i = 0;    i<768;    i++){
        *rgb_24bit = palette_888[(*gray_16bit) >> 8];
        rgb_24bit++;
        gray_16bit++;
    }
}


// 把当前热图像按条带直接展开进 LVGL 的绘制缓冲，省去整帧中间缓存
void task_thermal_draw_layer(lv_layer_t *layer, const lv_area_t *scr)
{
    static RGB565_t line[320];
    int32_t last_sy = -1;

    palette_ensure();

    lv_area_t a = layer->_clip_area;
    if(a.x1 < scr->x1) a.x1 = scr->x1;
    if(a.y1 < scr->y1) a.y1 = scr->y1;
    if(a.x2 > scr->x2) a.x2 = scr->x2;
    if(a.y2 > scr->y2) a.y2 = scr->y2;
    if(a.x1 > a.x2 || a.y1 > a.y2) return;

    int32_t stride_px = layer->draw_buf->header.stride / 2;
    uint16_t *fb = (uint16_t *)layer->draw_buf->data;

    for(int32_t y = a.y1; y <= a.y2; y++) {
        int32_t sy = (y - scr->y1) / 10;
        if(sy != last_sy) {
            const uint16_t *src = img_16bit_display + sy * 32;
            for(int32_t i = 0; i < 32; i++) {
                RGB565_t c = palette_565[src[i] >> 8];
                for(int32_t k = 0; k < 10; k++) line[i * 10 + k] = c;
            }
            last_sy = sy;
        }
        uint16_t *dst = fb + (y - layer->buf_area.y1) * stride_px + (a.x1 - layer->buf_area.x1);
        memcpy(dst, line + (a.x1 - scr->x1), (size_t)(a.x2 - a.x1 + 1) * 2);
    }
}

// 在 LVGL 锁内把最新灰度帧整帧拷给绘制快照，避免渲染过程中被下一帧改写
void task_thermal_commit_frame(void)
{
    memcpy(img_16bit_display, img_16bit, sizeof(img_16bit));
}





// 只置挂起标志，让热成像任务自己停在循环起点，避免 vTaskSuspend 停在软 I2C 事务中导致互斥锁永不释放
void task_thermal_suspend()
{
    taskENTER_CRITICAL();
    thermal_suspended = true;
    thermal_snapshot_stale = true;
    taskEXIT_CRITICAL();
}

void task_thermal_resume()
{   
    thermal_suspended = false;
}

bool task_thermal_is_suspended()
{
    return thermal_suspended;
}

uint8_t task_thermal_amplification_img_data_is_busy()
{
    return amplification_img_data_is_busy;
}


