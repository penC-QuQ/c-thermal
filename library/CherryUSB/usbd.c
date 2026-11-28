/*
 * Copyright (c) 2024, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbd_core.h"
#include "usbd_video.h"
#include "usbd_msc.h"
#include "usb_serial.h"
#include "usb_protocol.h"
#include "colour.h"
#include "at32_sdio.h"
#include "task_sd.h"
#include "main.h"
#include <stdalign.h>

#define USBD_VID           0xffe7
#define USBD_PID           0x0721
#define USBD_MAX_POWER     100
#define USBD_LANGID_STRING 1033

#define WINUSB_VENDOR_CODE 0x17

#define VIDEO_IN_EP  0x81
#define VIDEO_INT_EP 0x83
#define MSC_IN_EP  0x84
#define MSC_OUT_EP 0x04

#define CTRL_IN_EP  0x85
#define CTRL_OUT_EP 0x05
#define DATA_IN_EP  0x86

/* CDC ACM 虚拟串口：通知端点 + 数据收发端点 */
#define CDC_NOTIFY_EP 0x82
#define CDC_IN_EP     0x87
#define CDC_OUT_EP    0x02

#ifdef CONFIG_USB_HS
#define MAX_PAYLOAD_SIZE  1024 // for high speed with one transcations every one micro frame
#define VIDEO_PACKET_SIZE (unsigned int)(((MAX_PAYLOAD_SIZE / 1)) | (0x00 << 11))

// #define MAX_PAYLOAD_SIZE  2048 // for high speed with two transcations every one micro frame
// #define VIDEO_PACKET_SIZE (unsigned int)(((MAX_PAYLOAD_SIZE / 2)) | (0x01 << 11))

// #define MAX_PAYLOAD_SIZE  3072 // for high speed with three transcations every one micro frame
// #define VIDEO_PACKET_SIZE (unsigned int)(((MAX_PAYLOAD_SIZE / 3)) | (0x02 << 11))

#else
#define MAX_PAYLOAD_SIZE  64
#define VIDEO_PACKET_SIZE (unsigned int)(((MAX_PAYLOAD_SIZE / 1)) | (0x00 << 11))
#endif

#define WIDTH  (unsigned int)(32)
#define HEIGHT (unsigned int)(24)

#define CAM_FPS        (30)
#define INTERVAL       (unsigned long)(10000000 / CAM_FPS)
#define MIN_BIT_RATE   (unsigned long)(WIDTH * HEIGHT * 16 * CAM_FPS) //16 bit
#define MAX_BIT_RATE   (unsigned long)(WIDTH * HEIGHT * 16 * CAM_FPS)
#define MAX_FRAME_SIZE (unsigned long)(WIDTH * HEIGHT * 2)

#define VS_HEADER_SIZ (unsigned int)(VIDEO_SIZEOF_VS_INPUT_HEADER_DESC(1,1) + VIDEO_SIZEOF_VS_FORMAT_UNCOMPRESSED_DESC + VIDEO_SIZEOF_VS_FRAME_UNCOMPRESSED_DESC(1))

#define USB_VIDEO_DESC_SIZ (unsigned long)(9 +                            \
                                           VIDEO_VC_NOEP_DESCRIPTOR_LEN + \
                                           9 +                            \
                                           VS_HEADER_SIZ +                \
                                           6 +                            \
                                           9 +                            \
                                           7)

#ifdef CONFIG_USB_HS
#define MSC_MAX_MPS 512
#else
/* 全速 bulk 端点的最大包长必须用 64（USB2.0 规定 FS bulk 只允许 8/16/32/64）。
   原来写成 8：一次 512 B 的数据阶段要拆成 64 个 8 字节小包，每个小包都要
   等一次 IN/OUT 令牌 + 一次 TXFE/AVL 中断，实测整条通道只有 0.16 MB/s，
   64 KB 读要 395 ms —— 上电后 G: 盘要几十秒才能用就是这么来的。
   改成 64 后包数降到 1/8，吞吐随之回升到 USB FS 的实际上限附近。 */
