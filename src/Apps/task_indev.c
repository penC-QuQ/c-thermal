#include "Apps.h"
#include "task_indev.h"
#include "power.h"
#include "watchdog.h"

void task_indev(){

    while(1){
        watchdog_task_alive(WDG_TASK_INDEV);
        /* 拨轮 */
        Encoder_SetState(ENCODER_PIN_LEFT ,(encoder_pin_state_t)gpio_input_data_bit_read(GPIOB,LEFT_PIN));
        Encoder_SetState(ENCODER_PIN_RIGHT ,(encoder_pin_state_t)gpio_input_data_bit_read(GPIOB,RIGHT_PIN));
        Encoder_SetState(ENCODER_PIN_UP ,(encoder_pin_state_t)gpio_input_data_bit_read(GPIOB,UP_PIN));

        /* 电源键 */
        Power_Handle(5);

        vTaskDelay(5);
    }
}
