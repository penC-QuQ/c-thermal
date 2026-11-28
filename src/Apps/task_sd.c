#include "Apps.h"
#include "task_sd.h"
#include <stdbool.h>
#include "status_bar.h"
#include "usbd_core.h"
#include "usbd_msc.h"
#include "usbd.h"
#include "format_sdcard.h"
#include "i18n.h"
#include "snackbar.h"
#include "diskio.h"
#include <stdio.h>
#include <string.h>

extern TaskHandle_t task_sd_handle;
extern FATFS fs;

typedef enum {
    CARD_REMOVED = 1,   // 卡已拔出
    CARD_INSERTED = 2   // 卡已插入
} card_state_t;

typedef enum {
    PHOTO_JOB_IDLE = 0,
    PHOTO_JOB_FILLING,
    PHOTO_JOB_READY,
    PHOTO_JOB_WRITING
} photo_job_state_t;

typedef struct {
    RGB888_t rgb[768];
    int16_t temps[768];
    image_tail_t tail;
    rtc_time_t capture_time;
    bool has_tail;
} photo_job_t;

static volatile bool is_mounted = false;
static volatile bool format_requested = false;
static flag_status card_detect_last = SET;
static photo_job_t photo_job;
static uint8_t photo_bmp_rgb[768 * 3];
static volatile photo_job_state_t photo_job_state = PHOTO_JOB_IDLE;
static volatile TickType_t photo_enqueue_tick = 0;
static volatile uint32_t photo_last_write_ms = 0;

static bool card_state_changed();
static card_state_t get_card_state();
static void card_inserted_handle();
static void card_removed_handle();
static void card_recover_handle();
static void format_card_handle();
static void format_result_async_cb(void *user_data);
static void format_dialog_async_cb(void *user_data);
static void photo_job_process(void);
static bool generate_photo_filename(char *path_buffer, uint32_t size, const rtc_time_t *time);
static void photo_error_async_cb(void *user_data);
static void photo_save_done_async_cb(void *user_data);
static void photo_save_hide_loading_async_cb(void *user_data);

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





void task_sd_premount(void) {
    diskio_init();
    sd_card_detect_init();
    if (get_card_state() == CARD_INSERTED) {
        if (f_mount(&fs, "", 1) == FR_OK) {
            log_info("sd卡挂载成功\r\n");
            is_mounted = true;
            /* 记录当前卡检测引脚为已插入状态，避免 task_sd 启动后重复挂载 */
            card_detect_last = RESET;
        }
    }
}

void task_sd_request_format(void) {
    format_requested = true;
}

bool task_sd_photo_is_busy(void)
{
    return photo_job_state != PHOTO_JOB_IDLE;
}

bool task_sd_photo_enqueue(const RGB888_t *rgb, const int16_t *temps, const image_tail_t *tail, const rtc_time_t *capture_time)
{
    if (rgb == NULL || temps == NULL || capture_time == NULL) return false;

    taskENTER_CRITICAL();
    if (photo_job_state != PHOTO_JOB_IDLE) {
        taskEXIT_CRITICAL();
        return false;
    }
    photo_job_state = PHOTO_JOB_FILLING;
    taskEXIT_CRITICAL();

    memcpy(photo_job.rgb, rgb, sizeof(photo_job.rgb));
    memcpy(photo_job.temps, temps, sizeof(photo_job.temps));
    photo_job.has_tail = (tail != NULL);
    if (tail != NULL) {
        photo_job.tail = *tail;
    } else {
        memset(&photo_job.tail, 0, sizeof(photo_job.tail));
    }
    photo_job.capture_time = *capture_time;

    photo_enqueue_tick = xTaskGetTickCount();

    taskENTER_CRITICAL();
    photo_job_state = PHOTO_JOB_READY;
    taskEXIT_CRITICAL();

    if (task_sd_handle != NULL) {
        xTaskNotifyGive(task_sd_handle);
    }
    return true;
}

static bool generate_photo_filename(char *path_buffer, uint32_t size, const rtc_time_t *time)
{
    FRESULT fr;
    FILINFO fno;
    uint16_t cnt = 1;

    snprintf(path_buffer, size, "IMG_20%02d_%02d_%02d_%02d%02d%02d.bmp",
             time->year, time->month, time->day, time->hour, time->min, time->sec);

    while (1) {
        fr = f_stat(path_buffer, &fno);
        if (fr == FR_NO_FILE) return true;
        if (fr != FR_OK) {
            /* 不能把 f_stat 失败当成“文件名可用”，否则会覆盖同秒的已有照片 */
            log_error("generate_photo_filename [%d]\r\n", fr);
            return false;
        }
        snprintf(path_buffer, size, "IMG_20%02d_%02d_%02d_%02d%02d%02d_%d.bmp",
                 time->year, time->month, time->day, time->hour, time->min, time->sec, cnt);
        cnt++;
    }
}

static void photo_error_async_cb(void *user_data)
{
    int32_t fr = (int32_t)(intptr_t)user_data;
    char buffer[48];

    if (fr == FR_NOT_ENABLED) {
        snackbar_show(i18n_get(I18N_STR_NO_SD_CARD), 500);
        return;
    }
    snprintf(buffer, sizeof(buffer), i18n_get(I18N_STR_ERR_SAVE_IMAGE_FMT), (int)fr);
    snackbar_show(buffer, 500);
}

