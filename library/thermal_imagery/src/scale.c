/**
 * @author penC_QuQ
 * @date 2025.3.30
 */

#include "scale.h"
#include "stdio.h"
#include "colour.h"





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

#define p(w,h)  (*((RGB888_t*)orginal_img + (w>>8) + (h>>8) * orginal_w))

void getSurroundingPixels(void* orginal_img  ,RGB888_t* neighboring_pixel ,uint32_t w ,uint32_t h  ,float scale_factor);
RGB565_t RGB888_To_RGB565(RGB888_t pixel);




/**
 * @brief 双线性插值缩放算法
 * @param orginal_img       原始图像数组(RGB888)
 * @param orginal_w         原始图像的宽
 * @param orginal_h         原始图像的高
 * @param transform_img     缩放后的图像数组(RGB565)
 * @param scale_factor      缩放系数
 */
void Scale_BilinearInterpolation(void* orginal_img, uint32_t orginal_w, uint32_t orginal_h, void* transform_img, float scale_factor){
    int32_t scale_q = scale_factor*256; //Q.8
    int32_t scale_w_q = ((orginal_w*scale_factor-1)/(orginal_w-1)) * (1 << 8);
    int32_t scale_h_q = ((orginal_h*scale_factor-1)/(orginal_h-1)) * (1 << 8);
    RGB888_t neighboring_pixel[4];
    RGB888_t pixel_result;
    int32_t h_max = orginal_h*scale_factor;
    int32_t w_max = orginal_w*scale_factor;

    for(int32_t h=0; h < h_max; h++){
        for(int32_t w=0; w < w_max; w++){
            //缩放w,h到原图位置
            int32_t w_scale = (w<<16)/scale_w_q; //Q8.8
            int32_t h_scale = (h<<16)/scale_h_q; //Q8.8

            //提取w,h的整数部分和小数部分
            int32_t w_int = w_scale & ~0xFF;  //整数 Q.8
            int32_t h_int = h_scale & ~0xFF;	//整数 Q.8
            int32_t w_fract = w_scale & 0xFF;  	//小数 Q.8
            int32_t h_fract = h_scale & 0xFF;	//小数 Q.8


            int32_t w_int2 = w_int + ((w_fract > 0) ? 1<<8 : 0);
            int32_t h_int2 = h_int + ((h_fract > 0) ? 1<<8 : 0);

            //获取周围的四个点
            RGB888_t p1 = p(w_int, h_int);    // 左上
            RGB888_t p2 = p(w_int2, h_int);   // 右上
            RGB888_t p3 = p(w_int, h_int2);   // 左下
            RGB888_t p4 = p(w_int2, h_int2);  // 右下

            /* 计算插值 */
            pixel_result.data[0] = avg(	avg(p1.data[0]   ,p2.data[0]   ,w_fract)   ,
                                        avg(p3.data[0]   ,p4.data[0]   ,w_fract)   ,
                                        h_fract);
            pixel_result.data[1] = avg(	avg(p1.data[1]   ,p2.data[1]   ,w_fract)   ,
                                        avg(p3.data[1]   ,p4.data[1]   ,w_fract)   ,
                                        h_fract);
            pixel_result.data[2] = avg(	avg(p1.data[2]   ,p2.data[2]   ,w_fract)   ,
                                        avg(p3.data[2]   ,p4.data[2]   ,w_fract)   ,
                                        h_fract);
            

            *((RGB565_t*)(transform_img) + w + h*(w_max)) = RGB888_To_RGB565(pixel_result);
        }
    } 
}





/**
 * @brief RGB888转RGB565
 */
inline RGB565_t RGB888_To_RGB565(RGB888_t pixel){
    RGB565_t out;

    out.b = (pixel.data[0]*((31<<8)/255))>>8;
    out.g = (pixel.data[1]*((63<<8)/255))>>8;
    out.r = (pixel.data[2]*((31<<8)/255))>>8;

    return out;
}