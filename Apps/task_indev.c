#include "Apps.h"
#include "task_indev.h"
#include "power.h"

void task_indev(){

    while(1){
        /* 拨轮 */
        Encoder_SetState(ENCODER_PIN_LEFT ,(encoder_pin_state_t)gpio_input_data_bit_read(GPIOB,LEFT_PIN));
        Encoder_SetState(ENCODER_PIN_RIGHT ,(encoder_pin_state_t)gpio_input_data_bit_read(GPIOB,RIGHT_PIN));
        Encoder_SetState(ENCODER_PIN_UP ,(encoder_pin_state_t)gpio_input_data_bit_read(GPIOB,UP_PIN));

        /* 电源键 */
        Power_Handle(5);

        vTaskDelay(5);
    }
}


void lvgl_indev_read_cb(lv_indev_t * indev, lv_indev_data_t*data) {
    int8_t power_key = Power_Get_Key_Last_State();
    if (power_key == 1) {
        data->key = LV_KEY_POWER;
        data->state = LV_INDEV_STATE_PRESSED;
    } else if (power_key == 0) {
        data->key = LV_KEY_POWER;
        data->state = LV_INDEV_STATE_RELEASED;
    }

    Encoder_lvgl_indev_cb(indev,  data);
}