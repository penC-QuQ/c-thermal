#include "image.h"
#include "ff.h"
#include "diskio.h"
#include "log.h"
#include <stdbool.h>
#include <string.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#define STBIW_ASSERT(x) {if(!x)log_error("STBIW_ASSERT[%d]\r\n",  x);  while(1);}
#include "stb_image_write.h"

#define IMAGE_DECODE_MAX_BYTES (32 * 24 * 3)

extern FATFS fs;
static uint16_t total = 0;      //图片总数
static uint16_t current = 0;    //当前图片索引
static char path[256];
static char last_fname[256];    //扫描总数时缓存的最后一个文件名
static bool has_cached_last = false;
static uint8_t bmp_raw[IMAGE_DECODE_MAX_BYTES];

static uint8_t tail_payload[IMAGE_TAIL_PAYLOAD_SIZE];
static uint8_t tail_trailer[IMAGE_TAIL_SIZE];

static void stbi_write_cb(void *context, void *data, int size);
static FRESULT stbi_last_error = FR_OK;

static void put_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

// CRC-32/ISO-HDLC 按位实现，省掉 1KB 查表
static uint32_t tail_crc32(const uint8_t *data, uint32_t len) {
    uint32_t crc = 0xFFFFFFFFU;

    for (uint32_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint32_t bit = 0; bit < 8U; bit++) {
            crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
        }
    }

    return crc ^ 0xFFFFFFFFU;
}

// 追加温度 payload 与 40 字节尾部，BMP 头与 bfSize 保持原样
static int32_t image_write_tail(FIL *file, const image_tail_t *tail, const int16_t *temps) {
    FRESULT fr;
    UINT bw;
    uint32_t crc;

    for (uint32_t i = 0; i < IMAGE_TAIL_POINTS; i++) {
        put_u16(&tail_payload[i * 2U], (uint16_t)temps[i]);
    }
    crc = tail_crc32(tail_payload, IMAGE_TAIL_PAYLOAD_SIZE);

    put_u32(&tail_trailer[0], IMAGE_TAIL_MAGIC);
    put_u16(&tail_trailer[4], IMAGE_TAIL_VERSION);
    put_u16(&tail_trailer[6], IMAGE_TAIL_KIND);
    put_u16(&tail_trailer[8], IMAGE_TAIL_WIDTH);
    put_u16(&tail_trailer[10], IMAGE_TAIL_HEIGHT);
    put_u32(&tail_trailer[12], IMAGE_TAIL_PAYLOAD_SIZE);
    put_u32(&tail_trailer[16], crc);
    put_u32(&tail_trailer[20], tail->seq);
    put_u16(&tail_trailer[24], (uint16_t)tail->ta_raw);
    put_u16(&tail_trailer[26], (uint16_t)tail->ta_used);
    put_u16(&tail_trailer[28], (uint16_t)tail->scale_min);
    put_u16(&tail_trailer[30], (uint16_t)tail->scale_max);
    put_u16(&tail_trailer[32], tail->palette);
    put_u16(&tail_trailer[34], tail->flags);
    put_u16(&tail_trailer[36], tail->emissivity_x1000);
    put_u16(&tail_trailer[38], tail->reserved);

    fr = f_write(file, tail_payload, IMAGE_TAIL_PAYLOAD_SIZE, &bw);
    if (fr != FR_OK) {
        log_error("图像温度数据写入失败,[%d]\r\n",  fr);
        return (int32_t)fr;
    }
    if (bw != IMAGE_TAIL_PAYLOAD_SIZE) {
        log_error("图像温度数据写入不完整,[%u]\r\n",  (unsigned)bw);
        return -1;
    }

    fr = f_write(file, tail_trailer, IMAGE_TAIL_SIZE, &bw);
    if (fr != FR_OK) {
        log_error("图像温度尾部写入失败,[%d]\r\n",  fr);
        return (int32_t)fr;
    }
    if (bw != IMAGE_TAIL_SIZE) {
        log_error("图像温度尾部写入不完整,[%u]\r\n",  (unsigned)bw);
        return -1;
    }

    return IMAGE_STATUS_OK;
}