#define MSC_MAX_MPS 64
#endif

#define CUSTOM_CTRL_DESC_SIZ (9 + 7 + 7 + 7)
/* IAD + 通信接口 + 4 个功能描述符 + 通知端点 + 数据接口 + 2 个数据端点 */
#define CDC_DESCRIPTOR_LEN (8 + 9 + 5 + 5 + 4 + 5 + 7 + 9 + 7 + 7)
#define USB_CONFIG_DESC_SIZ (USB_VIDEO_DESC_SIZ + MSC_DESCRIPTOR_LEN + CUSTOM_CTRL_DESC_SIZ + CDC_DESCRIPTOR_LEN)

#ifdef CONFIG_USBDEV_ADVANCE_DESC
static const uint8_t device_descriptor[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_1, 0xEF, 0x02, 0x01, USBD_VID, USBD_PID, 0x0001, 0x01)
};

static const uint8_t config_descriptor[] = {
    USB_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_DESC_SIZ, 0x06, 0x01, USB_CONFIG_BUS_POWERED, USBD_MAX_POWER),

    //VIDEO_VC_DESCRIPTOR_INIT(0x00, VIDEO_INT_EP, 0x0100, VIDEO_VC_TERMINAL_LEN, 48000000, 0x02),
    VIDEO_VC_NOEP_DESCRIPTOR_INIT(0x00, VIDEO_INT_EP, 0x0100, VIDEO_VC_TERMINAL_LEN, 48000000, 0x02),
    VIDEO_VS_DESCRIPTOR_INIT(0x01, 0x00, 0x00),
    VIDEO_VS_INPUT_HEADER_DESCRIPTOR_INIT(0x01, VS_HEADER_SIZ, VIDEO_IN_EP, 0x00),
    VIDEO_VS_FORMAT_UNCOMPRESSED_DESCRIPTOR_INIT(0x01, 0x01, VIDEO_GUID_YUY2),
    VIDEO_VS_FRAME_UNCOMPRESSED_DESCRIPTOR_INIT(0x01, WIDTH, HEIGHT, MIN_BIT_RATE, MAX_BIT_RATE, MAX_FRAME_SIZE, DBVAL(INTERVAL), 0x01, DBVAL(INTERVAL)),
    VIDEO_VS_COLOR_MATCHING_DESCRIPTOR_INIT(),
    VIDEO_VS_DESCRIPTOR_INIT(0x01, 0x01, 0x01),
    /* 1.2.2.2 Standard VideoStream Isochronous Video Data Endpoint Descriptor */
    USB_ENDPOINT_DESCRIPTOR_INIT(VIDEO_IN_EP, 0x05, VIDEO_PACKET_SIZE, 0x01),

    MSC_DESCRIPTOR_INIT(0x02, MSC_OUT_EP, MSC_IN_EP, MSC_MAX_MPS, 0x02),

    /* Interface 3: Control Port (Vendor Specific) */
    USB_INTERFACE_DESCRIPTOR_INIT(0x03, 0x00, 0x03, 0xFF, 0x00, 0x00, 0x02),
    USB_ENDPOINT_DESCRIPTOR_INIT(CTRL_OUT_EP, 0x02, 64, 0x00),
    USB_ENDPOINT_DESCRIPTOR_INIT(CTRL_IN_EP, 0x02, 64, 0x00),
    USB_ENDPOINT_DESCRIPTOR_INIT(DATA_IN_EP, 0x02, 64, 0x00),

    /* Interface 4/5: CDC ACM 虚拟串口（日志输出 + 上位机数据通道） */
    USB_IAD_DESCRIPTOR_INIT(USB_SERIAL_INTF_NUM, 0x02, 0x02, 0x02, 0x01),
    USB_INTERFACE_DESCRIPTOR_INIT(USB_SERIAL_INTF_NUM, 0x00, 0x01, 0x02, 0x02, 0x01, 0x00),
    0x05, 0x24, 0x00, 0x10, 0x01, /* Header Functional Descriptor */
    0x05, 0x24, 0x01, 0x00, 0x05, /* Call Management Functional Descriptor */
    0x04, 0x24, 0x02, 0x02,       /* Abstract Control Management Functional Descriptor */
    0x05, 0x24, 0x06, 0x04, 0x05, /* Union Functional Descriptor: 通信接口 4 管数据接口 5 */
    USB_ENDPOINT_DESCRIPTOR_INIT(CDC_NOTIFY_EP, 0x03, 8, 0x10),
    USB_INTERFACE_DESCRIPTOR_INIT(0x05, 0x00, 0x02, 0x0A, 0x00, 0x00, 0x00),
    USB_ENDPOINT_DESCRIPTOR_INIT(CDC_OUT_EP, 0x02, 64, 0x00),
    USB_ENDPOINT_DESCRIPTOR_INIT(CDC_IN_EP, 0x02, 64, 0x00),
};

