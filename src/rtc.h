#ifndef __RTC_H_
#define __RTC_H_

#include "at32f435_437_ertc.h"

typedef ertc_time_type rtc_time_t;

void rtc_init();
void rtc_print();
rtc_time_t rtc_get_time();
void rtc_set_date(uint8_t year, uint8_t month, uint8_t date);
void rtc_set_time(uint8_t hour, uint8_t minute);

uint32_t lick_frequency_get();
void lick_frequency_get_handle();

#endif