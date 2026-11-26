#ifndef __SNACK_BAR_H_
#define __SNACK_BAR_H_

#include <stdint.h>
#include "colour.h"

void snackbar_show(const char* text,  uint32_t time);
void snackbar_show_short(const char* text,  uint32_t time);
void snackbar_show_loading(const char* text);
void snackbar_show_photo_loading(const char* text, const RGB888_t* thumb);
void snackbar_show_photo_done(const char* text, uint32_t time);
void snackbar_hide_loading(void);

#endif 