static const uint8_t device_quality_descriptor[] = {
    ///////////////////////////////////////
    /// device qualifier descriptor
    ///////////////////////////////////////
    0x0a,
    USB_DESCRIPTOR_TYPE_DEVICE_QUALIFIER,
    0x10,
    0x02,
    0x00,
    0x00,
    0x00,
    0x40,
    0x00,
    0x00,
};

static const char *string_descriptors[] = {
    (const char[]){ 0x09, 0x04 }, /* Langid */
    "penC_QuQ",                  /* Manufacturer */
    "C-thermal",         /* Product */
    "114514",                 /* Serial Number */
};


const uint8_t WINUSB_WCIDDescriptor[] = {
    USB_MSOSV2_COMP_ID_SET_HEADER_DESCRIPTOR_INIT(10 + USB_MSOSV2_COMP_ID_FUNCTION_WINUSB_MULTI_DESCRIPTOR_LEN),
    USB_MSOSV2_COMP_ID_FUNCTION_WINUSB_MULTI_DESCRIPTOR_INIT(0x03),
};

const uint8_t USBD_BinaryObjectStoreDescriptor[] = {
    USB_BOS_HEADER_DESCRIPTOR_INIT(5 + USB_BOS_CAP_PLATFORM_WINUSB_DESCRIPTOR_LEN, 1),
    USB_BOS_CAP_PLATFORM_WINUSB_DESCRIPTOR_INIT(WINUSB_VENDOR_CODE, sizeof(WINUSB_WCIDDescriptor)),
};

const struct usb_msosv2_descriptor msosv2_desc = {
    .vendor_code = WINUSB_VENDOR_CODE,
    .compat_id = WINUSB_WCIDDescriptor,
    .compat_id_len = sizeof(WINUSB_WCIDDescriptor),
};

const struct usb_bos_descriptor bos_desc = {
    .string = USBD_BinaryObjectStoreDescriptor,
    .string_len = sizeof(USBD_BinaryObjectStoreDescriptor),
};

static const uint8_t *device_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return device_descriptor;
}

static const uint8_t *config_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return config_descriptor;
}

static const uint8_t *device_quality_descriptor_callback(uint8_t speed)
{
    (void)speed;
    return device_quality_descriptor;
}

static const char *string_descriptor_callback(uint8_t speed, uint8_t index)
{
    (void)speed;
    if (index > 3) {
        return NULL;
    }
    return string_descriptors[index];
}

