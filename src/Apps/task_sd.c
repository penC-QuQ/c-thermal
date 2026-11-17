#include "Apps.h"
#include "task_sd.h"
#include <stdbool.h>
#include "status_bar.h"
#include "usbd_core.h"
#include "usbd.h"
#include "format_sdcard.h"

extern TaskHandle_t task_sd_handle;
extern FATFS fs;

typedef enum {
    CARD_REMOVED = 1,   // 卡已拔出
    CARD_INSERTED = 2   // 卡已插入
} card_state_t;

static volatile bool is_mounted = false;

static bool card_state_changed();
static card_state_t get_card_state();
static void card_inserted_handle();
static void card_removed_handle();

void sd_card_detect_init() {
    gpio_init_type gpio_initstruct = {0};

    crm_periph_clock_enable(CRM_SCFG_PERIPH_CLOCK, TRUE);

    /**********使能GPIO时钟**********/
    crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK,TRUE);
    /**********配置引脚**********/
    gpio_initstruct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_initstruct.gpio_mode           = GPIO_MODE_INPUT;
    gpio_initstruct.gpio_pull           = GPIO_PULL_UP;

    gpio_initstruct.gpio_pins           = GPIO_PINS_3;
    gpio_init(GPIOB,&gpio_initstruct);
}





void task_sd() {
    card_state_t state = 0;

    sd_card_detect_init();


    while(1) {

        vTaskDelay(200/portTICK_PERIOD_MS);


        if (!card_state_changed())continue;

        state = get_card_state();
        if(state == CARD_INSERTED) {
            card_inserted_handle();
        }else if(state == CARD_REMOVED) {
            card_removed_handle();
        }
    }
}


static bool card_state_changed() {
    static flag_status data = SET;
    flag_status new_data;
    
    new_data = gpio_input_data_bit_read(GPIOB,  GPIO_PINS_3);
    if(data != new_data) {
        data = new_data;
        return true;
    } else {
        return false;
    }
}


static card_state_t get_card_state() {
    flag_status data;
    card_state_t state;

    data = gpio_input_data_bit_read(GPIOB,  GPIO_PINS_3);
    if (data == SET) {
        state = CARD_REMOVED;
    } else {
        state = CARD_INSERTED;
    }
    return state;
}

static void format_dialog_async_cb(void *user_data) {
    (void)user_data;
    show_format_SDcard_dialog();
}

static void card_inserted_handle() {
    FRESULT fr;

    log_info("SD卡插入\r\n");

    fr = f_mount(&fs,  "",  1);
    if (fr == FR_OK) {
        log_info("sd卡挂载成功\r\n");

        is_mounted = true;

        log_info("usb_reset\r\n");
        usbd_reset();

        status_bar_updata_sd_card_ico(true);
    } else if (fr == FR_NO_FILESYSTEM) {
        log_info("SD卡没有有效的FAT文件系统\r\n");
        is_mounted = false;
        status_bar_updata_sd_card_ico(false);
        lv_lock();
        lv_async_call(format_dialog_async_cb, NULL);
        lv_unlock();
    } else {
        log_warning("sd卡挂载失败[%d]\r\n", fr);
        is_mounted = false;
        status_bar_updata_sd_card_ico(false);
    }
}

static void card_removed_handle() {
    log_info("SD卡拔出\r\n");
    f_unmount("");

    is_mounted = false;

    log_info("usb_reset\r\n");
    usbd_reset();

    status_bar_updata_sd_card_ico(false);
}

bool task_sd_is_mounted() {
    return is_mounted;
}