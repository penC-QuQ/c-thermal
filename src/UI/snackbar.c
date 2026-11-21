#include "snackbar.h"
#include "status_bar.h"

void snackbar_show(const char* text,  uint32_t time) {
    status_bar_notify_show(text, time);
}

void snackbar_show_loading(const char* text) {
    status_bar_notify_show_loading(text);
}
