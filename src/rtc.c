#include "rtc.h"
#include <stdbool.h>
#include "log.h"
#include "ff.h"

static inline bool rtc_is_initialized();
static void rtc_config();

void rtc_init() {
    if(rtc_is_initialized()) {
        log_info("rtc已初始化\r\n");
        return;
    }
    log_info("rtc初始化中...\r\n");
    rtc_config();
}


static inline bool rtc_is_initialized() {
    return (ertc_bpr_data_read(ERTC_DT1) == 0x1234);
}


static void rtc_config() {
    __IO uint16_t ertc_clk_div_a = 0;
    __IO uint16_t ertc_clk_div_b = 0;

    /* enable the pwc clock interface */
    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);

    /* allow access to ertc */
    pwc_battery_powered_domain_access(TRUE);

    /* reset ertc domain */
    crm_battery_powered_domain_reset(TRUE);
    crm_battery_powered_domain_reset(FALSE);

    /* enable the lick osc */
    crm_clock_source_enable(CRM_CLOCK_SOURCE_LICK, TRUE);

    /* wait till lick is ready */
    while(crm_flag_get(CRM_LICK_STABLE_FLAG) == RESET)
    {
    }

    /* select the ertc clock source */
    crm_ertc_clock_select(CRM_ERTC_CLOCK_LICK);

    /* ertc second(1hz) = ertc_clk(lick) / (ertc_clk_div_a + 1) * (ertc_clk_div_b + 1) */
    ertc_clk_div_b = 319;
    ertc_clk_div_a = 124;


    /* enable the ertc clock */
    crm_ertc_clock_enable(TRUE);

    /* deinitializes the ertc registers */
    ertc_reset();

    /* wait for ertc registers update */
    ertc_wait_update();

    /* configure the ertc divider */
    ertc_divider_set(ertc_clk_div_a, ertc_clk_div_b);

    /* configure the ertc hour mode */
    ertc_hour_mode_set(ERTC_HOUR_MODE_24);

    /* set date: 2026-03-01 */
    ertc_date_set(26, 3, 1, 7);

    /* set time: 12:00:00 */
    ertc_time_set(12, 0, 0, ERTC_AM);

    /* set the alarm 12:00:10 */
    ertc_alarm_mask_set(ERTC_ALA, ERTC_ALARM_MASK_DATE_WEEK);
    ertc_alarm_week_date_select(ERTC_ALA, ERTC_SLECT_DATE);
    ertc_alarm_set(ERTC_ALA, 1, 12, 0, 10, ERTC_AM);

    /* enable ertc alarm a interrupt */
    ertc_interrupt_enable(ERTC_ALA_INT, TRUE);

    /* enable the alarm */
    ertc_alarm_enable(ERTC_ALA, TRUE);

    ertc_flag_clear(ERTC_ALAF_FLAG);

    /* indicator for the ertc configuration */
    ertc_bpr_data_write(ERTC_DT1, 0x1234);
}

void rtc_print() {
    ertc_time_type time;
    ertc_calendar_get(&time);

    log_info("%d-%d-%d %d:%d:%d\r\n", time.year, time.month, time.day, time.hour, time.min, time.sec);
}

rtc_time_t rtc_get_time() {
    ertc_time_type time;
    ertc_calendar_get(&time);
    return (rtc_time_t)time;
}

void rtc_set_date(uint8_t year, uint8_t month, uint8_t date) {
    error_status error;

    /* enable the pwc clock interface */
    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);

    /* allow access to ertc */
    pwc_battery_powered_domain_access(TRUE);

    error = ertc_date_set(year, month, date, 7);
    if(error != SUCCESS) {
        log_error("ertc_date_set\r\n");
        return;
    }

    log_info("设置日期为 %d年 %d月 %d日\r\n", year+2000, month, date);
}

void rtc_set_time(uint8_t hour, uint8_t minute) {
    error_status error;

    /* enable the pwc clock interface */
    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);

    /* allow access to ertc */
    pwc_battery_powered_domain_access(TRUE);

    error = ertc_time_set(hour, minute, 0, ERTC_24H);
    if(error != SUCCESS) {
        log_error("ertc_time_set\r\n");
        return;
    }

    log_info("设置时间为 %d 时 %d 分\r\n", hour, minute);
}


DWORD get_fattime (void)
{
    rtc_time_t time = rtc_get_time();

    return (DWORD)(time.year + 20) << 25 |
           (DWORD)time.month << 21 |
           (DWORD)time.day << 16 |
           (DWORD)time.hour << 11 |
           (DWORD)time.min << 5 |
           (DWORD)time.sec >> 1;
}