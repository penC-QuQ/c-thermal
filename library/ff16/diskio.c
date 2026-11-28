/*-----------------------------------------------------------------------*/
/* Low level disk I/O module SKELETON for FatFs     (C)ChaN, 2019        */
/*-----------------------------------------------------------------------*/
/* If a working storage control module is available, it should be        */
/* attached to the FatFs via a glue function rather than modifying it.   */
/* This is an example of glue functions to attach various exsisting      */
/* storage control modules to the FatFs module with a defined API.       */
/*-----------------------------------------------------------------------*/


#include "ff.h"      /* Obtains integer types */
#include "diskio.h"    /* Declarations of disk functions */

#include <string.h>
#include <stdbool.h>
#include "at32_sdio.h"    /* Example: Header file of existing MMC/SDC contorl module */
#include "log.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

extern TaskHandle_t task_sd_handle;

static SemaphoreHandle_t sdio_mutex = NULL;

/* FatFS 卷级 API 锁：f_mount/f_unmount/f_mkfs 不属于可重入 API，
   删除卷互斥量时若有在途相册读取会留下悬空信号量。所有 f_* 调用都从这一层进出。 */
static SemaphoreHandle_t fs_api_mutex = NULL;

/* SDIO 互斥锁等待上限：整卡重初始化可能在 task_sd 里持续数秒，
   数据路径（尤其是 USB MSC 任务）必须能及时放弃并返回错误，不能无限等待 */
#define SDIO_LOCK_TIMEOUT_MS 100U

/* 数据阶段连续失败多少次才升级为整卡重初始化。
   偶发数据超时（卡迟迟不发起数据相位）在本地复位数据通路后重试就能恢复，
   若每次都置 sd_reinit_required，紧接着的重试会全部被 diskio 拒绝，
   一笔 64 KB 读直接失败并在主机侧 BOT STALL，卷就会显示 0 字节。 */
#define SD_DATA_FAIL_LIMIT 5U

static uint8_t sd_data_fail_count = 0;

static void sd_data_result_note(sd_error_status_type sta)
{
  if (sta == SD_OK)
  {
    sd_data_fail_count = 0;
    return;
  }
  /* SD_ERROR 来自锁超时或 sd_reinit_required 门禁，不代表介质本身出错 */
  if (sta == SD_ERROR)
  {
    return;
  }
  if (sd_data_fail_count < 255U)
  {
    sd_data_fail_count++;
  }
  if (sd_data_fail_count >= SD_DATA_FAIL_LIMIT)
  {
    sd_data_fail_count = 0;
    sd_reinit_required = 1;
  }
}

/* 调度器启动前创建 SDIO 互斥量，避免两个任务同时懒创建出两把锁 */
void diskio_init(void)
{
  if (sdio_mutex == NULL)
  {
    sdio_mutex = xSemaphoreCreateMutex();
  }
  if (fs_api_mutex == NULL)
  {
    fs_api_mutex = xSemaphoreCreateRecursiveMutex();
  }
}

void diskio_fs_lock(void)
{
  if (fs_api_mutex != NULL)
  {
    (void)xSemaphoreTakeRecursive(fs_api_mutex, portMAX_DELAY);
  }
}

void diskio_fs_unlock(void)
{
  if (fs_api_mutex != NULL)
  {
    (void)xSemaphoreGiveRecursive(fs_api_mutex);
  }
}

