#ifndef __BOOT_FLAG_H_
#define __BOOT_FLAG_H_

#include <stdint.h>

/* Flash 分区：Bootloader 0x08000000(64KB) + App 0x08010000(958KB) + 设置区最后 2KB */
#define BOOT_START          0x08000000u
#define BOOT_SIZE           0x00010000u
#define APP_START           0x08010000u
#define APP_END             0x080FF800u
#define SETTINGS_ADDR       0x080FF800u
#define FLASH_SECTOR        2048u
#define APP_SIZE            (APP_END - APP_START)

/* ERTC BPR 枚举值：ERTC_DT10 = 9（强制进 UF2），ERTC_DT11 = 10（连续启动计数），ERTC_DT12 = 11（连续看门狗复位），ERTC_DT13 = 12（panic 任务编号） */
#define BPR_FORCE_INDEX     9u
#define BPR_ATTEMPT_INDEX   10u
#define BPR_WDT_STREAK_INDEX 11u
#define BPR_PANIC_TASK_INDEX 12u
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
#endif
