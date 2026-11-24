#include "boot_flag.h"
#include "at32f435_437.h"

static void boot_flag_bpr_write(uint32_t index, uint32_t value) {
    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_battery_powered_domain_access(TRUE);
    ertc_bpr_data_write((ertc_dt_type)index, value);
}

/* 请求重启进 UF2：置 BPR 标志后复位，Bootloader 启动时读取并清除 */
void boot_flag_request_uf2(void) {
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
}