static void photo_save_done_async_cb(void *user_data)
{
    (void)user_data;
    uint32_t total_ms = (uint32_t)(xTaskGetTickCount() - photo_enqueue_tick) * portTICK_PERIOD_MS;

    log_info("保存图片完成，写卡%lums，总计%lums\r\n",
             (unsigned long)photo_last_write_ms, (unsigned long)total_ms);
    snackbar_show_photo_done(i18n_get(I18N_STR_PHOTO_SAVED), 700);
}

static void photo_save_hide_loading_async_cb(void *user_data)
{
    (void)user_data;
    snackbar_hide_loading();
}

static void photo_job_process(void)
{
    char path[50];
    int32_t fr;

    taskENTER_CRITICAL();
    if (photo_job_state != PHOTO_JOB_READY) {
        taskEXIT_CRITICAL();
        return;
    }
    photo_job_state = PHOTO_JOB_WRITING;
    taskEXIT_CRITICAL();

    diskio_fs_lock();
    if (!generate_photo_filename(path, sizeof(path), &photo_job.capture_time)) {
        taskENTER_CRITICAL();
        photo_job_state = PHOTO_JOB_IDLE;
        taskEXIT_CRITICAL();
        diskio_fs_unlock();

        log_warning("保存图片失败：无法分配文件名\r\n");
        lv_lock();
        lv_async_call(photo_save_hide_loading_async_cb, NULL);
        lv_async_call(photo_error_async_cb, (void *)(intptr_t)FR_DISK_ERR);
        lv_unlock();
        return;
    }
    /* STB 写 BMP 时会把输入通道反序，先按 RGB 排好，落盘后才是正确的 BGR */
    for (uint16_t i = 0; i < 768U; i++) {
        photo_bmp_rgb[i * 3U + 0U] = photo_job.rgb[i].r;
        photo_bmp_rgb[i * 3U + 1U] = photo_job.rgb[i].g;
        photo_bmp_rgb[i * 3U + 2U] = photo_job.rgb[i].b;
    }
    TickType_t save_start = xTaskGetTickCount();
    fr = image_save(path, photo_bmp_rgb,
                    photo_job.has_tail ? &photo_job.tail : NULL,
                    photo_job.has_tail ? photo_job.temps : NULL);
    photo_last_write_ms = (uint32_t)(xTaskGetTickCount() - save_start) * portTICK_PERIOD_MS;

    taskENTER_CRITICAL();
    photo_job_state = PHOTO_JOB_IDLE;
    taskEXIT_CRITICAL();
    diskio_fs_unlock();

    /* LVGL 锁必须在 FS 锁之外获取：LVGL 任务可能正持 lv_lock 等 FS 锁 */
    if (fr == FR_OK) {
        usbd_msc_notify_media_change(0);
        lv_lock();
        lv_async_call(photo_save_done_async_cb, NULL);
        lv_unlock();
    } else {
        log_warning("保存图片错误[%d]\r\n", fr);
        lv_lock();
        if (fr == FR_NO_FILESYSTEM) {
            lv_async_call(photo_save_hide_loading_async_cb, NULL);
            lv_async_call(format_dialog_async_cb, NULL);
        } else {
            lv_async_call(photo_error_async_cb, (void *)(intptr_t)fr);
        }
        lv_unlock();
    }
}

void task_sd() {
    card_state_t state = 0;

    sd_card_detect_init();


    while(1) {

        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(200));


        if (format_requested) {
            format_requested = false;
            format_card_handle();
            /* 丢弃格式化期间收到的重复请求 */
            format_requested = false;
        }

        /* 读写出错后 sd 驱动只置标志，整卡重新初始化放到这里做，
           避免 USB MSC 任务在数据路径里被 sd_init 阻塞数秒触发看门狗。
           失败后标志会重新置位，这里用 1 s 间隔退避，避免死卡把 CPU 占满 */
        if (sd_reinit_required) {
            static TickType_t last_recover_tick = 0;
            TickType_t now = xTaskGetTickCount();

            if ((now - last_recover_tick) >= pdMS_TO_TICKS(1000)) {
                last_recover_tick = now;
                sd_reinit_required = 0;
                if (get_card_state() == CARD_INSERTED) {
                    card_recover_handle();
                } else {
                    is_mounted = false;
                    usbd_msc_notify_media_change(0);
                    status_bar_updata_sd_card_ico(false);
                }
                continue;
            }
        }

        if (card_state_changed()) {
            state = get_card_state();
            if(state == CARD_INSERTED) {
                card_inserted_handle();
            }else if(state == CARD_REMOVED) {
                card_removed_handle();
            }
        }

        photo_job_process();
    }
}


