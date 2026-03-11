#ifndef __RTC_H_
#define __RTC_H_

#include "at32f435_437_ertc.h"

typedef ertc_time_type rtc_time_t;

void rtc_init();
void rtc_print();
rtc_time_t rtc_get_time();

#endif