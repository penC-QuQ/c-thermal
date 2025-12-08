#include "Apps.h"
#include "UI.h"
#include <stdbool.h>

extern TaskHandle_t task_sd_handle;
extern FATFS fs;

typedef enum {
    CARD_REMOVED = 1,   // 卡已拔出
    CARD_INSERTED = 2   // 卡已插入
} card_state_t;

static bool card_state_changed();

void sd_card_detect_init() {
    gpio_init_type gpio_initstruct = {0};
    exint_init_type exint_init_struct = {0};

    crm_periph_clock_enable(CRM_SCFG_PERIPH_CLOCK, TRUE);

    /* scfg_exint_line_config(SCFG_PORT_SOURCE_GPIOB, SCFG_PINS_SOURCE3);

    exint_default_para_init(&exint_init_struct);
    exint_init_struct.line_enable = TRUE;
    exint_init_struct.line_mode = EXINT_LINE_INTERRUPT;
    exint_init_struct.line_select = EXINT_LINE_3;
    exint_init_struct.line_polarity = EXINT_TRIGGER_BOTH_EDGE;
    exint_init(&exint_init_struct); */

    
    /**********使能GPIO时钟**********/
    crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK,TRUE);
    /**********配置引脚**********/
    gpio_initstruct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_initstruct.gpio_mode           = GPIO_MODE_INPUT;
    gpio_initstruct.gpio_pull           = GPIO_PULL_UP;

    gpio_initstruct.gpio_pins           = GPIO_PINS_3;
    gpio_init(GPIOB,&gpio_initstruct);

    // nvic_irq_enable(EXINT3_IRQn, 6, 0);
}

/* void EXINT3_IRQHandler(void) {
    flag_status flag = 0;
    flag_status data = 0;

    flag = exint_interrupt_flag_get(EXINT_LINE_3);
    if(flag == SET) {
        data = gpio_input_data_bit_read(GPIOB,  GPIO_PINS_3);
        if(data == SET) {
            log_info("SD卡拔出\r\n");
            xTaskNotifyFromISR(task_sd_handle,  CARD_REMOVED,  eSetValueWithOverwrite,  NULL);
        }else if(data == RESET) {
            log_info("SD卡插入\r\n");
            xTaskNotifyFromISR(task_sd_handle,  CARD_INSERTED,  eSetValueWithOverwrite,  NULL);
        }
        
    }
    exint_flag_clear(EXINT_LINE_3);
} */



void task_sd() {
    card_state_t state = 0;
    FRESULT fr;
    flag_status data;

    
    sd_card_detect_init();
    


    while(1) {
        // state = ulTaskNotifyTake(pdTRUE,  portMAX_DELAY);

        vTaskDelay(200/portTICK_PERIOD_MS);


        if (!card_state_changed())continue;


        data = gpio_input_data_bit_read(GPIOB,  GPIO_PINS_3);
        if (data == SET) {
            state = CARD_REMOVED;
        } else {
            state = CARD_INSERTED;
        }


        if(state == CARD_INSERTED) {
            log_info("SD卡插入\r\n");
            fr = f_mount(&fs,  "1:",  1);
            if (fr == FR_OK) {
                log_info("sd卡挂载成功\r\n", fr);
            } else if (fr == FR_NO_FILESYSTEM) {
                log_info("SD卡没有有效的FAT文件系统\r\n");
                show_format_SDcard_dialog();
            } else if (fr != FR_OK){
                log_warning("sd卡挂载失败[%d]\r\n", fr);
            }
        }else if(state == CARD_REMOVED) {
            log_info("SD卡拔出\r\n");
            f_unmount("1:");
        }
    }
}


static bool card_state_changed() {
    static flag_status data;
    flag_status new_data;
    
    new_data = gpio_input_data_bit_read(GPIOB,  GPIO_PINS_3);
    if(data != new_data) {
        data = new_data;
        return true;
    } else {
        return false;
    }
}