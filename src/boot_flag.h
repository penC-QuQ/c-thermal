#ifndef __BOOT_FLAG_H_
#define __BOOT_FLAG_H_

#include <stdint.h>
#include <stdbool.h>

/* Flash 分区：Bootloader 0x08000000(64KB) + App 0x08010000(958KB) + 设置区最后 2KB */
#define BOOT_START          0x08000000u
#define BOOT_SIZE           0x00010000u
#define APP_START           0x08010000u
#define APP_END             0x080FF800u
#define SETTINGS_ADDR       0x080FF800u
#define FLASH_SECTOR        2048u
#define APP_SIZE            (APP_END - APP_START)

/* ERTC BPR 枚举值：ERTC_DT10 = 9（强制进 UF2），ERTC_DT11 = 10（连续启动计数），ERTC_DT12 = 11（连续看门狗复位），ERTC_DT13 = 12（panic 任务编号），ERTC_DT14 = 13（自动回跳 App），ERTC_DT15 = 14（版本标记），ERTC_DT16 = 15（主动关机） */
#define BPR_FORCE_INDEX     9u
#define BPR_ATTEMPT_INDEX   10u
#define BPR_WDT_STREAK_INDEX 11u
#define BPR_PANIC_TASK_INDEX 12u
#define BPR_APP_BOOT_INDEX  13u
#define BPR_VERSION_INDEX   14u
#define BPR_SHUTDOWN_INDEX  15u
#define BPR_MAGIC           0x55463221u
#define ATTEMPT_LIMIT       3u
#define WDT_STREAK_LIMIT    2u

#define UF2_FAMILY_ID       0x43544852u
#define UF2_VOLUME_LABEL    "C-THERMAL"

void boot_flag_request_uf2(void);
void boot_flag_panic(void);

/* 记录触发 panic 的任务编号 + 1（0 表示未知），写 ERTC 备份寄存器，复位后仍可读 */
void boot_flag_mark_panic_task(uint32_t task);
void boot_flag_mark_app_ok(void);

/* 请求复位后由 Bootloader 直接回跳 App，不进入 UF2 */
void boot_flag_request_app_reset(void);

/* 无需长按电源键即可启动：升级回跳、版本变化或看门狗复位 */
bool boot_flag_skip_power_on(void);

/* 主动关机后若因看门狗复位醒来，直接回到待机 */
bool boot_flag_should_stay_off(void);

/* 记录主动关机状态，并清零启动计数 */
void boot_flag_mark_clean_off(void);

/* 写当前固件版本标记 */
void boot_flag_mark_app_version(void);
#endif
