/**
 * @file lv_os.c
 *
 */

/*********************
 *      INCLUDES
 *********************/
#include "lv_os.h"
#include "lv_os_private.h"
#include "../core/lv_global.h"
#include "FreeRTOS.h"
#include "semphr.h"

/*********************
 *      DEFINES
 *********************/
#define lv_general_mutex LV_GLOBAL_DEFAULT()->lv_general_mutex

/**********************
 *      TYPEDEFS
 **********************/

/**********************
 *  STATIC PROTOTYPES
 **********************/

/**********************
 *  STATIC VARIABLES
 **********************/
SemaphoreHandle_t mutex;
/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/

void lv_os_init(void)
{
    mutex = xSemaphoreCreateMutex();
}

void lv_lock(void)
{
    xSemaphoreTake(mutex,   portMAX_DELAY);
}

lv_result_t lv_lock_isr(void)
{
#if LV_USE_OS != LV_OS_NONE
    return lv_mutex_lock_isr(&lv_general_mutex);
#else /*LV_USE_OS != LV_OS_NONE*/
    return LV_RESULT_OK;
#endif /*LV_USE_OS != LV_OS_NONE*/
}

void lv_unlock(void)
{
    xSemaphoreGive(mutex);
}

/**********************
 *   STATIC FUNCTIONS
 **********************/

