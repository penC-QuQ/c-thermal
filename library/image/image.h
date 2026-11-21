#ifndef __IMAGE_H_
#define __IMAGE_H_

#include <stdint.h>

typedef enum {
    IMAGE_STATUS_OK = 0,
}image_status_t;

int32_t image_save(char* path,  void* data);
int32_t image_load_rgb565(const char *path, uint16_t *dst, uint16_t dst_w, uint16_t dst_h);

void image_init();
char* image_get_next();
char* image_get_last();
uint16_t image_get_total();
uint16_t image_get_current();

#endif