const struct usb_descriptor video_descriptor = {
    .device_descriptor_callback = device_descriptor_callback,
    .config_descriptor_callback = config_descriptor_callback,
    .device_quality_descriptor_callback = device_quality_descriptor_callback,
    .string_descriptor_callback = string_descriptor_callback,
    .msosv2_descriptor = &msosv2_desc,
    .bos_descriptor = &bos_desc,
};
#else
const uint8_t video_descriptor[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_0, 0xef, 0x02, 0x01, USBD_VID, USBD_PID, 0x0001, 0x01),
    USB_CONFIG_DESCRIPTOR_INIT(USB_VIDEO_DESC_SIZ, 0x02, 0x01, USB_CONFIG_BUS_POWERED, USBD_MAX_POWER),
    //VIDEO_VC_DESCRIPTOR_INIT(0x00, VIDEO_INT_EP, 0x0100, VIDEO_VC_TERMINAL_LEN, 48000000, 0x02),
    VIDEO_VC_NOEP_DESCRIPTOR_INIT(0x00, VIDEO_INT_EP, 0x0100, VIDEO_VC_TERMINAL_LEN, 48000000, 0x02),
    VIDEO_VS_DESCRIPTOR_INIT(0x01, 0x00, 0x00),
    VIDEO_VS_INPUT_HEADER_DESCRIPTOR_INIT(0x01, VS_HEADER_SIZ, VIDEO_IN_EP, 0x00),
    VIDEO_VS_FORMAT_UNCOMPRESSED_DESCRIPTOR_INIT(0x01, 0x01, VIDEO_GUID_YUY2),
    VIDEO_VS_FRAME_UNCOMPRESSED_DESCRIPTOR_INIT(0x01, WIDTH, HEIGHT, MIN_BIT_RATE, MAX_BIT_RATE, MAX_FRAME_SIZE, DBVAL(INTERVAL), 0x01, DBVAL(INTERVAL)),
    VIDEO_VS_COLOR_MATCHING_DESCRIPTOR_INIT(),
    VIDEO_VS_DESCRIPTOR_INIT(0x01, 0x01, 0x01),
    /* 1.2.2.2 Standard VideoStream Isochronous Video Data Endpoint Descriptor */
    USB_ENDPOINT_DESCRIPTOR_INIT(VIDEO_IN_EP, 0x05, VIDEO_PACKET_SIZE, 0x01),

    ///////////////////////////////////////
    /// string0 descriptor
    ///////////////////////////////////////
    USB_LANGID_INIT(USBD_LANGID_STRING),
    ///////////////////////////////////////
    /// string1 descriptor
    ///////////////////////////////////////
    0x14,                       /* bLength */
    USB_DESCRIPTOR_TYPE_STRING, /* bDescriptorType */
    'C', 0x00,                  /* wcChar0 */
    'h', 0x00,                  /* wcChar1 */
    'e', 0x00,                  /* wcChar2 */
    'r', 0x00,                  /* wcChar3 */
    'r', 0x00,                  /* wcChar4 */
    'y', 0x00,                  /* wcChar5 */
    'U', 0x00,                  /* wcChar6 */
    'S', 0x00,                  /* wcChar7 */
    'B', 0x00,                  /* wcChar8 */
    ///////////////////////////////////////
    /// string2 descriptor
    ///////////////////////////////////////
    0x26,                       /* bLength */
    USB_DESCRIPTOR_TYPE_STRING, /* bDescriptorType */
    'C', 0x00,                  /* wcChar0 */
    'h', 0x00,                  /* wcChar1 */
    'e', 0x00,                  /* wcChar2 */
    'r', 0x00,                  /* wcChar3 */
    'r', 0x00,                  /* wcChar4 */
    'y', 0x00,                  /* wcChar5 */
    'U', 0x00,                  /* wcChar6 */
    'S', 0x00,                  /* wcChar7 */
    'B', 0x00,                  /* wcChar8 */
    ' ', 0x00,                  /* wcChar9 */
    'U', 0x00,                  /* wcChar10 */
    'V', 0x00,                  /* wcChar11 */
    'C', 0x00,                  /* wcChar12 */
    ' ', 0x00,                  /* wcChar13 */
    'D', 0x00,                  /* wcChar14 */
    'E', 0x00,                  /* wcChar15 */
    'M', 0x00,                  /* wcChar16 */
    'O', 0x00,                  /* wcChar17 */
    ///////////////////////////////////////
    /// string3 descriptor
    ///////////////////////////////////////
    0x16,                       /* bLength */
    USB_DESCRIPTOR_TYPE_STRING, /* bDescriptorType */
    '2', 0x00,                  /* wcChar0 */
    '0', 0x00,                  /* wcChar1 */
    '2', 0x00,                  /* wcChar2 */
    '1', 0x00,                  /* wcChar3 */
    '0', 0x00,                  /* wcChar4 */
    '3', 0x00,                  /* wcChar5 */
    '1', 0x00,                  /* wcChar6 */
    '0', 0x00,                  /* wcChar7 */
    '0', 0x00,                  /* wcChar8 */
    '0', 0x00,                  /* wcChar9 */
