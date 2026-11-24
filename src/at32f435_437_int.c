/**
  **************************************************************************
  * @file     at32f435_437_int.c
  * @brief    main interrupt service routines.
  **************************************************************************
  *                       Copyright notice & Disclaimer
  *
  * The software Board Support Package (BSP) that is made available to
  * download from Artery official website is the copyrighted work of Artery.
  * Artery authorizes customers to use, copy, and distribute the BSP
  * software and its related documentation for the purpose of design and
  * development in conjunction with Artery microcontrollers. Use of the
  * software is governed by this copyright notice and the following disclaimer.
  *
  * THIS SOFTWARE IS PROVIDED ON "AS IS" BASIS WITHOUT WARRANTIES,
  * GUARANTEES OR REPRESENTATIONS OF ANY KIND. ARTERY EXPRESSLY DISCLAIMS,
  * TO THE FULLEST EXTENT PERMITTED BY LAW, ALL EXPRESS, IMPLIED OR
  * STATUTORY OR OTHER WARRANTIES, GUARANTEES OR REPRESENTATIONS,
  * INCLUDING BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY,
  * FITNESS FOR A PARTICULAR PURPOSE, OR NON-INFRINGEMENT.
  *
  **************************************************************************
  */

/* includes ------------------------------------------------------------------*/
#include "at32f435_437_int.h"
#include "xmc_lcd.h"
#include "usbd_core.h"
#include "usb_dc.h"
#include "rtc.h"
#include "main.h"
#include "boot_flag.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include <stdbool.h>

/** @addtogroup AT32F435_periph_examples
  * @{
  */

/** @addtogroup 435_XMC_lcd_8bit
  * @{
  */

/**
  * @brief  this function handles nmi exception.
  * @param  none
  * @retval none
  */
void NMI_Handler(void)
{
}

/**
  * @brief  this function handles hard fault exception.
  * @param  none
  * @retval none
  */
void HardFault_Handler(void)
{
  /* 异常统一交给 Bootloader：写 BPR 标志后复位进 UF2 */
  boot_flag_panic();
}

/**
  * @brief  this function handles memory manage exception.
  * @param  none
  * @retval none
  */
void MemManage_Handler(void)
{
  /* 异常统一交给 Bootloader：写 BPR 标志后复位进 UF2 */
  boot_flag_panic();
}

/**
  * @brief  this function handles bus fault exception.
  * @param  none
  * @retval none
  */
void BusFault_Handler(void)
{
  /* 异常统一交给 Bootloader：写 BPR 标志后复位进 UF2 */
  boot_flag_panic();
}

/**
  * @brief  this function handles usage fault exception.
  * @param  none
  * @retval none
  */
void UsageFault_Handler(void)
{
  /* 异常统一交给 Bootloader：写 BPR 标志后复位进 UF2 */
  boot_flag_panic();
}

/**
  * @brief  this function handles svcall exception.
  * @param  none
  * @retval none
  */
/*void SVC_Handler(void)
{
}*/

/**
  * @brief  this function handles debug monitor exception.
  * @param  none
  * @retval none
  */
void DebugMon_Handler(void)
{
}

/**
  * @brief  this function handles pendsv_handler exception.
  * @param  none
  * @retval none
  */
/*void PendSV_Handler(void)
{
}*/

/**
  * @brief  this function handles systick handler.
  * @param  none
  * @retval none
  */
/*void SysTick_Handler(void)
{
}*/


void DMA1_Channel1_IRQHandler(void)
{
  if(dma_interrupt_flag_get(DMA1_FDT1_FLAG) != RESET)
  {
    extern lv_display_t * disp;
    extern volatile bool lcd_dma_done;
    extern SemaphoreHandle_t lcd_dma_done_sem;
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    lv_display_flush_ready(disp);
    lcd_dma_done = true;
    if(lcd_dma_done_sem != NULL) {
      xSemaphoreGiveFromISR(lcd_dma_done_sem, &xHigherPriorityTaskWoken);
      portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
    dma_flag_clear(DMA1_FDT1_FLAG);
  }
}

void OTGFS1_IRQHandler()
{
	USBD_IRQHandler(0);
}

void TMR5_GLOBAL_IRQHandler(void) {
  lick_frequency_get_handle();
}

/**
  * @}
  */

/**
  * @}
  */


