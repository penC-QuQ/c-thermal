/**
 * @author penC_QuQ
 * @date 2025.3.30
 */

#include "scale.h"
#include "stdio.h"



typedef struct RGB888 {
	uint8_t data[3];
} RGB888_t;

typedef struct RGB565 {
	uint16_t b:5;
	uint16_t g:6;
	uint16_t r:5;
} RGB565_t;

#define RoundUp(x)		((x) > (uint32_t)(x) ? (uint32_t)(x+1) : (uint32_t)(x))
#define RoundDown(x)	((uint32_t)(x))
#define Round(x)		((x) > (uint32_t)(x)+0.5 ? (uint32_t)(x)+1 : (uint32_t)(x))

RGB888_t calculateWeightedAverage(RGB888_t* pixel_1,  RGB888_t* pixel_2  , float k);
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
	RGB888_t neighboring_pixel[4];
	RGB888_t pixel[2];
	RGB888_t pixel_result;
	float k_w,k_h;

	for(uint32_t h=0; h < RoundUp(orginal_h*scale_factor); h++){
		for(uint32_t w=0; w < RoundUp(orginal_w*scale_factor); w++){
			getSurroundingPixels(orginal_img  ,neighboring_pixel,  w,  h,  scale_factor);
			
			k_w = (float)w/scale_factor - RoundDown(w/scale_factor);
			k_h = (float)h/scale_factor - RoundDown(h/scale_factor);

			pixel[0] = calculateWeightedAverage(&neighboring_pixel[0],&neighboring_pixel[1],k_w);
			pixel[1] = calculateWeightedAverage(&neighboring_pixel[2],&neighboring_pixel[3],k_w);

			pixel_result = calculateWeightedAverage(&pixel[0],&pixel[1],k_h);

			*((RGB565_t*)(transform_img) + w + h*RoundUp(orginal_w*scale_factor)) = RGB888_To_RGB565(pixel_result);
		}
	}
}

/**
 * @brief 加权平均两个像素
 * @param pixel_1 像素1
 * @param pixel_2 像素2
 * @param k       权重
 * @return 平均像素
 */
RGB888_t calculateWeightedAverage(RGB888_t* pixel_1,  RGB888_t* pixel_2  , float k){
	RGB888_t pixel;

	pixel.data[0] = (1-k)*pixel_1->data[0] + k* pixel_2->data[0];
	pixel.data[1] = (1-k)*pixel_1->data[1] + k* pixel_2->data[1];
	pixel.data[2] = (1-k)*pixel_1->data[2] + k* pixel_2->data[2];

	return pixel;
}

/**
 * @brief 获取周围四个点的像素
 * @param orginal_img			原始图像数组(RGB888)
 * @param neighboring_pixel		返回四个像素
 * @param w 
 * @param h 
 * @param scale_factor			缩放系数
 */
void getSurroundingPixels(void* orginal_img  ,RGB888_t* neighboring_pixel ,uint32_t w ,uint32_t h  ,float scale_factor){
	//左上
	neighboring_pixel[0] = ((RGB888_t (*)[32]) orginal_img ) [RoundDown(h/scale_factor)][RoundDown(w/scale_factor)];
	//右上
	neighboring_pixel[1] = ((RGB888_t (*)[32]) orginal_img ) [RoundDown(h/scale_factor)][RoundUp(w/scale_factor)];
	//左下
	neighboring_pixel[2] = ((RGB888_t (*)[32]) orginal_img ) [RoundUp(h/scale_factor)][RoundDown(w/scale_factor)];
	//右下
	neighboring_pixel[3] = ((RGB888_t (*)[32]) orginal_img ) [RoundUp(h/scale_factor)][RoundUp(w/scale_factor)];
}

/**
 * @brief RGB888转RGB565
 */
RGB565_t RGB888_To_RGB565(RGB888_t pixel){
	RGB565_t out;
	out.b = Round(pixel.data[0]*((float)32/256));
	out.g = Round(pixel.data[1]*((float)64/256));
	out.r = Round(pixel.data[2]*((float)32/256));

	return out;
}