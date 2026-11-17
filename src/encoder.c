/**
 * 这是拨轮的驱动捏
 */

#include "encoder.h"
#include "at32f435_437_board.h"
#include "log.h"
#include "lvgl.h"
#include "FreeRTOS.h"
#include "semphr.h"

typedef enum {
    ENCODER_DEBOUNCE_IDLE = 0,      // 空闲状态（默认释放状态）
    ENCODER_DEBOUNCE_DELAY,      // 按下消抖中（检测到电平变化，正在确认）
    ENCODER_DEBOUNCE_PRESSED,       // 已确认按下（稳定按下状态）
	ENCODER_DEBOUNCE_END,
} encoder_debounce_state_t;

/* typedef struct encoder {
	encoder_pin_state_t 	left:1;
	encoder_pin_state_t		right:1;
	encoder_pin_state_t		up:1;
	encoder_pin_t			last_pin;
}encoder_t; */

typedef struct {
	encoder_pin_state_t state;
	encoder_debounce_state_t debounce_state;
	uint16_t debounce_timer;
} encoder_key_t;

typedef struct encoder {
	encoder_key_t left;
	encoder_key_t right;
	encoder_key_t up;
	encoder_pin_t last_pin;
}encoder_t;

static encoder_t encoder = {
	.left.state = ENCODER_PIN_STATE_RELEASED,
	.up.state = ENCODER_PIN_STATE_RELEASED,
	.right.state = ENCODER_PIN_STATE_RELEASED,
};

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


static encoder_key_t* get_key(encoder_pin_t pin) {
	if(pin == ENCODER_PIN_LEFT) return &encoder.left;
	else if(pin == ENCODER_PIN_UP) return &encoder.up;
	else if(pin == ENCODER_PIN_RIGHT) return &encoder.right;
	
	log_error("未知的编码器引脚: %d", pin);
	return NULL;
}

void Encoder_SetState(encoder_pin_t pin ,encoder_pin_state_t state) {
	encoder_key_t *key = get_key(pin);

	if(key == NULL) return;

	switch(key->debounce_state) {
		case ENCODER_DEBOUNCE_IDLE:
			if(key->state != state) {
				key->debounce_state = ENCODER_DEBOUNCE_DELAY;
			}
			break;

		case ENCODER_DEBOUNCE_DELAY:
			if(key->debounce_timer < 2) {
				key->debounce_timer++;
			} else {
				key->debounce_state = ENCODER_DEBOUNCE_PRESSED;
			}
			break;

		case ENCODER_DEBOUNCE_PRESSED:
			if(key->state != state) {
				key->state = state;
				encoder.last_pin = pin;
			}
			key->debounce_state = ENCODER_DEBOUNCE_END;
			break;
		
		case ENCODER_DEBOUNCE_END:
			key->debounce_timer = 0;
			key->debounce_state = ENCODER_DEBOUNCE_IDLE;
			break;
		default:
			log_warning("未知的编码器引脚消抖状态: %d\r\n",  key->debounce_state);
	}
}

/**
 * @brief 获取最后一个更新状态的引脚
 */
static encoder_pin_t Encoder_GetLastPin(){
	encoder_pin_t temp =  encoder.last_pin;
	encoder.last_pin = ENCODER_PIN_NULL;
	return temp;
}

void Encoder_lvgl_indev_cb(lv_indev_t * indev, lv_indev_data_t*data){
	(void)indev;
	encoder_pin_t			last_pin = 0;
	__attribute__((unused)) encoder_pin_state_t		last_pin_state = 1;
	
	data->enc_diff = 0;
	data->state = !encoder.up.state;
	
	last_pin = Encoder_GetLastPin();


	if(last_pin == ENCODER_PIN_NULL)return; 

	if(last_pin == ENCODER_PIN_LEFT){
		if(encoder.left.state == ENCODER_PIN_STATE_RELEASED) return;
		data->enc_diff = -1;
	}else if(last_pin == ENCODER_PIN_RIGHT){
		if(encoder.right.state == ENCODER_PIN_STATE_RELEASED) return;
		data->enc_diff = 1;	
	}else if(last_pin == ENCODER_PIN_UP){
		data->state = !encoder.up.state;
	}else{
		log_warning("未知引脚 [%d]\r\n",  last_pin);
	}
	
}
