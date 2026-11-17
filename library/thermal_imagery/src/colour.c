#include "colour.h"

uint32_t gradient_ramp[256] = {0};

static inline float HLS2RGBvalue(float n1,float n2, float hue);


/**
 * 将HLS颜色空间转换为RGB颜色空间
 * @param r 指向红色分量的指针，用于返回转换后的R值(0-255)
 * @param g 指向绿色分量的指针，用于返回转换后的G值(0-255)
 * @param b 指向蓝色分量的指针，用于返回转换后的B值(0-255)
 * @param h 色相值，范围通常为0-360度
 * @param l 亮度值，范围为0-1
 * @param s 饱和度值，范围为0-1
 */
void HLS2RGB( uint8_t *r, uint8_t *g, uint8_t *b, float h, float l, float s)
{
    float cmax,cmin;
 
    // 根据亮度和饱和度计算RGB的最大值和最小值
    if(l <= 0.5f)
        cmax = l*(1.0f+s);
    else
        cmax = l*(1.0f-s)+s;
    cmin = 2.0f*l-cmax;
 
    // 如果饱和度为0，说明是灰色，直接计算RGB值
    // 否则通过HLS2RGBvalue函数计算各个颜色分量
    if(s == 0.0f){
        *r = *g = *b = l*255.0f;
    }else{
        *r = HLS2RGBvalue(cmin,cmax,h+120.0f)*255.0f;
        *g = HLS2RGBvalue(cmin,cmax,h)*255.0f;
        *b = HLS2RGBvalue(cmin,cmax,h-120.0f)*255.0f;
    }
}


/**
 * @brief 将HLS色彩空间中的色相值转换为RGB色彩空间中的值
 * 
 * 该函数是HLS到RGB转换算法的一部分，根据给定的n1、n2参数和色相值，
 * 计算出对应的RGB值的一个分量
 * 
 * @param n1 HLS色彩空间转换的辅助参数1
 * @param n2 HLS色彩空间转换的辅助参数2
 * @param hue 色相值，范围应在0-360度之间
 * @return float 返回计算得到的RGB值分量，范围在0-1之间
 */
static inline float HLS2RGBvalue(float n1,float n2, float hue)
{
    // 标准化色相值到0-360度范围内
    if(hue > 360.0f)
        hue -= 360.0f;
    else if(hue < 0.0f)
        hue += 360.0f;
        
    // 根据色相值所在区间计算RGB分量值
    if(hue < 60.0f)
        return n1+(n2-n1)*hue/60.0f;
    else if(hue < 180.0f)
        return n2;
    else if(hue < 240.0f)
        return n1+(n2-n1)*(240.0f-hue)/60.0f;
    else
        return n1;
}

YUYV_t RGB_To_YUYV(RGB888_t pixel1,  RGB888_t pixel2)
{
    YUYV_t yuyv = {0};

    yuyv.Y0 = 0.299*pixel1.r + 0.587*pixel1.g + 0.114*pixel1.b;
    yuyv.U0 = -0.169*pixel1.r - 0.331*pixel1.g + 0.5*pixel1.b + 128;
    yuyv.Y1 = 0.299*pixel2.r + 0.587*pixel2.g + 0.114*pixel2.b;
    yuyv.V0 = 0.5*pixel1.r - 0.419*pixel1.g - 0.081*pixel1.b + 128;

    return yuyv;
}

/**
 * @brief RGB转YUYV(定点运算版本)
 */
YUYV_t RGB_To_YUYV_Q(RGB888_t pixel1,  RGB888_t pixel2)
{
    YUYV_t yuyv = {0};
    const int32_t yr_q8 = 0.299*(1<<8);
    const int32_t yg_q8 = 0.587*(1<<8);
    const int32_t yb_q8 = 0.114*(1<<8);
    const int32_t ur_q8 = -0.169*(1<<8);
    const int32_t ug_q8 = -0.331*(1<<8);
    const int32_t ub_q8 = 0.5*(1<<8);
    const int32_t vr_q8 = 0.5*(1<<8);
    const int32_t vg_q8 = -0.419*(1<<8);
    const int32_t vb_q8 = -0.081*(1<<8);

    yuyv.Y0 = (yr_q8*pixel1.r + yg_q8*pixel1.g + yb_q8*pixel1.b)>>8;
    yuyv.U0 = ((ur_q8*pixel1.r + ug_q8*pixel1.g + ub_q8*pixel1.b)>>8) + 128;
    yuyv.Y1 = (yr_q8*pixel2.r + yg_q8*pixel2.g + yb_q8*pixel2.b)>>8;
    yuyv.V0 = ((vr_q8*pixel1.r + vg_q8*pixel1.g + vb_q8*pixel1.b)>>8) + 128;

    return yuyv;
}



/**
 * @brief RGB888转RGB565
 */
RGB565_t RGB888_To_RGB565(RGB888_t pixel){
    RGB565_t out;

    out.b = (pixel.b*((31<<8)/255))>>8;
    out.g = (pixel.g*((63<<8)/255))>>8;
    out.r = (pixel.r*((31<<8)/255))>>8;

    return out;
}








unsigned long BGR_To_RGB(RGB888_t BGR) {
    union{
        unsigned long data;
        struct {
            unsigned char r;
            unsigned char g;
            unsigned char b;
        } ch;
    } RGB;

    RGB.ch.r = BGR.r;
    RGB.ch.g = BGR.g;
    RGB.ch.b = BGR.b;

    return RGB.data;
}