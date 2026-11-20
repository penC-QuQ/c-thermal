#ifndef __BOOT_ENTRY_H_
#define __BOOT_ENTRY_H_

#include <stdbool.h>

/* 返回 true 表示留在 UF2 模式，false 表示可以跳 App */
bool boot_entry_should_enter_uf2(void);
void boot_entry_clear_wdt_streak(void);

#endif
