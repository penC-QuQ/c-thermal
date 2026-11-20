#include "image.h"
#include "ff.h"
#include "log.h"
#include <stdbool.h>
#include <string.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#define STBIW_ASSERT(x) {if(!x)log_error("STBIW_ASSERT[%d]\r\n",  x);  while(1);}
#include "stb_image_write.h"

extern FATFS fs;
static uint16_t total = 0;      //图片总数
static uint16_t current = 0;    //当前图片索引
static char path[256];
static char last_fname[256];    //扫描总数时缓存的最后一个文件名
static bool has_cached_last = false;

static void stbi_write_cb(void *context, void *data, int size);

int32_t image_save(char* path,  void* data) {
    FRESULT fr;
    
    FIL file;
    

    fr = f_open(&file,  path,  FA_CREATE_ALWAYS | FA_WRITE | FA_READ);
    if (fr != FR_OK) {
        log_warning("图像打开失败,[%d]\r\n",  fr);
        return fr;
    } 
    stbi_write_bmp_to_func(stbi_write_cb,  &file,  32,  24,  3,  data);

    fr = f_close(&file);
    if (fr != FR_OK) {
        log_warning("图像关闭失败,[%d]\r\n",  fr);
        return fr;
    } 

    return IMAGE_STATUS_OK;
}

static void stbi_write_cb(void *context, void *data, int size) {
    FRESULT fr;
    UINT bw;
    FIL* file = (FIL*)context;

    fr = f_write(file,  data,  size,  &bw);
    if (fr != FR_OK) {
        log_warning("图像写入失败，[%d]\r\n",  fr);
    } 
}

static uint16_t scan_image_total() {
    FRESULT fr;
    DIR dir;
    FILINFO fno;

    has_cached_last = false;
    fr = f_findfirst(&dir, &fno, "/", "*.bmp");
    log_info("开始计算图片总数\r\n");
    while(fr == FR_OK && fno.fname[0]) {
        total++;
        snprintf(last_fname, sizeof(last_fname), "%s", fno.fname);
        has_cached_last = true;
        fr = f_findnext(&dir, &fno);
    }
    f_closedir(&dir);
    log_info("图片总数：%d\r\n", total);

    return total;
}


void image_init() {
    total = 0;
    current = scan_image_total();
}

char* image_get_next() {
    FRESULT fr;
    DIR dir;
    FILINFO fno;
    uint16_t count = 0;
    
    if(current == 0) return NULL;
    current--;

    /* 刚扫完总数的最后一张就是相册首屏，直接用缓存，省掉第二次全盘扫描 */
    if(has_cached_last && current == total - 1) {
        has_cached_last = false;
        snprintf(path, sizeof(path), "S:%s", last_fname);
        log_info("图片%d：%s\r\n",current , path);
        return path;
    }
    has_cached_last = false;

    fr = f_findfirst(&dir, &fno, "/", "*.bmp");

    if(fr != FR_OK) return NULL;

    while(fr == FR_OK && fno.fname[0]) {
        if(count == current) {
            break;
        }
        count++;
        fr = f_findnext(&dir, &fno);
    }
    f_closedir(&dir);

    snprintf(path, sizeof(path), "S:%s", fno.fname);
    log_info("图片%d：%s\r\n",current , path);
    return path;
}

char* image_get_last() {
    FRESULT fr;
    DIR dir;
    FILINFO fno;
    uint16_t count = 0;
    
    if(total == 0 || current >= total-1) return NULL;
    current++;

    fr = f_findfirst(&dir, &fno, "/", "*.bmp");

    if(fr != FR_OK) return NULL;

    while(fr == FR_OK && fno.fname[0]) {
        if(count == current) {
            break;
        }
        count++;
        fr = f_findnext(&dir, &fno);
    }
    f_closedir(&dir);

    snprintf(path, sizeof(path), "S:%s", fno.fname);
    log_info("图片%d：%s\r\n",current , path);
    return path;
}

uint16_t image_get_total() {
    return total;
}

uint16_t image_get_current() {
    return total - current;
}