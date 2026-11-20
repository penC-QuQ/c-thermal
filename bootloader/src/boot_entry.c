#include "boot_entry.h"
#include "board_api.h"
#include "boot_flag.h"
#include "at32f435_437.h"

#define ENCODER_DEBOUNCE_MS 20u
#define ENCODER_HOLD_MS     1000u

static uint32_t bpr_read(uint32_t index) {
    return ertc_bpr_data_read((ertc_dt_type)index);
}

static void bpr_write(uint32_t index, uint32_t value) {
    ertc_bpr_data_write((ertc_dt_type)index, value);
}

/* 按住编码器中键约 1 秒强制进 UF2，中途松开则按正常启动 */
static bool encoder_key_hold(void) {
    uint32_t start;

    if (!board_encoder_key_down()) {
        return false;
    }

    board_delay_ms(ENCODER_DEBOUNCE_MS);
    if (!board_encoder_key_down()) {
        return false;
    }

    start = board_millis();
    while (board_encoder_key_down()) {
        if ((board_millis() - start) >= ENCODER_HOLD_MS) {
            return true;
        }
    }
    return false;
}

bool boot_entry_should_enter_uf2(void) {
    uint32_t attempts;
    uint32_t streak;

    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_battery_powered_domain_access(TRUE);
    board_delay_ms(1);

    /* 连续看门狗复位计数：上电/复位键清零，软件复位保持 */
    streak = bpr_read(BPR_WDT_STREAK_INDEX);
    if (streak > 100u) {
        streak = 0;
    }
    if (board_reset_from_wdt()) {
        streak++;
    } else if (board_reset_from_power()) {
        streak = 0;
    }
    bpr_write(BPR_WDT_STREAK_INDEX, streak);
    crm_flag_clear(CRM_ALL_RESET_FLAG);

    if (bpr_read(BPR_FORCE_INDEX) == BPR_MAGIC) {
        bpr_write(BPR_FORCE_INDEX, 0);
        return true;
    }

    if (!board_app_valid()) {
        return true;
    }

    if (encoder_key_hold()) {
        return true;
    }

    if (streak >= WDT_STREAK_LIMIT) {
        return true;
    }

    attempts = bpr_read(BPR_ATTEMPT_INDEX);
    if (attempts > ATTEMPT_LIMIT) {
        return true;
    }
    bpr_write(BPR_ATTEMPT_INDEX, attempts + 1);

    return false;
}

/* 成功写入新 App 后清零看门狗计数，避免升级完仍停在 UF2 */
void boot_entry_clear_wdt_streak(void) {
    bpr_write(BPR_WDT_STREAK_INDEX, 0);
}
