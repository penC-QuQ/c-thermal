#ifndef __SNACK_BAR_H_
#define __SNACK_BAR_H_

#include <stdint.h>

void snackbar_show(const char* text,  uint32_t time);
void snackbar_show_loading(const char* text);

#endif 