#include "ff.h"
#include "stddef.h"
#include "dialog.h"
#include "i18n.h"
#include "log.h"

static void format_sdcard();
static void not_format_sdcard();

void show_format_SDcard_dialog() {
    confirm_dialog_show(i18n_get(I18N_STR_INVALID_FS_TITLE), i18n_get(I18N_STR_INVALID_FS_MSG), format_sdcard, not_format_sdcard);
}

static void format_sdcard() {
    uint8_t work[FF_MAX_SS];
    FRESULT fr;

    log_info("确认格式化SD卡\r\n");

    fr = f_mkfs("0:",  NULL,  work,  FF_MAX_SS);
    if (fr == FR_OK) {
        log_info("格式化SD卡,成功!\r\n");
    } else {
        log_info("格式化SD卡,失败[%d]\r\n",  fr);
    }
}

static void not_format_sdcard() {
    log_info("取消格式化SD卡\r\n");
}