#ifdef CONFIG_USB_HS
    ///////////////////////////////////////
    /// device qualifier descriptor
    ///////////////////////////////////////
    0x0a,
    USB_DESCRIPTOR_TYPE_DEVICE_QUALIFIER,
    0x00,
    0x02,
    0x00,
    0x00,
    0x00,
    0x40,
    0x00,
    0x00,
#endif
    0x00
};
#endif

volatile bool tx_flag = 0;
volatile bool iso_tx_busy = false;
volatile bool thermal_data_tx_busy = false;

/* EP0 厂商请求：上位机 SDK 用 attach / keepalive / detach 维持会话。
   走 EP0 而不是 bulk 控制管道，避免和截图这类长命令抢 0x85 的应答。 */
static int usbd_session_vendor_handler(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    (void)busid;
    (void)data;

    if (setup->bRequest != USB_SESSION_REQUEST_CODE) {
        return -1;
    }

    *len = 0;

    switch (LO_BYTE(setup->wValue)) {
        case USB_SESSION_OP_DETACH:
            usb_protocol_sdk_detach();
            return 0;
        case USB_SESSION_OP_ATTACH:
            usb_protocol_sdk_attach();
            return 0;
        case USB_SESSION_OP_KEEPALIVE:
            usb_protocol_sdk_keepalive();
            return 0;
        default:
            return -1;
    }
}

static void usbd_event_handler(uint8_t busid, uint8_t event)
{
    switch (event) {
        case USBD_EVENT_RESET:
            thermal_data_tx_busy = false;
            usb_serial_reset();
            break;
        case USBD_EVENT_CONNECTED:
            break;
        case USBD_EVENT_DISCONNECTED:
            thermal_data_tx_busy = false;
            usb_serial_reset();
            break;
        case USBD_EVENT_RESUME:
            break;
        case USBD_EVENT_SUSPEND:
            break;
        case USBD_EVENT_CONFIGURED:
            tx_flag = 0;
            iso_tx_busy = false;
            thermal_data_tx_busy = false;
            extern uint8_t ctrl_rx_buffer[64];
            usbd_ep_start_read(busid, CTRL_OUT_EP, ctrl_rx_buffer, 64);
            break;
        case USBD_EVENT_SET_REMOTE_WAKEUP:
            break;
        case USBD_EVENT_CLR_REMOTE_WAKEUP:
            break;

        default:
            break;
    }
}

void usbd_video_open(uint8_t busid, uint8_t intf)
{
    (void)busid;
    (void)intf;
    tx_flag = 1;
    USB_LOG_RAW("OPEN\r\n");
    iso_tx_busy = false;
}
void usbd_video_close(uint8_t busid, uint8_t intf)
{
    (void)busid;
    (void)intf;
    USB_LOG_RAW("CLOSE\r\n");
    tx_flag = 0;
    iso_tx_busy = false;
}

void usbd_video_iso_callback(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    if (nbytes == 0) {
        return;
    }

    if (usbd_video_stream_split_transfer(busid, ep)) {
        /* one frame has done */
        iso_tx_busy = false;
    }
}

static struct usbd_endpoint video_in_ep = {
    .ep_cb = usbd_video_iso_callback,
    .ep_addr = VIDEO_IN_EP
};



