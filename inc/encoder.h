#ifndef __ENCODER_H_
#define __ENCODER_H_

#include "lvgl.h"

#define LEFT_PIN    GPIO_PINS_10
#define RIGHT_PIN   GPIO_PINS_11
#define UP_PIN      GPIO_PINS_12

typedef enum encoder_pin {
    ENCODER_PIN_NULL = -1,
    ENCODER_PIN_LEFT = 0,
    ENCODER_PIN_RIGHT,
    ENCODER_PIN_UP
}encoder_pin_t;

typedef enum encoder_pin_state {
    ENCODER_PIN_STATE_PRESS = 0,
    ENCODER_PIN_STATE_RELEASED
}encoder_pin_state_t;

void Encoder_Init();
void Encoder_SetState(encoder_pin_t pin ,encoder_pin_state_t state);
encoder_pin_t Encoder_GetLastPin();
void Encoder_lvgl_indev_cb(lv_indev_t * indev, lv_indev_data_t*data);

#endif