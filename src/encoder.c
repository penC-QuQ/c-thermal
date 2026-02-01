/**
 * 这是拨轮的驱动捏
 */

#include "encoder.h"
#include "at32f435_437_board.h"
#include "log.h"
#include "lvgl.h"
#include "FreeRTOS.h"
#include "semphr.h"

typedef struct encoder {
	encoder_pin_state_t 	left:1;
	encoder_pin_state_t		right:1;
	encoder_pin_state_t		up:1;
	encoder_pin_t			last_pin;
}encoder_t;

static encoder_t encoder;

/**
 * @brief 初始化拨轮
 */
void Encoder_Init(){
	gpio_init_type gpio_init_struct;

	/* 使能时钟 */
	crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK,TRUE);
	/* 配置GPIO */
	gpio_init_struct.gpio_drive_strength 	= GPIO_DRIVE_STRENGTH_STRONGER;
	gpio_init_struct.gpio_mode				= GPIO_MODE_INPUT;
	gpio_init_struct.gpio_pull				= GPIO_PULL_UP;
	gpio_init_struct.gpio_pins				= LEFT_PIN | RIGHT_PIN | UP_PIN;
	gpio_init(GPIOB,&gpio_init_struct);
}

void Encoder_SetState(encoder_pin_t pin ,encoder_pin_state_t state){
	// taskENTER_CRITICAL();

	if(pin == ENCODER_PIN_LEFT){
		if(encoder.left == state)return;
		encoder.last_pin = pin;
		encoder.left = state;
	}else if(pin == ENCODER_PIN_RIGHT){
		if(encoder.right == state)return;
		encoder.last_pin = pin;
		encoder.right = state;
	}
	else if(pin == ENCODER_PIN_UP){
		if(encoder.up == state)return;
		encoder.last_pin = pin;
		encoder.up = state;
	}else{
		log_warning("未知引脚\n");
	}
	
	// taskEXIT_CRITICAL();
}

/**
 * @brief 获取最后一个更新状态的引脚
 */
encoder_pin_t Encoder_GetLastPin(){
	encoder_pin_t temp =  encoder.last_pin;
	encoder.last_pin = ENCODER_PIN_NULL;
	return temp;
}

void Encoder_lvgl_indev_cb(lv_indev_t * indev, lv_indev_data_t*data){
	encoder_pin_t			last_pin = 0;
	encoder_pin_state_t		last_pin_state = 1;
	
	data->enc_diff = 0;
	data->state = !encoder.up;
	
	last_pin = Encoder_GetLastPin();


	if(last_pin == ENCODER_PIN_NULL)return; 

	if(last_pin == ENCODER_PIN_LEFT){
		if(encoder.left == ENCODER_PIN_STATE_RELEASED) return;
		data->enc_diff = -1;
	}else if(last_pin == ENCODER_PIN_RIGHT){
		if(encoder.right == ENCODER_PIN_STATE_RELEASED) return;
		data->enc_diff = 1;	
	}else if(last_pin == ENCODER_PIN_UP){
		data->state = !encoder.up;
	}else{
		log_warning("未知引脚 [%d]\r\n",  last_pin);
	}
	
}

