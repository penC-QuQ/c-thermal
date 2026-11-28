/**
 * 热成像的电源管理和关机
 */

#include "power.h"
#include "at32f435_437_board.h"
#include "lvgl.h"
#include "main.h"
#include "settings.h"
#include "watchdog.h"
#include "shutdown_animation.h"
#include "boot_flag.h"


#define get_power_key_status() gpio_input_data_bit_read(GPIOA,GPIO_PINS_0)

#define SHUTDOWN_ANIM_TIMEOUT_MS        2000

static void Power_Pin_Init();
static void Power_Key_Init();

static void Power_Key_Long_Press();
static void Power_Key_Click();

static int8_t power_pin_last_state = 0;



void Power_Init() {
    Power_Pin_Init();
    Power_Key_Init();
	
    Power_Peripheral_Disable();
}

/**
 * @brief 初始化电源控制引脚
 */
static void Power_Pin_Init(){
    gpio_init_type gpio_initstruct;

    /**********使能GPIO时钟**********/
    crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK,TRUE);
    /**********配置引脚**********/
    gpio_initstruct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_initstruct.gpio_mode           = GPIO_MODE_OUTPUT;
    gpio_initstruct.gpio_out_type       = GPIO_OUTPUT_OPEN_DRAIN;
    gpio_initstruct.gpio_pull           = GPIO_PULL_UP;

    gpio_initstruct.gpio_pins           = GPIO_PINS_13;
    gpio_init(GPIOB,&gpio_initstruct);
}

/**
 * @brief 初始化电源键引脚
 */
static void Power_Key_Init(){
    gpio_init_type gpio_initstruct;

    /**********使能GPIO时钟**********/
    crm_periph_clock_enable(CRM_GPIOA_PERIPH_CLOCK,TRUE);
    /**********配置引脚**********/
    gpio_initstruct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_initstruct.gpio_mode           = GPIO_MODE_INPUT;
    gpio_initstruct.gpio_pull           = GPIO_PULL_NONE;

    gpio_initstruct.gpio_pins           = GPIO_PINS_0;
    gpio_init(GPIOA,&gpio_initstruct);

    pwc_wakeup_pin_enable(PWC_WAKEUP_PIN_1,TRUE);
}

/**
 * @brief 开启外围电路的电源
 */
void Power_Peripheral_Enable(){
    gpio_bits_reset(GPIOB,GPIO_PINS_13);
}

/**
 * @brief 关闭外围电路的电源
 */
void Power_Peripheral_Disable(){
    gpio_bits_set(GPIOB,GPIO_PINS_13);
}

/**
 * @brief 关机
 */
void Power_Showdown(){
    boot_flag_mark_clean_off();
    settings_flush();

    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        log_info("开始 CRT 关机动画\r\n");

        lv_lock();
        shutdown_animation_start();
        lv_unlock();

        TickType_t start = xTaskGetTickCount();
        while (!shutdown_animation_is_done() &&
               (xTaskGetTickCount() - start) < pdMS_TO_TICKS(SHUTDOWN_ANIM_TIMEOUT_MS)) {
            watchdog_task_alive(WDG_TASK_INDEV);
            vTaskDelay(pdMS_TO_TICKS(10));
        }

        log_info("关机动画%s，进入待机\r\n", shutdown_animation_is_done() ? "完成" : "超时");
        boot_flag_mark_app_version();
        lcd_backlight_set_brightness_silent(0);
    }

    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_battery_powered_domain_access(TRUE);
    ertc_alarm_enable(ERTC_ALA, FALSE);
    ertc_flag_clear(ERTC_ALAF_FLAG);

    Power_Peripheral_Disable();
    pwc_standby_mode_enter();
}

/**
 * @brief 长按开机检测
 */
void Power_StartingUp(){
    static uint16_t cnt = 0;
    while(1){
        if(get_power_key_status() == SET){
            cnt++;
            if(cnt == 2000/5)return;
        }else{
            cnt = 0;
            Power_Showdown();
        }
        delay_ms(5);
    }
    
}

int8_t Power_Get_Key_Last_State() {
    return power_pin_last_state;
}

/**
 * @brief 电源键逻辑处理函数
 * @param time 调用周期（ms）
 */
void Power_Handle(uint16_t time) {
    static uint16_t cnt = 0;
    static bool ignore_startup_press = true;
    flag_status status;

    status = get_power_key_status();

    if (ignore_startup_press) {
        if (status == SET) {
            power_pin_last_state = 1;
            cnt = 0;
            return;
        }
        ignore_startup_press = false;
    }

    if (status == SET) {
        power_pin_last_state = 1;
        cnt++;
        if (cnt >= 2000/time) {
            Power_Key_Long_Press();
            cnt = 0;
        }
    } else {
        power_pin_last_state = 0;

        if (cnt >= 5/time) {
            Power_Key_Click();
        }

        cnt = 0;
    }
    
}

/**
 * @brief 电源键长按回调函数
 */
static void Power_Key_Long_Press()
{
    Power_Showdown();
}

/**
 * @brief 电源键单击回调函数
 */
static void Power_Key_Click()
{
    lv_lock();

    void async_call_cb(void* val);
    lv_async_call(async_call_cb, NULL);

    lv_unlock();
}

void async_call_cb(void* val) {
    (void)val;
    extern lv_indev_t * indev;
    lv_group_t* group = lv_indev_get_group(indev);
    if (group == NULL) {
        return;
    }
    lv_obj_t* obj =  lv_group_get_focused(group);
    if (obj == NULL) {
        return;
    }
    lv_obj_send_event(obj,  LV_EVENT_POWER_KEY_CLICKED,  NULL);
}


