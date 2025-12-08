#ifndef ___DIALOG_H_
#define ___DIALOG_H_

void confirm_dialog_show(const char *title, const char *message,  void (*confirm_cb)(void),  void (*cancel_cb)(void));

#endif