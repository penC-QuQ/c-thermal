#ifndef __IMAGE_H_
#define __IMAGE_H_

#include <stdint.h>

typedef enum {
    IMAGE_STATUS_OK = 0,
}image_status_t;

#define IMAGE_TAIL_MAGIC        0x31485443U
#define IMAGE_TAIL_VERSION      1U
#define IMAGE_TAIL_KIND         1U
#define IMAGE_TAIL_WIDTH        32U
#define IMAGE_TAIL_HEIGHT       24U
#define IMAGE_TAIL_POINTS       (IMAGE_TAIL_WIDTH * IMAGE_TAIL_HEIGHT)
#define IMAGE_TAIL_PAYLOAD_SIZE (IMAGE_TAIL_POINTS * 2U)
#define IMAGE_TAIL_SIZE         40U

#define IMAGE_TAIL_FLAG_STALE      0x01U
#define IMAGE_TAIL_FLAG_XFLIP      0x02U
#define IMAGE_TAIL_FLAG_FRAME_SKEW 0x04U
#define IMAGE_TAIL_TEMP_INVALID    (-32768)

typedef struct {
    uint32_t seq;
    int16_t ta_raw;
    int16_t ta_used;
    int16_t scale_min;
    int16_t scale_max;
    uint16_t palette;
    uint16_t flags;
    uint16_t emissivity_x1000;
    uint16_t reserved;
} image_tail_t;

int32_t image_save(char* path,  void* data, const image_tail_t* tail, const int16_t* temps);
int32_t image_load_rgb565(const char *path, uint16_t *dst, uint16_t dst_w, uint16_t dst_h);
int32_t image_load_thermal(const char *path, image_tail_t *tail, int16_t *temps);

void image_init();
char* image_get_next();
char* image_get_last();
uint16_t image_get_total();
uint16_t image_get_current();

#endif
