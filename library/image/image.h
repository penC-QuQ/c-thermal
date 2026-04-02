#ifndef __IMAGE_H_
#define __IMAGE_H_

#include <stdint.h>

typedef enum {
    IMAGE_STATUS_OK = 0,
}image_status_t;

int32_t image_save(char* path,  void* data);

void image_init();
char* image_get_next();

#endif