static bool card_state_changed() {
    flag_status new_data;
    
    new_data = gpio_input_data_bit_read(GPIOB,  GPIO_PINS_3);
    if(card_detect_last != new_data) {
        /* 插拔防抖：等待触点电平稳定后再确认状态变化，避免半插入触发重复初始化重试 */
        vTaskDelay(pdMS_TO_TICKS(80));
        new_data = gpio_input_data_bit_read(GPIOB,  GPIO_PINS_3);
        if(card_detect_last != new_data) {
            card_detect_last = new_data;
            return true;
        }
    }
    return false;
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
    bool show_format = false;

    log_info("SD卡插入\r\n");

    diskio_fs_lock();
    fr = f_mount(&fs,  "",  1);
    if (fr == FR_OK) {
        is_mounted = true;
    } else if (fr == FR_NO_FILESYSTEM) {
        is_mounted = false;
        show_format = true;
    } else {
        is_mounted = false;
    }
    diskio_fs_unlock();

    if (fr == FR_OK) {
        log_info("sd卡挂载成功\r\n");
        /* 通过 MSC 介质变更通知刷新容量与 UNIT ATTENTION，避免整机 USB 重枚举断流 */
        usbd_msc_notify_media_change(0);
        status_bar_updata_sd_card_ico(true);
    } else if (fr == FR_NO_FILESYSTEM) {
        log_info("SD卡没有有效的FAT文件系统\r\n");
        usbd_msc_notify_media_change(0);
        status_bar_updata_sd_card_ico(false);
        if (show_format) {
            lv_lock();
            lv_async_call(format_dialog_async_cb, NULL);
            lv_unlock();
        }
    } else {
        log_warning("sd卡挂载失败[%d]\r\n", fr);
        usbd_msc_notify_media_change(0);
        status_bar_updata_sd_card_ico(false);
    }
}

static void card_removed_handle() {
    log_info("SD卡拔出\r\n");

    diskio_fs_lock();
    f_unmount("");
    is_mounted = false;
    diskio_fs_unlock();

    usbd_msc_notify_media_change(0);

    status_bar_updata_sd_card_ico(false);
}

/* 数据路径报错后的后台恢复：只重新初始化 SDIO，保留已挂载的 FatFS 对象 */
static void card_recover_handle() {
    log_warning("SD卡通信异常，后台重新初始化\r\n");

    diskio_fs_lock();
    /* 恢复期间先让 MSC/相册看到“未就绪”，不要一边 sd_init 一边放命令进来 */
    is_mounted = false;

    if (disk_initialize(0) != 0) {
        log_warning("SD卡重新初始化失败\r\n");
        /* 卡还在但初始化失败：交给 task_sd 循环 1 s 后重试 */
        if (get_card_state() == CARD_INSERTED) {
            sd_reinit_required = 1;
        }
    } else {
        log_info("SD卡重新初始化成功\r\n");
        /* fs_type 为 0 说明 FatFS 卷已在别处被置为无效，必须重新挂载，
           否则会出现 is_mounted=true 但卷不可用 */
        if ((fs.fs_type == 0) && (get_card_state() == CARD_INSERTED)) {
            (void)f_mount(&fs, "", 1);
        }
        if ((fs.fs_type != 0) && (get_card_state() == CARD_INSERTED)) {
            is_mounted = true;
        }
    }
    diskio_fs_unlock();

    usbd_msc_notify_media_change(0);

    status_bar_updata_sd_card_ico(is_mounted);
}

static void format_result_async_cb(void *user_data) {
    if ((uintptr_t)user_data == 0U) {
        snackbar_show(i18n_get(I18N_STR_FORMAT_FAILED), 0);
    } else {
        snackbar_show(i18n_get(I18N_STR_FORMAT_COMPLETE), 0);
    }
}

static void format_card_handle() {
    static uint8_t work[FF_MAX_SS];
    FRESULT fr;
    bool success = false;

    log_info("开始格式化SD卡\r\n");

    diskio_fs_lock();
    if (is_mounted) {
        fr = f_unmount("");
        if (fr != FR_OK) {
            log_warning("卸载SD卡失败[%d]\r\n", fr);
        }
        is_mounted = false;
    }

    fr = f_mkfs("0:", NULL, work, FF_MAX_SS);
    if (fr == FR_OK) {
        log_info("格式化SD卡成功\r\n");
        fr = f_mount(&fs, "", 1);
        if (fr == FR_OK) {
            log_info("格式化后挂载SD卡成功\r\n");
            success = true;
        } else {
            log_warning("格式化后挂载SD卡失败[%d]\r\n", fr);
        }
    } else {
        log_warning("格式化SD卡失败[%d]\r\n", fr);
    }

    is_mounted = success;
    diskio_fs_unlock();

    usbd_msc_notify_media_change(0);

    status_bar_updata_sd_card_ico(success);

    lv_lock();
    lv_async_call(format_result_async_cb, (void *)(uintptr_t)(success ? 1U : 0U));
    lv_unlock();
}

bool task_sd_is_mounted() {
    return is_mounted;
}

uint64_t task_sd_get_capacity(void) {
    uint64_t capacity;

    if (!is_mounted) return 0;

    taskENTER_CRITICAL();
    capacity = (uint64_t)sd_card_info.card_capacity;
    taskEXIT_CRITICAL();

    return capacity;
}