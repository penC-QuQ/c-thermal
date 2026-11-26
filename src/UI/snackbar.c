#include "snackbar.h"
#include "status_bar.h"

void snackbar_show(const char* text,  uint32_t time) {
    status_bar_notify_show(text, time);
}

void snackbar_show_short(const char* text,  uint32_t time) {
    status_bar_notify_show_short(text, time);
}

void snackbar_show_loading(const char* text) {
    status_bar_notify_show_loading(text);
}

void snackbar_show_photo_loading(const char* text, const RGB888_t* thumb) {
    status_bar_notify_show_photo_loading(text, thumb);
}

void snackbar_show_photo_done(const char* text, uint32_t time) {
    status_bar_notify_show_photo_done(text, time);
}

void snackbar_hide_loading(void) {
    status_bar_notify_hide_loading();
}
