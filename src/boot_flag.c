#include "boot_flag.h"
#include "at32f435_437.h"
#include "at32f435_437_board.h"
#include "version.h"

#define BPR_VERSION_MAGIC   0x5A000000u

static void boot_flag_bpr_access(void) {
    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_battery_powered_domain_access(TRUE);
}

static uint32_t boot_flag_bpr_read(uint32_t index) {
    boot_flag_bpr_access();
    /* Boot 早期 ERTC 备份域刚上电，稍等再读避免读到旧值 */
    delay_ms(1);
    return ertc_bpr_data_read((ertc_dt_type)index);
}

static void boot_flag_bpr_write(uint32_t index, uint32_t value) {
    boot_flag_bpr_access();
    ertc_bpr_data_write((ertc_dt_type)index, value);
}

static uint32_t boot_flag_version_mark(void) {
    return BPR_VERSION_MAGIC |
           ((uint32_t)C_THERMAL_VERSION_MAJOR << 16) |
           ((uint32_t)C_THERMAL_VERSION_MINOR << 8) |
           (uint32_t)C_THERMAL_VERSION_PATCH;
}

/* 请求重启进 UF2：置 BPR 标志后复位，Bootloader 启动时读取并清除 */
void boot_flag_request_uf2(void) {
    boot_flag_bpr_write(BPR_APP_BOOT_INDEX, BPR_MAGIC);
    boot_flag_bpr_write(BPR_FORCE_INDEX, BPR_MAGIC);
    NVIC_SystemReset();
}

/* 异常与栈溢出统一走这里，下次启动由 Bootloader 接管 */
void boot_flag_panic(void) {
    boot_flag_request_uf2();
}

/* 记录首个触发 panic 的任务编号（写入任务编号 + 1，0 表示未知），复位后由工具读取定位 */
void boot_flag_mark_panic_task(uint32_t task) {
    boot_flag_bpr_write(BPR_PANIC_TASK_INDEX, task + 1u);
}

/* App 初始化完成，清零连续启动计数，并清掉上一次的 panic 任务记录 */
void boot_flag_mark_app_ok(void) {
    boot_flag_bpr_write(BPR_ATTEMPT_INDEX, 0);
    boot_flag_bpr_write(BPR_PANIC_TASK_INDEX, 0);
    boot_flag_bpr_write(BPR_APP_BOOT_INDEX, 0);
    boot_flag_bpr_write(BPR_SHUTDOWN_INDEX, 0);
    boot_flag_mark_app_version();
}

/* 请求复位后由 Bootloader 直接回跳 App（不进入 UF2） */
void boot_flag_request_app_reset(void) {
    boot_flag_bpr_write(BPR_APP_BOOT_INDEX, BPR_MAGIC);
    NVIC_SystemReset();
}

/* 升级回跳、版本变化或看门狗复位时跳过开机长按检测 */
bool boot_flag_skip_power_on(void) {
    if (boot_flag_bpr_read(BPR_APP_BOOT_INDEX) == BPR_MAGIC) {
        return true;
    }
    if (boot_flag_bpr_read(BPR_VERSION_INDEX) != boot_flag_version_mark()) {
        return true;
    }
    if (boot_flag_bpr_read(BPR_WDT_STREAK_INDEX) > 0u) {
        return true;
    }
    return false;
}

/* 主动关机后若因看门狗复位醒来，直接回到待机，不要求长按 */
bool boot_flag_should_stay_off(void) {
    uint32_t streak;

    if (boot_flag_bpr_read(BPR_SHUTDOWN_INDEX) != BPR_MAGIC) {
        return false;
    }

    streak = boot_flag_bpr_read(BPR_WDT_STREAK_INDEX);
    if (streak > 0u) {
        boot_flag_bpr_write(BPR_WDT_STREAK_INDEX, 0);
        return true;
    }

    boot_flag_bpr_write(BPR_SHUTDOWN_INDEX, 0);
    return false;
}

/* 记录主动关机状态，并清零启动计数，避免短按开机累积进 UF2 */
void boot_flag_mark_clean_off(void) {
    boot_flag_bpr_write(BPR_SHUTDOWN_INDEX, BPR_MAGIC);
    boot_flag_bpr_write(BPR_ATTEMPT_INDEX, 0);
    boot_flag_bpr_write(BPR_PANIC_TASK_INDEX, 0);
    boot_flag_bpr_write(BPR_APP_BOOT_INDEX, 0);
    boot_flag_bpr_write(BPR_WDT_STREAK_INDEX, 0);
}

/* 写当前固件版本标记 */
void boot_flag_mark_app_version(void) {
    boot_flag_bpr_write(BPR_VERSION_INDEX, boot_flag_version_mark());
}
