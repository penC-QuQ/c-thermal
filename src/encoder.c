/**
 * 这是拨轮的驱动捏
 */

#include "encoder.h"
#include "at32f435_437_board.h"
#include "log.h"
#include "lvgl.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include <stdbool.h>

#define ENCODER_DIFF_MAX                4
#define ENCODER_REPEAT_DELAY_MS         350U
#define ENCODER_REPEAT_INTERVAL_MS      110U
#define ENCODER_ACCEL_HOLD_MS           1500U
#define ENCODER_ACCEL_INTERVAL_MS       60U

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
	TickType_t press_tick;
	TickType_t last_repeat_tick;
	bool repeating;
} encoder_key_t;

typedef struct encoder {
	encoder_key_t left;
	encoder_key_t right;
	encoder_key_t up;
	int16_t enc_diff_acc;
}encoder_t;

static encoder_t encoder = {
	.left.state = ENCODER_PIN_STATE_RELEASED,
	.up.state = ENCODER_PIN_STATE_RELEASED,
	.right.state = ENCODER_PIN_STATE_RELEASED,
	.enc_diff_acc = 0,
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

/**
 * @brief 累计编码器步进量（任务间临界区保护）
 * @param delta 步进增量（-1 或 +1）
 * @param is_repeat 是否来自长按连发（为 true 时仅在未消费差值为 0 时写入，防止慢页面积压）
 */
static void add_enc_diff(int16_t delta, bool is_repeat) {
	taskENTER_CRITICAL();
	if (is_repeat) {
		if (encoder.enc_diff_acc == 0) {
			encoder.enc_diff_acc = delta;
		}
	} else {
		int16_t next = (int16_t)(encoder.enc_diff_acc + delta);
		if (next > ENCODER_DIFF_MAX) {
			next = ENCODER_DIFF_MAX;
		} else if (next < -ENCODER_DIFF_MAX) {
			next = -ENCODER_DIFF_MAX;
		}
		encoder.enc_diff_acc = next;
	}
	taskEXIT_CRITICAL();
}

/**
 * @brief 处理左/右方向持续按住时的长按连发与两段加速
 * @param pin 编码器引脚
 * @param key 引脚状态结构体
 * @param now 当前系统 tick
 */
static void handle_long_press_repeat(encoder_pin_t pin, encoder_key_t *key, TickType_t now) {
	if (pin != ENCODER_PIN_LEFT && pin != ENCODER_PIN_RIGHT) {
		return;
	}

	// 确认键按下或左右同时触发时不连发，释放确认键后重新开始计时间隔
	if (encoder.up.state == ENCODER_PIN_STATE_PRESS ||
	    (encoder.left.state == ENCODER_PIN_STATE_PRESS &&
	     encoder.right.state == ENCODER_PIN_STATE_PRESS)) {
		key->last_repeat_tick = now;
		return;
	}

	int16_t delta = (pin == ENCODER_PIN_LEFT) ? -1 : 1;
	uint32_t held_ms = (uint32_t)(now - key->press_tick) * portTICK_PERIOD_MS;

	if (!key->repeating) {
		if (held_ms >= ENCODER_REPEAT_DELAY_MS) {
			key->repeating = true;
			key->last_repeat_tick = now;
			add_enc_diff(delta, true);
		}
		return;
	}

	uint32_t interval_ms = (held_ms >= ENCODER_ACCEL_HOLD_MS)
	                       ? ENCODER_ACCEL_INTERVAL_MS
	                       : ENCODER_REPEAT_INTERVAL_MS;
	uint32_t since_rep_ms = (uint32_t)(now - key->last_repeat_tick) * portTICK_PERIOD_MS;

	if (since_rep_ms >= interval_ms) {
		key->last_repeat_tick = now;
		add_enc_diff(delta, true);
	}
}

void Encoder_SetState(encoder_pin_t pin ,encoder_pin_state_t state) {
	encoder_key_t *key = get_key(pin);
	TickType_t now = xTaskGetTickCount();

	if(key == NULL) return;

	switch(key->debounce_state) {
		case ENCODER_DEBOUNCE_IDLE:
			if(key->state != state) {
				key->debounce_state = ENCODER_DEBOUNCE_DELAY;
			} else if(key->state == ENCODER_PIN_STATE_PRESS) {
				handle_long_press_repeat(pin, key, now);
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
				if(state == ENCODER_PIN_STATE_PRESS) {
					key->press_tick = now;
					key->last_repeat_tick = now;
					key->repeating = false;
					if(pin == ENCODER_PIN_LEFT) {
						add_enc_diff(-1, false);
					} else if(pin == ENCODER_PIN_RIGHT) {
						add_enc_diff(1, false);
					}
				} else {
					key->repeating = false;
				}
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

void Encoder_lvgl_indev_cb(lv_indev_t * indev, lv_indev_data_t*data){
	(void)indev;

	taskENTER_CRITICAL();
	data->enc_diff = encoder.enc_diff_acc;
	encoder.enc_diff_acc = 0;
	data->state = (encoder.up.state == ENCODER_PIN_STATE_PRESS)
	              ? LV_INDEV_STATE_PRESSED
	              : LV_INDEV_STATE_RELEASED;
	taskEXIT_CRITICAL();
}
