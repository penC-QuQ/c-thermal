/**
 * @file lv_port_disp_templ.c
 *
 */

/*Copy this file as "lv_port_disp.c" and set this value to "1" to enable content*/
#if 1

/*********************
 *      INCLUDES
 *********************/
#include "lv_port_disp.h"
#include "xmc_lcd.h"
#include "log.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "event_groups.h"
#include <stdbool.h>
#include <string.h>

/*********************
 *      DEFINES
 *********************/
#define MY_DISP_HOR_RES    320
#define MY_DISP_VER_RES    240

#ifndef MY_DISP_HOR_RES
    #warning Please define or replace the macro MY_DISP_HOR_RES with the actual screen width, default value 320 is used for now.
    #define MY_DISP_HOR_RES    320
#endif

#ifndef MY_DISP_VER_RES
    #warning Please define or replace the macro MY_DISP_VER_RES with the actual screen height, default value 240 is used for now.
    #define MY_DISP_VER_RES    240
#endif

#define BYTE_PER_PIXEL (LV_COLOR_FORMAT_GET_SIZE(LV_COLOR_FORMAT_RGB565)) /*will be 2 for RGB565 */

#define DISP_FLUSH_TIMEOUT_MS   50

/* 直接刷屏路径目前只服务 96x96 的 3D 画布，字节交换暂存缓冲按此上限分配 */
#define DISP_BLIT_MAX_PX        (96 * 96)

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/
static void disp_init(void);

static void disp_flush(lv_display_t * disp, const lv_area_t * area, uint8_t * px_map);

/*等待 DMA 完成本次条带传输，避免 LVGL 在刷新循环里自旋占满 CPU*/
static void disp_flush_wait_cb(lv_display_t * disp);

/**********************
 *  STATIC VARIABLES
 **********************/
lv_display_t * disp;

// DMA 传输完成标志，由 DMA1_Channel1_IRQHandler 置位
volatile bool lcd_dma_done = true;

/* DMA 完成信号量：ISR 给出，LVGL 任务精确阻塞唤醒，避免 vTaskDelay(1) 的 1ms 量化 */
SemaphoreHandle_t lcd_dma_done_sem = NULL;

/* 暂存交换过字节的位图：LVGL 在调用 flush_cb 前已按 LV_COLOR_16_SWAP 交换，
   直接刷屏的原生 RGB565 必须同样交换后才能交给 DMA */
