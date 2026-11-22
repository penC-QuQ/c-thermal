/**
 * @author penC_QuQ
 * @date 2025.3.30
 */

#include "scale.h"
#include "stdio.h"
#include <string.h>
#include "colour.h"
#include "log.h"

#define RoundUp(x)		((x) > (uint32_t)(x) ? (uint32_t)(x+1) : (uint32_t)(x))
#define RoundDown(x)	((uint32_t)(x))
#define Round(x)		((x) > (uint32_t)(x)+0.5 ? (uint32_t)(x)+1 : (uint32_t)(x))


/**
 * @brief 加权平均
 * @param x1 整型
 * @param x2 整型
 * @param k	 权重(Q8类型
 * @return 整型
 */
#define avg( x1, x2, k)	((int32_t)(x1) + ((((int32_t)(x2) - (int32_t)(x1)) * (k))>>8)  )


static void Scale_BilinearInterpolation_Fast(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor);
static void Scale_Nearest_Neighbor(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor);

void getSurroundingPixels(void* orginal_img  ,RGB888_t* neighboring_pixel ,uint32_t w ,uint32_t h  ,float scale_factor);
RGB565_t RGB888_To_RGB565(RGB888_t pixel);



typedef void (*scale_func_t)(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor);

scale_func_t scale_func_look_up_table[] = {
    [SCALE_ALGORITHM_NEAREST_NEIGHBOR] = Scale_Nearest_Neighbor,
    [SCALE_ALGORITHM_BILINEAR_FAST] = Scale_BilinearInterpolation_Fast,
};


void Scale_Image(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor, scale_algorithm_t algorithm) {
    if (algorithm >= sizeof(scale_func_look_up_table) / sizeof(scale_func_t)) {
        log_warning("无效的缩放算法索引: %d, 将回退使用最近邻插值算法。", algorithm);
        algorithm = SCALE_ALGORITHM_NEAREST_NEIGHBOR;
    }
    scale_func_look_up_table[algorithm](orginal_img,  orginal_w,  orginal_h,  transform_img,  scale_factor);
}



static void Scale_BilinearInterpolation_Fast(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor) {
    const RGB888_t* src_base = (const RGB888_t*)orginal_img;
    uint16_t* dst_base = (uint16_t*)transform_img;
    uint32_t dst_w = (uint32_t)((float)orginal_w * scale_factor);
    uint32_t dst_h = (uint32_t)((float)orginal_h * scale_factor);
    uint32_t max_sx;
    uint32_t max_sy;
    uint32_t step_x;
    uint32_t step_y;
    uint32_t fy_acc = 0;

    if ((orginal_w == 0) || (orginal_h == 0) || (dst_w == 0) || (dst_h == 0)) {
        return;
    }

    max_sx = orginal_w - 1;
    max_sy = orginal_h - 1;
    step_x = (dst_w > 1) ? (uint32_t)((((uint64_t)max_sx) << 16) / (dst_w - 1)) : 0;
    step_y = (dst_h > 1) ? (uint32_t)((((uint64_t)max_sy) << 16) / (dst_h - 1)) : 0;

    for (uint32_t h = 0; h < dst_h; h++) {
        uint32_t sy0 = fy_acc >> 16;
        uint32_t sy1 = (sy0 < max_sy) ? (sy0 + 1) : max_sy;
        int32_t fy = (int32_t)((fy_acc >> 8) & 0xFF);
        const RGB888_t* row0 = src_base + (size_t)sy0 * orginal_w;
        const RGB888_t* row1 = src_base + (size_t)sy1 * orginal_w;
        uint16_t* dst_row = dst_base + (size_t)h * dst_w;
        uint32_t fx_acc = 0;

        for (uint32_t w = 0; w < dst_w; w++) {
            uint32_t sx0 = fx_acc >> 16;
            uint32_t sx1 = (sx0 < max_sx) ? (sx0 + 1) : max_sx;
            int32_t wx = (int32_t)((fx_acc >> 8) & 0xFF);
            RGB888_t p1 = row0[sx0];
            RGB888_t p2 = row0[sx1];
            RGB888_t p3 = row1[sx0];
            RGB888_t p4 = row1[sx1];
            uint32_t r = (uint32_t)avg(avg(p1.r, p2.r, wx), avg(p3.r, p4.r, wx), fy);
            uint32_t g = (uint32_t)avg(avg(p1.g, p2.g, wx), avg(p3.g, p4.g, wx), fy);
            uint32_t b = (uint32_t)avg(avg(p1.b, p2.b, wx), avg(p3.b, p4.b, wx), fy);

            dst_row[w] = (uint16_t)(((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
            fx_acc += step_x;
        }

        fy_acc += step_y;
    }
}

static void Scale_Nearest_Neighbor(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor) {
    int32_t h_max = orginal_h * scale_factor;
    int32_t w_max = orginal_w * scale_factor;
    int32_t scale_w_q = ((1 << 16))/(((orginal_w*scale_factor-1)/(orginal_w-1)) * (1 << 8));
    int32_t scale_h_q = ((1 << 16))/(((orginal_h*scale_factor-1)/(orginal_h-1)) * (1 << 8));
    int32_t h_scale;
    int32_t h_int;
    int32_t w_scale;
    int32_t w_int;
    int32_t prev_h_int = -1;
    RGB565_t *dst_base = (RGB565_t *)transform_img;

    for(int32_t h = 0; h < h_max; h++) {
        //缩放h到原图位置
        h_scale = h*scale_h_q; //Q8.8

        //提取h的整数部分
        h_int = h_scale & ~0xFF;	//整数 Q.8
        RGB565_t *dst_row = dst_base + h * w_max;
        if(h_int == prev_h_int) {
            //同一源行仅水平展开内容完全一致，直接行拷贝避免重复转换
            memcpy(dst_row, dst_row - w_max, (size_t)w_max * sizeof(RGB565_t));
            continue;
        }
        prev_h_int = h_int;

        const RGB888_t *src_row = (const RGB888_t *)orginal_img + (h_int >> 8) * orginal_w;
        int32_t prev_w_int = -1;
        RGB565_t cached_pixel = {0};
        for(int32_t w=0; w < w_max; w++){
            //缩放w到原图位置
            w_scale = w*scale_w_q; //Q8.8

            //提取w的整数部分
            w_int = w_scale & ~0xFF;  //整数 Q.8
            if(w_int != prev_w_int) {
                prev_w_int = w_int;
                cached_pixel = RGB888_To_RGB565(src_row[w_int >> 8]);
            }

            dst_row[w] = cached_pixel;
        }
    }
}





