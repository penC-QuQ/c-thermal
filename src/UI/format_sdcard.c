#include "ff.h"
#include "stddef.h"
#include "dialog.h"
#include "i18n.h"
#include "log.h"
#include "snackbar.h"
#include "task_sd.h"

static void format_sdcard();
static void not_format_sdcard();

void show_format_SDcard_dialog() {
    confirm_dialog_show(i18n_get(I18N_STR_INVALID_FS_TITLE), i18n_get(I18N_STR_INVALID_FS_MSG), format_sdcard, not_format_sdcard);
}

static void format_sdcard() {
    log_info("确认格式化SD卡\r\n");

    snackbar_show_loading(i18n_get(I18N_STR_FORMATTING));
    task_sd_request_format();
}

static void not_format_sdcard() {
    log_info("取消格式化SD卡\r\n");
}