LV_ATTRIBUTE_MEM_ALIGN
static uint16_t blit_swap_buf[DISP_BLIT_MAX_PX];

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void lv_port_disp_init(void)
{
    /*-------------------------
     * Initialize your display
     * -----------------------*/
    disp_init();

    if(lcd_dma_done_sem == NULL) {
        lcd_dma_done_sem = xSemaphoreCreateBinary();
    }

    /*------------------------------------
     * Create a display and set a flush_cb
     * -----------------------------------*/
    disp = lv_display_create(MY_DISP_HOR_RES, MY_DISP_VER_RES);
    lv_display_set_flush_cb(disp, disp_flush);

    /* Example 1
     * One buffer for partial rendering*/
    /* LV_ATTRIBUTE_MEM_ALIGN
    static uint8_t buf_1_1[MY_DISP_HOR_RES * 120 * BYTE_PER_PIXEL]; 
    lv_display_set_buffers(disp, buf_1_1, NULL, sizeof(buf_1_1), LV_DISPLAY_RENDER_MODE_PARTIAL); */
    /* LV_ATTRIBUTE_MEM_ALIGN
    static uint8_t buf_1_1[MY_DISP_HOR_RES * 120 * BYTE_PER_PIXEL]; 
    lv_display_set_buffers(disp, buf_1_1, NULL, sizeof(buf_1_1), LV_DISPLAY_RENDER_MODE_PARTIAL); */

    /* Example 2
     * Two buffers for partial rendering
     * In flush_cb DMA or similar hardware should be used to update the display in the background.*/
    /* 双缓冲 320x48 x2：总 RAM 与单缓冲 320x96 相同（61,440B），
       但上一块 DMA 可与下一块的软件渲染重叠，flush 时间被隐藏 */
    LV_ATTRIBUTE_MEM_ALIGN
    static uint8_t buf_2_1[MY_DISP_HOR_RES * 48 * BYTE_PER_PIXEL];
    LV_ATTRIBUTE_MEM_ALIGN
    static uint8_t buf_2_2[MY_DISP_HOR_RES * 48 * BYTE_PER_PIXEL];

    lv_display_set_buffers(disp, buf_2_1, buf_2_2, sizeof(buf_2_1), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_wait_cb(disp, disp_flush_wait_cb);

    /* Example 3
     * Two buffers screen sized buffer for double buffering.
     * Both LV_DISPLAY_RENDER_MODE_DIRECT and LV_DISPLAY_RENDER_MODE_FULL works, see their comments*/
    /* LV_ATTRIBUTE_MEM_ALIGN
    static uint8_t buf_3_1[MY_DISP_HOR_RES * MY_DISP_VER_RES * BYTE_PER_PIXEL];

    LV_ATTRIBUTE_MEM_ALIGN
    static uint8_t buf_3_2[MY_DISP_HOR_RES * MY_DISP_VER_RES * BYTE_PER_PIXEL];
    lv_display_set_buffers(disp, buf_3_1, buf_3_2, sizeof(buf_3_1), LV_DISPLAY_RENDER_MODE_DIRECT); */

}

/**********************
 *   STATIC FUNCTIONS
 **********************/

/*Initialize your display and the required peripherals.*/
static void disp_init(void)
{
    lcd_init();
}

volatile bool disp_flush_enabled = true;

/* Enable updating the screen (the flushing process) when disp_flush() is called by LVGL
 */
void disp_enable_update(void)
{
    disp_flush_enabled = true;
}

/* Disable updating the screen (the flushing process) when disp_flush() is called by LVGL
 */
void disp_disable_update(void)
{
    disp_flush_enabled = false;
}

/*Flush the content of the internal buffer the specific area on the display.
 *`px_map` contains the rendered image as raw pixel map and it should be copied to `area` on the display.
 *You can use DMA or any hardware acceleration to do this operation in the background but
 *'lv_display_flush_ready()' has to be called when it's finished.*/
static void disp_flush(lv_display_t * disp_drv, const lv_area_t * area, uint8_t * px_map)
{   
    /* 配置dma */
    crm_periph_clock_enable(CRM_DMA1_PERIPH_CLOCK, TRUE);
    if(disp_flush_enabled) {
        /*The most simple case (but also the slowest) to put all pixels to the screen one-by-one*/
        lcd_setblock(area->x1,area->y1,area->x2,area->y2);
        
        dma_channel_enable(DMA1_CHANNEL1, FALSE);
        dma_interrupt_enable(DMA1_CHANNEL1,DMA_FDT_INT,FALSE);
        dma_flag_clear(DMA1_FDT1_FLAG);
        lcd_dma_done = false;
        if(lcd_dma_done_sem) {
            xSemaphoreTake(lcd_dma_done_sem, 0);
        }
        /* dma1 channel1 配置 */
        dma_init_struct.buffer_size = (area->x2-area->x1+1)*(area->y2-area->y1+1)*2;
        dma_init_struct.direction = DMA_DIR_MEMORY_TO_MEMORY;
        dma_init_struct.memory_base_addr = (uint32_t)XMC_LCD_DATA;
        dma_init_struct.memory_data_width = DMA_MEMORY_DATA_WIDTH_BYTE;
        dma_init_struct.memory_inc_enable = FALSE;
        dma_init_struct.peripheral_base_addr = (uint32_t)px_map;
        dma_init_struct.peripheral_data_width = DMA_PERIPHERAL_DATA_WIDTH_BYTE;
        dma_init_struct.peripheral_inc_enable = TRUE;
        dma_init_struct.priority = DMA_PRIORITY_MEDIUM;
        dma_init_struct.loop_mode_enable = FALSE;
        dma_init(DMA1_CHANNEL1, &dma_init_struct);

        dma_interrupt_enable(DMA1_CHANNEL1,DMA_FDT_INT,TRUE);
        nvic_irq_enable(DMA1_Channel1_IRQn, 3, 0);
        dma_channel_enable(DMA1_CHANNEL1, TRUE);
        
        /* for(uint32_t i = 0;  i < (area->x2-area->x1+1)*(area->y2-area->y1+1)*2; i++) {
            *(__IO uint8_t *) XMC_LCD_DATA = *px_map;
            px_map++;
        } */
    }

    /*IMPORTANT!!!
     *Inform the graphics library that you are ready with the flushing*/
}

/* 把一块 RGB565 位图直接 DMA 到屏幕，绕过 LVGL 合成（供 3D 画布逐帧刷新用） */
void disp_blit_direct(int32_t x1, int32_t y1, int32_t x2, int32_t y2, const void *px_map)
{
    lv_area_t area;
    const uint16_t *src;
    uint32_t px_count;
    uint32_t i;

    if(!disp_flush_enabled || px_map == NULL) {
        return;
    }
    px_count = (uint32_t)(x2 - x1 + 1) * (uint32_t)(y2 - y1 + 1);
    if(px_count > DISP_BLIT_MAX_PX) {
        return;
    }
    area.x1 = x1;
    area.y1 = y1;
    area.x2 = x2;
    area.y2 = y2;
    /* 上一块传输必须已完成，否则两次 DMA 会互相覆盖 */
    if(!lcd_dma_done) {
        TickType_t start = xTaskGetTickCount();

        while(!lcd_dma_done) {
            if((xTaskGetTickCount() - start) >= pdMS_TO_TICKS(DISP_FLUSH_TIMEOUT_MS)) {
                log_error("LCD DMA 传输超时\r\n");
                return;
            }
            vTaskDelay(1);
        }
    }
    /* 等上一帧 DMA 读完暂存缓冲后再覆写，保证送屏字节序与 disp_flush 一致 */
    src = (const uint16_t *)px_map;
    for(i = 0; i < px_count; i++) {
        blit_swap_buf[i] = (uint16_t)((src[i] >> 8) | (src[i] << 8));
    }
    disp_flush(NULL, &area, (uint8_t *)blit_swap_buf);
}

/*等待 DMA 完成本次条带传输，让出 CPU 给其他任务*/
static void disp_flush_wait_cb(lv_display_t * disp)
{
    (void)disp;

    if(lcd_dma_done) {
        return;
    }

    /* DMA 完成中断会给出信号量，这里被精确唤醒，不再按 tick 空转 */
    if(lcd_dma_done_sem != NULL &&
       xSemaphoreTake(lcd_dma_done_sem, pdMS_TO_TICKS(DISP_FLUSH_TIMEOUT_MS)) == pdTRUE) {
        return;
    }

    // DMA 中断丢失时不能永久卡住 LVGL 任务，超时后放弃本次等待
    if(!lcd_dma_done) {
        log_error("LCD DMA 传输超时\r\n");
    }
}

#else /*Enable this file at the top*/

/*This dummy typedef exists purely to silence -Wpedantic.*/
typedef int keep_pedantic_happy;
#endif