static void usbd_ctrl_out_cb(uint8_t busid, uint8_t ep, uint32_t nbytes);
static void usbd_ctrl_in_cb(uint8_t busid, uint8_t ep, uint32_t nbytes);
static void usbd_data_in_cb(uint8_t busid, uint8_t ep, uint32_t nbytes);

static struct usbd_endpoint ctrl_out_ep_struct = {
    .ep_cb = usbd_ctrl_out_cb,
    .ep_addr = CTRL_OUT_EP
};
static struct usbd_endpoint ctrl_in_ep_struct = {
    .ep_cb = usbd_ctrl_in_cb,
    .ep_addr = CTRL_IN_EP
};
static struct usbd_endpoint data_in_ep_struct = {
    .ep_cb = usbd_data_in_cb,
    .ep_addr = DATA_IN_EP
};

static struct usbd_endpoint cdc_in_ep_struct = {
    .ep_cb = usb_serial_ep_in_done,
    .ep_addr = CDC_IN_EP
};
static struct usbd_endpoint cdc_out_ep_struct = {
    .ep_cb = usb_serial_ep_out,
    .ep_addr = CDC_OUT_EP
};

USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t ctrl_rx_buffer[64];
USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t ctrl_tx_buffer[64];

static void usbd_ctrl_out_cb(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid;
    (void)ep;
    extern void usbd_ctrl_out_packet_received(uint8_t *buf, uint32_t len);
    usbd_ctrl_out_packet_received(ctrl_rx_buffer, nbytes);
}

static void usbd_ctrl_in_cb(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid;
    (void)ep;
    (void)nbytes;
    // Transmission complete
}

static void usbd_data_in_cb(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid;
    (void)ep;
    (void)nbytes;
    // Thermal data transmission complete
    extern void task_usb_data_tx_done();
    task_usb_data_tx_done();
}


void task_usb_data_tx_done()
{
    thermal_data_tx_busy = false;
}

void usbd_send_thermal_data(float *data, uint32_t len)
{
    if (thermal_data_tx_busy) return;
    
    thermal_data_tx_busy = true;
    usbd_ep_start_write(0, 0x86, (uint8_t*)data, len * sizeof(float)); 
}



sd_error_status_type sd_read_disk(uint8_t *buf, uint32_t sector, uint8_t cnt);
sd_error_status_type sd_write_disk(const uint8_t *buf, uint32_t sector, uint8_t cnt);

/* SD 单块读写失败（数据超时/CRC 错）时的重试次数。
   重试成本几百微秒，但不重试就要让主机整笔命令失败并空等 7 s 超时。 */
#define MSC_SD_RETRY 3

bool usbd_msc_is_ready(uint8_t busid)
{
    (void)busid;
    return task_sd_is_mounted();
}

void usbd_msc_get_cap(uint8_t busid, uint8_t lun, uint32_t *block_num, uint32_t *block_size)
{
    (void)busid;
    (void)lun;
    if(task_sd_is_mounted()) {
        *block_num = sd_card_info.card_capacity/512; 
        *block_size = 512;
    } else {
        *block_num = 0;
        *block_size = 512;
    }
}
int usbd_msc_sector_read(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length)
{
    (void)busid;
    (void)lun;
    sd_error_status_type result = SD_ERROR;
    uint32_t blkcnt = length >> 9;
    uint32_t i;

    if( !task_sd_is_mounted() ) return -1;

    /* 逐块读：sd_mult_blocks_read() 的多块路径仍有缺陷（失败后整卡卡死），
       这里固定在已验证的单块路径上。
       SD 偶发数据超时/CRC 错（实测约每万块一次），一旦往上抛，主机整笔 64 KB
       读就失败并空等 7.3 s 才重试 —— 一次挂载里会出现十几次，白白多出一两分钟。
       所以在这一层重试：多花的只有几百微秒，换来主机永远看不到失败。 */
    for(i = 0; i < blkcnt; i++) {
        uint8_t retry = MSC_SD_RETRY;

        while(1) {
            result = sd_read_disk(buffer + (i << 9), sector + i, 1);
            if(result == SD_OK) {
                break;
            }
            if(--retry == 0) {
                log_error("usbd_msc_sector_read [%d] @%lu\r\n", (int)result, (unsigned long)(sector + i));
                return -1;
            }
            log_warning("usbd_msc_sector_read retry [%d] @%lu\r\n", (int)result, (unsigned long)(sector + i));
        }
    }

    return 0;
}