static int32_t image_save_unlocked(char* path, void* data, const image_tail_t* tail, const int16_t* temps) {
    FRESULT fr;
    int32_t ret;
    FIL file;

    fr = f_open(&file,  path,  FA_CREATE_ALWAYS | FA_WRITE | FA_READ);
    if (fr != FR_OK) {
        log_warning("图像打开失败,[%d]\r\n",  fr);
        return fr;
    } 

    stbi_last_error = FR_OK;
    if (!stbi_write_bmp_to_func(stbi_write_cb,  &file,  32,  24,  3,  data) || stbi_last_error != FR_OK) {
        log_error("图像BMP写入失败\r\n");
        f_close(&file);
        f_unlink(path);
        return -1;
    }

    if (tail != NULL && temps != NULL) {
        ret = image_write_tail(&file,  tail,  temps);
        if (ret != IMAGE_STATUS_OK) {
            f_close(&file);
            f_unlink(path);
            return ret;
        }
    }

    fr = f_close(&file);
    if (fr != FR_OK) {
        log_warning("图像关闭失败,[%d]\r\n",  fr);
        f_unlink(path);
        return fr;
    } 

    return IMAGE_STATUS_OK;
}

int32_t image_save(char* path, void* data, const image_tail_t* tail, const int16_t* temps) {
    int32_t ret;

    diskio_fs_lock();
    ret = image_save_unlocked(path, data, tail, temps);
    diskio_fs_unlock();

    return ret;
}

