/**
 * 热成像的电源管理和关机
 */

#include "power.h"
#include "at32f435_437_board.h"

#define get_power_key_status() gpio_input_data_bit_read(GPIOA,GPIO_PINS_0)

void Power_Pin_Init();
void Power_Key_Init();

void Power_Init(){
    Power_Pin_Init();
    Power_Key_Init();
	
    Power_Peripheral_Disable();
}

/**
 * @brief 初始化电源控制引脚
 */
void Power_Pin_Init(){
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
void Power_Key_Init(){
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

/**
 * @brief 电源键逻辑处理函数
 * @param time 调用周期（ms）
 */
void Power_Handle(uint16_t time){
    static uint16_t cnt = 0;

    if(get_power_key_status() == SET){
        cnt++;
        if(cnt == 2000/time)Power_Showdown();
    }else{
        cnt = 0;
    }
    
}