static bool sdio_lock(void)
{
  if ((xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
  {
    if (sdio_mutex == NULL)
    {
      sdio_mutex = xSemaphoreCreateMutex();
    }
    if (sdio_mutex == NULL)
    {
      return false;
    }
    return xSemaphoreTake(sdio_mutex, pdMS_TO_TICKS(SDIO_LOCK_TIMEOUT_MS)) == pdTRUE;
  }
  return true;
}

static void sdio_unlock(void)
{
  if ((xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) && (sdio_mutex != NULL))
  {
    xSemaphoreGive(sdio_mutex);
  }
}

/* Definitions of physical drive number for each drive */
#define DEV_RAM    1  /* Example: Map Ramdisk to physical drive 1 */
#define DEV_MMC    0  /* Example: Map MMC/SD card to physical drive 0 */
#define DEV_USB    2  /* Example: Map USB MSD to physical drive 2 */

#if defined ( __ICCARM__ ) /* iar compiler */
  #pragma data_alignment=4
#endif
ALIGNED_HEAD uint8_t sdio_data_buffer[512] ALIGNED_TAIL;  /* buf for sd_read_disk/sd_write_disk function used. */

sd_error_status_type sd_read_disk(uint8_t *buf, uint32_t sector, uint8_t cnt);
sd_error_status_type sd_write_disk(const uint8_t *buf, uint32_t sector, uint8_t cnt);

/**
  * @brief  read sd card sector
  * @param  buf: read data buf
  * @param  sector: sector address
  * @param  cnt: sector count
  * @retval sd_error_status_type: sd card error code.
  */
sd_error_status_type sd_read_disk(uint8_t *buf, uint32_t sector, uint8_t cnt)
{
  sd_error_status_type sta = SD_OK;
  long long lsector = sector;
  uint8_t n;

  if (!sdio_lock())
  {
    return SD_ERROR;
  }

  /* 整卡重初始化交给 task_sd 在后台完成：这里如果同步 sd_init()，
     卡上电慢或命令超时会让调用者（USB MSC 任务）阻塞数秒并触发看门狗 */
  if (sd_reinit_required) {
    sdio_unlock();
    return SD_ERROR;
  }

  /* data address is in block (512 byte) units. */
  lsector <<= 9;

  if((uint32_t)buf % 4 != 0)
  {
    for(n = 0; n < cnt; n++)
    {
      sta = sd_block_read(sdio_data_buffer, lsector + 512 * n, 512);
      memcpy(buf, sdio_data_buffer, 512);
      buf += 512;
      if(sta != SD_OK) break;
    }
  }
  else
  {
    /* 多块路径（CMD18）失败后会把整卡留在传输中状态，工程里已实测过；
       所有调用者（含 FatFS 相册/拍照）统一拆成单块，可靠性优先 */
    for(n = 0; n < cnt; n++)
    {
      sta = sd_block_read(buf + 512 * n, lsector + 512 * n, 512);
      if(sta != SD_OK) break;
    }
  }

  sd_data_result_note(sta);
  sdio_unlock();
  return sta;
}

/**
  * @brief  write sd card sector
  * @param  buf: write data buf
  * @param  sector: sector address
  * @param  cnt: sector count
  * @retval sd_error_status_type: sd card error code.
  */
sd_error_status_type sd_write_disk(const uint8_t *buf, uint32_t sector, uint8_t cnt)
{
  sd_error_status_type sta = SD_OK;
  uint8_t n;
  long long lsector = sector;

  if (!sdio_lock())
  {
    return SD_ERROR;
  }

  if (sd_reinit_required) {
    sdio_unlock();
    return SD_ERROR;
  }

  /* data address is in block (512 byte) units. */
  lsector <<= 9;

  if((uint32_t)buf % 4 != 0)
  {
    for(n = 0; n < cnt; n++)
    {
      memcpy(sdio_data_buffer, buf, 512);
      sta = sd_block_write(sdio_data_buffer, lsector + 512*n, 512);
      buf += 512;
      if(sta != SD_OK) break;
    }
  }
  else
  {
    /* 同读路径：多块写失败后卡可能停在 programming 状态，统一拆单块 */
    for(n = 0; n < cnt; n++)
    {
      sta = sd_block_write(buf + 512 * n, lsector + 512 * n, 512);
      if(sta != SD_OK) break;
    }
  }

  sd_data_result_note(sta);
  sdio_unlock();
  return sta;
}

/*-----------------------------------------------------------------------*/
/* Get Drive Status                                                      */
/*-----------------------------------------------------------------------*/
DSTATUS disk_status (
  BYTE pdrv    /* Physical drive nmuber to identify the drive */
)
{
  DSTATUS stat;
  int result;

  switch (pdrv) {
  case DEV_RAM :
    result = 1;
    stat = (DSTATUS)result;
    return stat;

  case DEV_MMC :
    result = sd_reinit_required ? STA_NOINIT : 0;
    stat = (DSTATUS)result;
    return stat;

  case DEV_USB :
    result = 1;
    stat = (DSTATUS)result;
    return stat;
  }
  return STA_NOINIT;
}



/*-----------------------------------------------------------------------*/
/* Inidialize a Drive                                                    */
/*-----------------------------------------------------------------------*/
DSTATUS disk_initialize (
  BYTE pdrv        /* Physical drive nmuber to identify the drive */
)
{
  DSTATUS stat;
  int result;

  switch (pdrv) {
  case DEV_RAM :
    result = 1;
    stat = (DSTATUS)result;
    return stat;

  case DEV_MMC :
    /* 整卡初始化只在 task_sd（或调度器启动前的 premount）执行：
       FatFS 的 mount_volume 会在任意任务里因 STA_NOINIT 调 disk_initialize，
       相册线程一旦同步跑 sd_init 会把 UI 冻住数秒 */
    if ((xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) &&
        (xTaskGetCurrentTaskHandle() != task_sd_handle))
    {
      return (DSTATUS)STA_NOINIT;
    }
    if (!sdio_lock())
    {
      return (DSTATUS)STA_NOINIT;
    }
    result = sd_init();
    sdio_unlock();
    if (result != 0) {
      log_error("disk_initialize [%d]\r\n",  result);
      /* FatFS 只把 STA_NOINIT 当失败；只报 STA_NODISK 会让 mount/f_mkfs 继续在坏卡上写 */
      stat = (DSTATUS)(STA_NOINIT | STA_NODISK);
    } else {
      sd_data_fail_count = 0;
      stat = (DSTATUS)0;
    }
    return stat;

  case DEV_USB :
    result = 1;
    stat = (DSTATUS)result;
    return stat;
  }
  return STA_NOINIT;
}



/*-----------------------------------------------------------------------*/
/* Read Sector(s)                                                        */
/*-----------------------------------------------------------------------*/
DRESULT disk_read (
  BYTE pdrv,    /* Physical drive nmuber to identify the drive */
  BYTE *buff,    /* Data buffer to store read data */
  LBA_t sector,  /* Start sector in LBA */
  UINT count    /* Number of sectors to read */
)
{
  DRESULT res;
  int result;
  uint8_t retry;

  switch (pdrv) {
  case DEV_RAM :
    result = 1;
    res = (DRESULT)result;
    return res;

  case DEV_MMC :
    retry = 3;
    while (1) {
      result = sd_read_disk(buff, sector, count);
      if (result == SD_OK) break;

      /* 只在数据超时/CRC 错时重试；卡已由底层 sd_init 尝试恢复，
         多试一次可避免把偶发总线错误直接升级成整张缩略图解码失败 */
      if ((result != SD_DATA_TIMEOUT) && (result != SD_DATA_FAIL)) break;
      if (--retry == 0) break;
      log_warning("disk_read retry [%d]\r\n",  result);
    }
    if (result != SD_OK) {
      log_error("disk_read [%d]\r\n",  result);
    }
    res = (result == SD_OK) ? RES_OK : RES_ERROR;
    return res;

  case DEV_USB :
    result = 1;
    res = (DRESULT)result;
    return res;
  }

  return RES_PARERR;
}



/*-----------------------------------------------------------------------*/
/* Write Sector(s)                                                       */
/*-----------------------------------------------------------------------*/
#if FF_FS_READONLY == 0

DRESULT disk_write (
  BYTE pdrv,      /* Physical drive nmuber to identify the drive */
  const BYTE *buff,  /* Data to be written */
  LBA_t sector,    /* Start sector in LBA */
  UINT count      /* Number of sectors to write */
)
{
  DRESULT res;
  int result;
  uint8_t retry;

  switch (pdrv) {
  case DEV_RAM :
    result = 1;
    res = (DRESULT)result;
    return res;

  case DEV_MMC :
    retry = 3;
    while (1) {
      result = sd_write_disk(buff, sector, count);
      if (result == SD_OK) break;

      if ((result != SD_DATA_TIMEOUT) && (result != SD_DATA_FAIL)) break;
      if (--retry == 0) break;
      log_warning("disk_write retry [%d]\r\n",  result);
    }
    if (result != SD_OK) {
      log_error("disk_write [%d]\r\n",  result);
    }
    res = (result == SD_OK) ? RES_OK : RES_ERROR;
    return res;

  case DEV_USB :
    result = 1;
    res = (DRESULT)result;
    return res;
  }

  return RES_PARERR;
}

#endif


/*-----------------------------------------------------------------------*/
/* Miscellaneous Functions                                               */
/*-----------------------------------------------------------------------*/
DRESULT disk_ioctl (
  BYTE pdrv,    /* Physical drive nmuber (0..) */
  BYTE cmd,    /* Control code */
  void *buff    /* Buffer to send/receive control data */
)
{
  DRESULT res;
  int result;

  switch (pdrv) {
  case DEV_RAM :
    result = 1;
    res = (DRESULT)result;
    return res;

  case DEV_MMC :
    switch(cmd){
      case CTRL_SYNC:
        result = RES_OK;
        break;
      case GET_SECTOR_SIZE:
        *(DWORD*)buff = 512;
        result = RES_OK;
        break;
      case GET_SECTOR_COUNT:
        *(DWORD*)buff = sd_card_info.card_capacity/512;
        result = RES_OK;
        break;
      case GET_BLOCK_SIZE:
        /* FatFS 要求的是“擦除块有多少个扇区”，不是字节数 */
        *(DWORD*)buff = (sd_card_info.card_blk_size >= 512) ? (sd_card_info.card_blk_size / 512) : 1;
        result = RES_OK;
        break;
      default:
        result = RES_PARERR;
        break;
    }
    if (result != SD_OK) {
      log_error("disk_ioctl [%d]\r\n",  result);
    }
    res = (DRESULT)result;
    return res;

  case DEV_USB :
    result = 1;
    res = (DRESULT)result;
    return res;
  }

  return RES_PARERR;
}
