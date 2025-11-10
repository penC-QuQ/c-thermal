#include "image.h"
#include "ff.h"
#include "log.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#define STBIW_ASSERT(x) {if(!x)log_error("STBIW_ASSERT[%d]\r\n",  x);  while(1);}
#include "stb_image_write.h"

extern FATFS fs;

static void stbi_write_cb(void *context, void *data, int size);

int32_t image_save(char* path,  void* data) {
    FRESULT fr;
    
    FIL file;
    

    fr = f_open(&file,  path,  FA_CREATE_ALWAYS | FA_WRITE | FA_READ);
    if (fr != FR_OK) {
        log_warning("图像打开失败,[%d]\r\n",  fr);
        return fr;
    } 
    stbi_write_jpg_to_func(stbi_write_cb,  &file,  32,  24,  3,  data,  100);

    fr = f_close(&file);
    if (fr != FR_OK) {
        log_warning("图像关闭失败,[%d]\r\n",  fr);
        return fr;
    } 

    return IMAGE_STATUS_OK;
}

static void stbi_write_cb(void *context, void *data, int size) {
    FRESULT fr;
    int bw;
    FIL* file = (FIL*)context;

    fr = f_write(file,  data,  size,  &bw);
    if (fr != FR_OK) {
        log_warning("图像写入失败，[%d]\r\n",  fr);
    } 
}


void image_list() {

}