static void stbi_write_cb(void *context, void *data, int size) {
    FRESULT fr;
    UINT bw;
    FIL* file = (FIL*)context;

    fr = f_write(file,  data,  size,  &bw);
    if (fr != FR_OK) {
        log_warning("图像写入失败，[%d]\r\n",  fr);
        stbi_last_error = fr;
        return;
    }
    /* f_write 磁盘满时可能返回 FR_OK 但短写，必须记下来，否则会把截断的 BMP 当成功 */
    if (bw != (UINT)size) {
        log_warning("图像写入不完整，[%u/%d]\r\n",  (unsigned)bw, size);
        stbi_last_error = FR_DISK_ERR;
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
    diskio_fs_lock();
    total = 0;
    current = scan_image_total();
    diskio_fs_unlock();
}

char* image_get_next() {
    FRESULT fr;
    DIR dir;
    FILINFO fno;
    uint16_t count = 0;
    
    if(current == 0) return NULL;

    diskio_fs_lock();
    current--;

    /* 刚扫完总数的最后一张就是相册首屏，直接用缓存，省掉第二次全盘扫描 */
    if(has_cached_last && current == total - 1) {
        has_cached_last = false;
        snprintf(path, sizeof(path), "S:%s", last_fname);
        log_info("图片%d：%s\r\n",current , path);
        diskio_fs_unlock();
        return path;
    }
    has_cached_last = false;

    fr = f_findfirst(&dir, &fno, "/", "*.bmp");

    if(fr != FR_OK) {
        current++;
        diskio_fs_unlock();
        return NULL;
    }

    while(fr == FR_OK && fno.fname[0]) {
        if(count == current) {
            break;
        }
        count++;
        fr = f_findnext(&dir, &fno);
    }
    f_closedir(&dir);

    if(fno.fname[0] == '\0') {
        current++;
        diskio_fs_unlock();
        return NULL;
    }

    snprintf(path, sizeof(path), "S:%s", fno.fname);
    log_info("图片%d：%s\r\n",current , path);
    diskio_fs_unlock();
    return path;
}

char* image_get_last() {
    FRESULT fr;
    DIR dir;
    FILINFO fno;
    uint16_t count = 0;
    
    if(total == 0 || current >= total-1) return NULL;

    diskio_fs_lock();
    current++;

    fr = f_findfirst(&dir, &fno, "/", "*.bmp");

    if(fr != FR_OK) {
        current--;
        diskio_fs_unlock();
        return NULL;
    }

    while(fr == FR_OK && fno.fname[0]) {
        if(count == current) {
            break;
        }
        count++;
        fr = f_findnext(&dir, &fno);
    }
    f_closedir(&dir);

    if(fno.fname[0] == '\0') {
        current--;
        diskio_fs_unlock();
        return NULL;
    }

    snprintf(path, sizeof(path), "S:%s", fno.fname);
    log_info("图片%d：%s\r\n",current , path);
    diskio_fs_unlock();
    return path;
}

uint16_t image_get_total() {
    return total;
}

uint16_t image_get_current() {
    return total - current;
}

static uint16_t bmp_read_u16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t bmp_read_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// 把 24bpp 无压缩 BMP 解码成 RGB565，成功返回 0，失败返回负值
static int32_t image_load_rgb565_unlocked(const char *path, uint16_t *dst, uint16_t dst_w, uint16_t dst_h) {
    FIL file;
    FRESULT fr;
    UINT br;
    uint8_t hdr[54];
    uint32_t off_bits;
    int32_t width;
    int32_t height;
    uint32_t row_size;
    uint32_t total_size;
    uint16_t x;
    uint16_t y;

    if(path == NULL || dst == NULL || dst_w == 0 || dst_h == 0) return -1;

    /* 路径来自 LVGL 的 "S:" 盘符，FatFS 用默认盘，需跳过盘符 */
    if(path[0] != '\0' && path[1] == ':') path += 2;
    if(path[0] == '/') path++;

    fr = f_open(&file, path, FA_READ);
    if(fr != FR_OK) return -1;

    fr = f_read(&file, hdr, sizeof(hdr), &br);
    if(fr != FR_OK || br != (UINT)sizeof(hdr)) {
        f_close(&file);
        return -1;
    }

    if(hdr[0] != 'B' || hdr[1] != 'M') {
        f_close(&file);
        return -1;
    }

    off_bits = bmp_read_u32(hdr + 10);
    width = (int32_t)bmp_read_u32(hdr + 18);
    height = (int32_t)bmp_read_u32(hdr + 22);

    if(off_bits < sizeof(hdr) || (uint32_t)bmp_read_u16(hdr + 28) != 24u || bmp_read_u32(hdr + 30) != 0u ||
       height <= 0 || width != (int32_t)dst_w || height != (int32_t)dst_h) {
        f_close(&file);
        return -1;
    }

    row_size = ((uint32_t)dst_w * 3u + 3u) & ~3u;
    total_size = row_size * (uint32_t)dst_h;
    if(row_size > (uint32_t)sizeof(bmp_raw) || total_size > (uint32_t)sizeof(bmp_raw)) {
        f_close(&file);
        return -1;
    }

    fr = f_lseek(&file, off_bits);
    if(fr != FR_OK) {
        f_close(&file);
        return -1;
    }

    fr = f_read(&file, bmp_raw, total_size, &br);
    if(fr != FR_OK || br != total_size) {
        f_close(&file);
        return -1;
    }

    fr = f_close(&file);
    if(fr != FR_OK) return -1;

    for(y = 0; y < dst_h; y++) {
        const uint8_t *src = bmp_raw + (uint32_t)(dst_h - 1 - y) * row_size;
        uint16_t *out = dst + (uint32_t)y * dst_w;

        for(x = 0; x < dst_w; x++) {
            uint8_t b = src[0];
            uint8_t g = src[1];
            uint8_t r = src[2];
            out[x] = (uint16_t)(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
            src += 3;
        }
    }

    return 0;
}

int32_t image_load_rgb565(const char *path, uint16_t *dst, uint16_t dst_w, uint16_t dst_h) {
    int32_t ret;

    diskio_fs_lock();
    ret = image_load_rgb565_unlocked(path, dst, dst_w, dst_h);
    diskio_fs_unlock();

    return ret;
}

// 读取 BMP 尾部温度载荷与 CTH1 元数据，成功返回 0
static int32_t image_load_thermal_unlocked(const char *path, image_tail_t *tail, int16_t *temps) {
    FIL file;
    FRESULT fr;
    UINT br;
    FSIZE_t size;
    uint8_t trailer[IMAGE_TAIL_SIZE];
    uint32_t payload_size;
    uint16_t i;

    if(path == NULL || tail == NULL || temps == NULL) return -1;

    if(path[0] != '\0' && path[1] == ':') path += 2;
    if(path[0] == '/') path++;

    fr = f_open(&file, path, FA_READ);
    if(fr != FR_OK) return -1;

    size = f_size(&file);
    if(size < (FSIZE_t)(IMAGE_TAIL_SIZE + IMAGE_TAIL_PAYLOAD_SIZE)) {
        f_close(&file);
        return -1;
    }

    fr = f_lseek(&file, size - (FSIZE_t)IMAGE_TAIL_SIZE);
    if(fr != FR_OK) {
        f_close(&file);
        return -1;
    }

    fr = f_read(&file, trailer, sizeof(trailer), &br);
    if(fr != FR_OK || br != (UINT)sizeof(trailer)) {
        f_close(&file);
        return -1;
    }

    payload_size = bmp_read_u32(trailer + 12);
    if(bmp_read_u32(trailer) != IMAGE_TAIL_MAGIC ||
       bmp_read_u16(trailer + 4) != IMAGE_TAIL_VERSION ||
       bmp_read_u16(trailer + 6) != IMAGE_TAIL_KIND ||
       bmp_read_u16(trailer + 8) != IMAGE_TAIL_WIDTH ||
       bmp_read_u16(trailer + 10) != IMAGE_TAIL_HEIGHT ||
       payload_size != IMAGE_TAIL_PAYLOAD_SIZE) {
        f_close(&file);
        return -1;
    }

    fr = f_lseek(&file, size - (FSIZE_t)(IMAGE_TAIL_SIZE + IMAGE_TAIL_PAYLOAD_SIZE));
    if(fr != FR_OK) {
        f_close(&file);
        return -1;
    }

    fr = f_read(&file, tail_payload, sizeof(tail_payload), &br);
    if(fr != FR_OK || br != (UINT)sizeof(tail_payload)) {
        f_close(&file);
        return -1;
    }

    fr = f_close(&file);
    if(fr != FR_OK) return -1;

    if(tail_crc32(tail_payload, payload_size) != bmp_read_u32(trailer + 16)) return -1;

    tail->seq = bmp_read_u32(trailer + 20);
    tail->ta_raw = (int16_t)bmp_read_u16(trailer + 24);
    tail->ta_used = (int16_t)bmp_read_u16(trailer + 26);
    tail->scale_min = (int16_t)bmp_read_u16(trailer + 28);
    tail->scale_max = (int16_t)bmp_read_u16(trailer + 30);
    tail->palette = bmp_read_u16(trailer + 32);
    tail->flags = bmp_read_u16(trailer + 34);
    tail->emissivity_x1000 = bmp_read_u16(trailer + 36);
    tail->reserved = bmp_read_u16(trailer + 38);

    for(i = 0; i < IMAGE_TAIL_POINTS; i++) {
        temps[i] = (int16_t)bmp_read_u16(&tail_payload[(uint32_t)i * 2U]);
    }

    return 0;
}

int32_t image_load_thermal(const char *path, image_tail_t *tail, int16_t *temps) {
    int32_t ret;

    diskio_fs_lock();
    ret = image_load_thermal_unlocked(path, tail, temps);
    diskio_fs_unlock();

    return ret;
}