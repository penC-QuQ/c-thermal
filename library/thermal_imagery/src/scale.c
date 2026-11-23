/**
 * @author penC_QuQ
 * @date 2025.3.30
 */

#include "scale.h"
#include <string.h>
#include "log.h"

#define SCALE_CACHE_MAX_W 320

static uint16_t s_row0[SCALE_CACHE_MAX_W];
static uint16_t s_row1[SCALE_CACHE_MAX_W];
static uint16_t *s_row_cur = s_row0;
static uint16_t *s_row_next = s_row1;
static RGB565_t s_line[SCALE_CACHE_MAX_W];
static int32_t s_cached_sy = -1;

static int32_t s_map_src_w = -1;
static int32_t s_map_dst_w = -1;
static int32_t s_sx[SCALE_CACHE_MAX_W];
static int32_t s_sx1[SCALE_CACHE_MAX_W];
static int32_t s_wx[SCALE_CACHE_MAX_W];

// 按源/目标宽度重建列映射表，宽度未变时直接复用
static void scale_build_columns(int32_t src_w, int32_t dst_w)
{
    int32_t factor_x;

    if(src_w == s_map_src_w && dst_w == s_map_dst_w) {
        return;
    }

    factor_x = dst_w / src_w;
    for(int32_t x = 0; x < dst_w; x++) {
        int32_t sx = x / factor_x;
        s_sx[x] = sx;
        s_sx1[x] = (sx < src_w - 1) ? (sx + 1) : (src_w - 1);
        s_wx[x] = (x % factor_x) * 256 / factor_x;
    }

    s_map_src_w = src_w;
    s_map_dst_w = dst_w;
    s_cached_sy = -1;
}

// 把一行源灰度水平展开，Q8 权重
static void scale_expand_row(const uint16_t *src, uint16_t *dst, int32_t dst_w)
{
    for(int32_t x = 0; x < dst_w; x++) {
        int32_t a = (int32_t)src[s_sx[x]];
        int32_t b = (int32_t)src[s_sx1[x]];

        dst[x] = (uint16_t)(a + (((b - a) * s_wx[x]) >> 8));
    }
}

// 维护 sy/sy+1 两行缓存，连续下行时交换指针避免重复展开
static void scale_refresh_rows(const scale_gray_cfg_t *cfg, int32_t sy)
{
    int32_t sy1 = (sy < cfg->src_h - 1) ? (sy + 1) : (cfg->src_h - 1);

    if(s_cached_sy >= 0 && sy == s_cached_sy + 1) {
        uint16_t *tmp = s_row_cur;
        s_row_cur = s_row_next;
        s_row_next = tmp;
        scale_expand_row(cfg->src + sy1 * cfg->src_w, s_row_next, cfg->dst_w);
    } else {
        scale_expand_row(cfg->src + sy * cfg->src_w, s_row_cur, cfg->dst_w);
        scale_expand_row(cfg->src + sy1 * cfg->src_w, s_row_next, cfg->dst_w);
    }
    s_cached_sy = sy;
}

static void scale_draw_bilinear(const scale_gray_cfg_t *cfg, int32_t factor_y)
{
    int32_t width = cfg->clip.x2 - cfg->clip.x1 + 1;

    for(int32_t y = cfg->clip.y1; y <= cfg->clip.y2; y++) {
        int32_t sy = y / factor_y;
        int32_t fy = (y % factor_y) * 256 / factor_y;

        if(sy != s_cached_sy) {
            scale_refresh_rows(cfg, sy);
        }
        for(int32_t x = 0; x < cfg->dst_w; x++) {
            int32_t v = (int32_t)s_row_cur[x] + ((((int32_t)s_row_next[x] - (int32_t)s_row_cur[x]) * fy) >> 8);
            s_line[x] = cfg->palette[v >> 8];
        }
        uint16_t *dst = cfg->dst + (y - cfg->clip.y1) * cfg->dst_stride;
        memcpy(dst, s_line + cfg->clip.x1, (size_t)width * sizeof(uint16_t));
    }
}

static void scale_draw_nearest(const scale_gray_cfg_t *cfg, int32_t factor_x, int32_t factor_y)
{
    int32_t width = cfg->clip.x2 - cfg->clip.x1 + 1;
    int32_t last_sy = -1;

    for(int32_t y = cfg->clip.y1; y <= cfg->clip.y2; y++) {
        int32_t sy = y / factor_y;

        if(sy != last_sy) {
            const uint16_t *src = cfg->src + sy * cfg->src_w;
            for(int32_t i = 0; i < cfg->src_w; i++) {
                RGB565_t c = cfg->palette[src[i] >> 8];
                for(int32_t k = 0; k < factor_x; k++) {
                    s_line[i * factor_x + k] = c;
                }
            }
            last_sy = sy;
        }
        uint16_t *dst = cfg->dst + (y - cfg->clip.y1) * cfg->dst_stride;
        memcpy(dst, s_line + cfg->clip.x1, (size_t)width * sizeof(uint16_t));
    }
}

// 把灰度源图的裁剪区按整数倍缩放并映射成 RGB565 写入目标缓冲
void Scale_Gray16_To_RGB565(const scale_gray_cfg_t *cfg, scale_algorithm_t algorithm)
{
    int32_t factor_x;
    int32_t factor_y;

    if(cfg == NULL || cfg->src == NULL || cfg->palette == NULL || cfg->dst == NULL) {
        return;
    }
    if(cfg->src_w <= 0 || cfg->src_h <= 0 || cfg->dst_w <= 0 || cfg->dst_h <= 0) {
        return;
    }
    if(cfg->dst_w > SCALE_CACHE_MAX_W) {
        log_warning("缩放目标宽度 %d 超过行缓存上限 %d\r\n", cfg->dst_w, SCALE_CACHE_MAX_W);
        return;
    }
    if(cfg->clip.x1 < 0 || cfg->clip.y1 < 0 || cfg->clip.x2 >= cfg->dst_w || cfg->clip.y2 >= cfg->dst_h ||
       cfg->clip.x1 > cfg->clip.x2 || cfg->clip.y1 > cfg->clip.y2) {
        log_warning("缩放裁剪区无效: (%d,%d)-(%d,%d)\r\n", cfg->clip.x1, cfg->clip.y1, cfg->clip.x2, cfg->clip.y2);
        return;
    }

    factor_x = cfg->dst_w / cfg->src_w;
    factor_y = cfg->dst_h / cfg->src_h;
    if(factor_x * cfg->src_w != cfg->dst_w || factor_y * cfg->src_h != cfg->dst_h) {
        log_warning("缩放比例不是整数倍: %dx%d -> %dx%d\r\n", cfg->src_w, cfg->src_h, cfg->dst_w, cfg->dst_h);
        return;
    }

    if(algorithm != SCALE_ALGORITHM_NEAREST_NEIGHBOR && algorithm != SCALE_ALGORITHM_BILINEAR_FAST) {
        log_warning("无效的缩放算法索引: %d, 将回退使用最近邻插值算法。\r\n", algorithm);
        algorithm = SCALE_ALGORITHM_NEAREST_NEIGHBOR;
    }

    scale_build_columns(cfg->src_w, cfg->dst_w);

    if(algorithm == SCALE_ALGORITHM_BILINEAR_FAST) {
        scale_draw_bilinear(cfg, factor_y);
    } else {
        scale_draw_nearest(cfg, factor_x, factor_y);
    }
}

// 新帧开始，清空行缓存
void Scale_Gray16_Reset(void)
{
    s_cached_sy = -1;
    s_row_cur = s_row0;
    s_row_next = s_row1;
}