int usbd_msc_sector_write(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length)
{
    (void)busid;
    (void)lun;
    sd_error_status_type result = SD_ERROR;
    uint32_t blkcnt = length >> 9;
    uint32_t i;

    if( !task_sd_is_mounted() ) return -1;

    /* 同上：逐块写，避开 sd_mult_blocks_write() 的多块路径；SD 偶发数据错误在这一层重试 */
    for(i = 0; i < blkcnt; i++) {
        uint8_t retry = MSC_SD_RETRY;

        while(1) {
            result = sd_write_disk(buffer + (i << 9), sector + i, 1);
            if(result == SD_OK) {
                break;
            }
            if(--retry == 0) {
                log_error("usbd_msc_sector_write [%d] @%lu\r\n", (int)result, (unsigned long)(sector + i));
                return -1;
            }
            log_warning("usbd_msc_sector_write retry [%d] @%lu\r\n", (int)result, (unsigned long)(sector + i));
        }
    }
    return 0;
}


struct usbd_interface intf0;
struct usbd_interface intf1;
struct usbd_interface intf2;
struct usbd_interface intf3;
struct usbd_interface intf4;

void usbd_init()
{
    uint8_t busid = 0;
    uintptr_t reg_base = OTGFS1_BASE;
    usbd_desc_register(busid, &video_descriptor);

    usbd_add_interface(busid, usbd_video_init_intf(busid, &intf0, INTERVAL, MAX_FRAME_SIZE, MAX_PAYLOAD_SIZE));
    usbd_add_interface(busid, usbd_video_init_intf(busid, &intf1, INTERVAL, MAX_FRAME_SIZE, MAX_PAYLOAD_SIZE));
    usbd_add_endpoint(busid, &video_in_ep);

    usbd_add_interface(busid, usbd_msc_init_intf(busid, &intf2, MSC_OUT_EP, MSC_IN_EP));
    /* 相机把 SD 卷作为只读相册暴露：设备端 FatFS 与主机同时写同一 FAT 卷
       会造成目录项首簇被主机旧缓存覆盖（实测 chkdsk 报 first allocation unit invalid），
       只读可让 Windows 完全不写该卷，照片仍可浏览/复制 */
    usbd_msc_set_readonly(busid, true);

    intf3.vendor_handler = usbd_session_vendor_handler;
    usbd_add_interface(busid, &intf3);
    usbd_add_endpoint(busid, &ctrl_in_ep_struct);
    usbd_add_endpoint(busid, &ctrl_out_ep_struct);
    usbd_add_endpoint(busid, &data_in_ep_struct);

    intf4.class_interface_handler = usb_serial_class_request;
    intf4.notify_handler = usb_serial_notify;
    usbd_add_interface(busid, &intf4);
    usbd_add_endpoint(busid, &cdc_in_ep_struct);
    usbd_add_endpoint(busid, &cdc_out_ep_struct);

    usbd_initialize(busid, reg_base, usbd_event_handler);
}


void usbd_reset() {
    usbd_deinitialize(0);
    usbd_init();
}

USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t packet_buffer[MAX_PAYLOAD_SIZE];
//USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t frame_buffer[32 * 1024];
extern YUYV_t img_uvc_yuyv[32*24/2];

void usbd_video_send_frame(uint8_t busid)
{
    if (tx_flag) {
        if(!iso_tx_busy) {
            iso_tx_busy = true;
            usbd_video_stream_start_write(busid, VIDEO_IN_EP, packet_buffer, (uint8_t *)img_uvc_yuyv, sizeof(img_uvc_yuyv), true);
        }
    }
}