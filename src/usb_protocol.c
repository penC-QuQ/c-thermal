#include "usb_protocol.h"
#include "task_thermal.h"
#include "main.h"
#include "encoder.h"
#include "power.h"
#include "settings.h"
#include "scale.h"
#include "rtc.h"
#include "xmc_lcd.h"
#include "lvgl.h"
#include "display/lv_display_private.h"
#include "MLX90640_API.h"
#include "usbd_core.h"
#include "log.h"
#include "boot_flag.h"
#include "version.h"
#include <string.h>
#include <math.h>

#define DATA_IN_EP 0x86

extern lv_indev_t * indev;
extern lv_display_t * disp;
extern float emissivity;
extern uint8_t ctrl_rx_buffer[64];
extern volatile bool thermal_data_tx_busy;
uint16_t lcd_backlight_get_brightness(void);

static lv_indev_read_cb_t orig_indev_read_cb = NULL;
static lv_display_flush_cb_t orig_display_flush_cb = NULL;

/* 虚拟按键队列与状态 */
typedef struct {
    encoder_pin_t pin;
    uint16_t hold_ms;
} encoder_sim_item_t;

static encoder_sim_item_t sim_queue[16];
static volatile uint8_t sim_head = 0;
static volatile uint8_t sim_tail = 0;
static int32_t sim_up_ticks_remaining = 0;

/* 屏幕分块捕获缓存 */
__attribute__((aligned(4))) static uint8_t usb_capture_buf[320 * 48 * 2];
volatile bool usb_cap_active = false;
int32_t usb_cap_y1 = 0;
int32_t usb_cap_y2 = 0;

/* 0x07 原始温度发送缓冲：USB DMA 要求 4 字节对齐，且发送期间不能被快照覆写 */
__attribute__((aligned(4))) static int16_t thermal_tx_buf[USB_THERMAL_DATA_LEN];

/* 接收与发送缓存 */
static uint8_t rx_packet_data[64];
static uint32_t rx_packet_len = 0;
static volatile bool rx_packet_ready = false;

extern uint8_t ctrl_tx_buffer[64];

static void usb_proto_indev_read_cb(lv_indev_t * indev_drv, lv_indev_data_t * data)
{
    if (orig_indev_read_cb) {
        orig_indev_read_cb(indev_drv, data);
    }

    if (sim_up_ticks_remaining > 0) {
        sim_up_ticks_remaining--;
        data->state = LV_INDEV_STATE_PRESSED;
        return;
    }

    if (sim_head != sim_tail) {
        encoder_sim_item_t item = sim_queue[sim_head];
        sim_head = (sim_head + 1) % 16;

        if (item.pin == ENCODER_PIN_LEFT) {
            data->enc_diff = -1;
        } else if (item.pin == ENCODER_PIN_RIGHT) {
            data->enc_diff = 1;
        } else if (item.pin == ENCODER_PIN_UP) {
            uint16_t h = item.hold_ms;
            if (h < 50) h = 60;
            sim_up_ticks_remaining = h / 17;
            if (sim_up_ticks_remaining < 1) sim_up_ticks_remaining = 1;
            data->state = LV_INDEV_STATE_PRESSED;
        }
    }
}

static void usb_proto_disp_flush_cb(lv_display_t * disp_drv, const lv_area_t * area, uint8_t * px_map)
{
    if (usb_cap_active) {
        int32_t x1 = area->x1;
        int32_t x2 = area->x2;
        int32_t y1 = area->y1;
        int32_t y2 = area->y2;

        if (!(x2 < 0 || x1 >= 320 || y2 < usb_cap_y1 || y1 > usb_cap_y2)) {
            int32_t render_w = x2 - x1 + 1;
            int32_t clip_x1 = (x1 < 0) ? 0 : x1;
            int32_t clip_x2 = (x2 >= 320) ? 319 : x2;
            int32_t copy_w = clip_x2 - clip_x1 + 1;
            int32_t src_x_offset = clip_x1 - x1;
            uint16_t *src = (uint16_t *)px_map;

            if (copy_w > 0 && render_w > 0) {
                for (int32_t y = y1; y <= y2; y++) {
                    if (y >= usb_cap_y1 && y <= usb_cap_y2) {
                        int32_t target_y = y - usb_cap_y1;
                        if (target_y >= 0 && target_y < 48) {
                            memcpy(&((uint16_t*)usb_capture_buf)[target_y * 320 + clip_x1],
                                   src + src_x_offset,
                                   (size_t)copy_w * 2);
                        }
                    }
                    src += render_w;
                }
            }
            if (clip_x2 >= 319 && y2 >= usb_cap_y2) {
                usb_cap_active = false;
            }
        }
    }

    if (orig_display_flush_cb) {
        orig_display_flush_cb(disp_drv, area, px_map);
    }
}

static void sim_power_key_click(void)
{
    lv_lock();
    void async_call_cb(void* val);
    lv_async_call(async_call_cb, NULL);
    lv_unlock();
}

static void encoder_sim_trigger(encoder_pin_t pin, uint16_t hold_ms)
{
    uint8_t next = (sim_tail + 1) % 16;
    if (next != sim_head) {
        sim_queue[sim_tail].pin = pin;
        sim_queue[sim_tail].hold_ms = hold_ms;
        sim_tail = next;
    } else {
        log_warning("虚拟按键队列已满\r\n");
    }
}

/* SDK 会话状态：attach 之后靠心跳续命，超时按掉线处理（上位机异常退出时图标能自己灭掉）。
   这几个函数都从 USB 中断里调用，只累加计数、不碰 FreeRTOS 的 tick 接口
   （xTaskGetTickCount 内部是 taskENTER_CRITICAL，在中断里会命中 port.c 的 configASSERT）。 */
static volatile bool sdk_attached = false;
static volatile uint32_t sdk_alive_events = 0;
static uint32_t sdk_seen_events = 0;
static TickType_t sdk_last_alive = 0;

void usb_protocol_sdk_attach(void)
{
    sdk_attached = true;
    sdk_alive_events++;
}

void usb_protocol_sdk_keepalive(void)
{
    sdk_alive_events++;
}

void usb_protocol_sdk_detach(void)
{
    sdk_attached = false;
}

/* 只在任务上下文调用：把中断里累加的存活计数换算成 tick，再判断心跳是否超时 */
bool usb_protocol_sdk_connected(void)
{
    TickType_t now = xTaskGetTickCount();

    if (sdk_alive_events != sdk_seen_events) {
        sdk_seen_events = sdk_alive_events;
        sdk_last_alive = now;
    }

    if (!sdk_attached) return false;

    return (now - sdk_last_alive) < pdMS_TO_TICKS(USB_SESSION_TIMEOUT_MS);
}

void usb_protocol_init(void)
{
    static bool usb_proto_initialized = false;
    if (usb_proto_initialized) return;

    if (indev && lv_indev_get_read_cb(indev) != usb_proto_indev_read_cb) {
        orig_indev_read_cb = lv_indev_get_read_cb(indev);
        lv_indev_set_read_cb(indev, usb_proto_indev_read_cb);
    }
    if (disp && disp->flush_cb != usb_proto_disp_flush_cb) {
        orig_display_flush_cb = disp->flush_cb;
        lv_display_set_flush_cb(disp, usb_proto_disp_flush_cb);
    }
    usb_proto_initialized = true;
}

void usb_protocol_rx_isr(const uint8_t *buf, uint32_t len)
{
    if (len > 64) len = 64;
    memcpy(rx_packet_data, buf, len);
    rx_packet_len = len;
    rx_packet_ready = true;

    /* 有厂商端口的数据往来也算 SDK 活着，心跳丢一两拍时不会误判掉线 */
    if (sdk_attached) {
        sdk_alive_events++;
    }
}

void usb_protocol_poll(void)
{
    if (!rx_packet_ready) return;
    rx_packet_ready = false;

    uint8_t *data = rx_packet_data;
    uint32_t len = rx_packet_len;

    if (len < 4 || data[0] != 0xAA || data[1] != 0x55) {
        usbd_ep_start_read(0, 0x05, ctrl_rx_buffer, 64);
        return;
    }

    uint8_t cmd = data[2];
    uint32_t off_check = 0;
    if (len >= 8) {
        off_check = (uint32_t)data[4] | ((uint32_t)data[5] << 8) | ((uint32_t)data[6] << 16) | ((uint32_t)data[7] << 24);
    }
    if (cmd != USB_CMD_SCREEN_READ_CHUNK || off_check == 0) {
        log_info("USB CMD: 0x%02X\r\n", cmd);
    }

    if (cmd == USB_CMD_PING) {
        memset(ctrl_tx_buffer, 0, 13);
        ctrl_tx_buffer[0] = 0xAA;
        ctrl_tx_buffer[1] = 0x55;
        ctrl_tx_buffer[2] = USB_CMD_PING;
        ctrl_tx_buffer[3] = 0x00;
        ctrl_tx_buffer[4] = 320 & 0xFF;
        ctrl_tx_buffer[5] = (320 >> 8) & 0xFF;
        ctrl_tx_buffer[6] = 240 & 0xFF;
        ctrl_tx_buffer[7] = (240 >> 8) & 0xFF;
        ctrl_tx_buffer[8] = 1;
        ctrl_tx_buffer[9] = C_THERMAL_VERSION_MAJOR;
        ctrl_tx_buffer[10] = C_THERMAL_VERSION_MINOR;
        ctrl_tx_buffer[11] = USB_PING_CAP_THERMAL_RAW;
        ctrl_tx_buffer[12] = C_THERMAL_VERSION_PATCH;
        usbd_ep_start_write(0, 0x85, ctrl_tx_buffer, 13);
    }
    else if (cmd == USB_CMD_THERMAL_READ) {
        uint8_t status = USB_THERMAL_STATUS_OK;
        thermal_snapshot_t info;
        memset(&info, 0, sizeof(info));

        if (thermal_data_tx_busy) {
            status = USB_THERMAL_STATUS_BUSY;
        } else if (task_thermal_is_suspended()) {
            task_thermal_snapshot_read(&info, NULL, NULL, 0);
            status = USB_THERMAL_STATUS_NO_FRAME;
        } else if (!task_thermal_snapshot_read(&info, thermal_tx_buf, NULL, USB_THERMAL_DATA_LEN)) {
            status = USB_THERMAL_STATUS_NO_FRAME;
        }

        if (status == USB_THERMAL_STATUS_OK) {
            thermal_data_tx_busy = true;
            if (usbd_ep_start_write(0, DATA_IN_EP, (const uint8_t *)thermal_tx_buf,
                                    USB_THERMAL_DATA_LEN * sizeof(int16_t)) != 0) {
                thermal_data_tx_busy = false;
                status = USB_THERMAL_STATUS_ERROR;
            }
        }

        memset(ctrl_tx_buffer, 0, USB_THERMAL_ACK_LEN);
        ctrl_tx_buffer[0] = 0xAA;
        ctrl_tx_buffer[1] = 0x55;
        ctrl_tx_buffer[2] = USB_CMD_THERMAL_READ;
        ctrl_tx_buffer[3] = status;
        ctrl_tx_buffer[4] = USB_THERMAL_ROWS & 0xFF;
        ctrl_tx_buffer[5] = (USB_THERMAL_ROWS >> 8) & 0xFF;
        ctrl_tx_buffer[6] = USB_THERMAL_COLS & 0xFF;
        ctrl_tx_buffer[7] = (USB_THERMAL_COLS >> 8) & 0xFF;
        ctrl_tx_buffer[8] = USB_THERMAL_FORMAT_CENTI_C;
        ctrl_tx_buffer[9] = info.flags;
        ctrl_tx_buffer[10] = USB_THERMAL_HEADER_VERSION & 0xFF;
        ctrl_tx_buffer[11] = (USB_THERMAL_HEADER_VERSION >> 8) & 0xFF;
        memcpy(&ctrl_tx_buffer[12], &info.seq, sizeof(info.seq));
        memcpy(&ctrl_tx_buffer[16], &info.ta_raw, sizeof(info.ta_raw));
        memcpy(&ctrl_tx_buffer[18], &info.ta_used, sizeof(info.ta_used));
        memcpy(&ctrl_tx_buffer[20], &info.tmin, sizeof(info.tmin));
        memcpy(&ctrl_tx_buffer[22], &info.tmax, sizeof(info.tmax));
        memcpy(&ctrl_tx_buffer[24], &info.tcenter, sizeof(info.tcenter));

        usbd_ep_start_write(0, 0x85, ctrl_tx_buffer, USB_THERMAL_ACK_LEN);
    }
    else if (cmd == USB_CMD_REBOOT_BOOTLOADER) {
        memset(ctrl_tx_buffer, 0, 4);
        ctrl_tx_buffer[0] = 0xAA;
        ctrl_tx_buffer[1] = 0x55;
        ctrl_tx_buffer[2] = USB_CMD_REBOOT_BOOTLOADER;
        ctrl_tx_buffer[3] = 0x00;
        usbd_ep_start_write(0, 0x85, ctrl_tx_buffer, 4);
        vTaskDelay(pdMS_TO_TICKS(50));
        boot_flag_request_uf2();
    }
    else if (cmd == USB_CMD_KEY_SIM) {
        uint8_t status = 0;
        if (len >= 8) {
            uint8_t key_id = data[4];
            uint8_t count = data[5];
            uint16_t hold_ms = data[6] | (data[7] << 8);
            if (count == 0) count = 1;
            if (count > 16) count = 16;

            if (key_id < 1 || key_id > 4) {
                status = 1;
            } else {
                for (uint8_t i = 0; i < count; i++) {
                    if (key_id == 1) {
                        encoder_sim_trigger(ENCODER_PIN_LEFT, 0);
                    } else if (key_id == 2) {
                        encoder_sim_trigger(ENCODER_PIN_RIGHT, 0);
                    } else if (key_id == 3) {
                        encoder_sim_trigger(ENCODER_PIN_UP, hold_ms);
                    } else if (key_id == 4) {
                        sim_power_key_click();
                    }
                }
            }
        } else {
            status = 1;
        }
        memset(ctrl_tx_buffer, 0, 8);
        ctrl_tx_buffer[0] = 0xAA;
        ctrl_tx_buffer[1] = 0x55;
        ctrl_tx_buffer[2] = USB_CMD_KEY_SIM;
        ctrl_tx_buffer[3] = status;
        usbd_ep_start_write(0, 0x85, ctrl_tx_buffer, 8);
    }
    else if (cmd == USB_CMD_SETTINGS_GET) {
        memset(ctrl_tx_buffer, 0, 48);
        ctrl_tx_buffer[0] = 0xAA;
        ctrl_tx_buffer[1] = 0x55;
        ctrl_tx_buffer[2] = USB_CMD_SETTINGS_GET;
        ctrl_tx_buffer[3] = 0x00;

        uint32_t val;
        val = settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MAX);
        memcpy(&ctrl_tx_buffer[4], &val, 4);
        val = settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_MIN);
        memcpy(&ctrl_tx_buffer[8], &val, 4);
        val = settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_CENTER);
        memcpy(&ctrl_tx_buffer[12], &val, 4);
        val = settings_get_config(SETTINGS_CONFIG_SWITCH_SHOW_HISTOGRAM);
        memcpy(&ctrl_tx_buffer[16], &val, 4);
        val = settings_get_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE);
        memcpy(&ctrl_tx_buffer[20], &val, 4);
        val = settings_get_config(SETTINGS_CONFIG_U32_FPS);
        memcpy(&ctrl_tx_buffer[24], &val, 4);

        rtc_time_t rtc_t = rtc_get_time();
        ctrl_tx_buffer[28] = rtc_t.year;
        ctrl_tx_buffer[29] = rtc_t.month;
        ctrl_tx_buffer[30] = rtc_t.day;
        ctrl_tx_buffer[31] = rtc_t.hour;
        ctrl_tx_buffer[32] = rtc_t.min;
        ctrl_tx_buffer[33] = rtc_t.sec;

        uint16_t bl = lcd_backlight_get_brightness();
        memcpy(&ctrl_tx_buffer[34], &bl, 2);

        memcpy(&ctrl_tx_buffer[36], &emissivity, 4);

        val = settings_get_config(SETTINGS_CONFIG_U32_LANGUAGE);
        memcpy(&ctrl_tx_buffer[40], &val, 4);

        val = settings_get_config(SETTINGS_CONFIG_U32_SCALE_ALGORITHM);
        memcpy(&ctrl_tx_buffer[44], &val, 4);

        usbd_ep_start_write(0, 0x85, ctrl_tx_buffer, 48);
    }
    else if (cmd == USB_CMD_SETTINGS_SET) {
        uint8_t status = 0;
        if (len >= 12) {
            uint8_t param_id = data[4];
            uint32_t value = data[8] | (data[9] << 8) | (data[10] << 16) | (data[11] << 24);

            if (param_id <= 3) {
                if (value > 1) {
                    status = 1;
                } else {
                    settings_set_config((settings_config_t)param_id, value);
                    lv_lock();
                    lv_obj_send_event(lv_screen_active(), LV_EVENT_REFRESH, NULL);
                    lv_unlock();
                }
            } else if (param_id == 4) {
                if (value > 3) {
                    status = 1;
                } else {
                    settings_set_config(SETTINGS_CONFIG_U32_GRADIENT_STYLE, value);
                    lv_lock();
                    lv_obj_send_event(lv_screen_active(), LV_EVENT_REFRESH, NULL);
                    lv_unlock();
                }
            } else if (param_id == 5) {
                if (value > 7) {
                    status = 1;
                } else {
                    MLX90640_SetRefreshRate(0x66, (uint8_t)value);
                    settings_set_config(SETTINGS_CONFIG_U32_FPS, value);
                    lv_lock();
                    lv_obj_send_event(lv_screen_active(), LV_EVENT_REFRESH, NULL);
                    lv_unlock();
                }
            } else if (param_id == 6) {
                uint8_t y = (value >> 16) & 0xFF;
                uint8_t m = (value >> 8) & 0xFF;
                uint8_t d = value & 0xFF;
                if (y > 99 || m < 1 || m > 12 || d < 1 || d > 31) {
                    status = 1;
                } else {
                    rtc_set_date(y, m, d);
                    lv_lock();
                    lv_obj_send_event(lv_screen_active(), LV_EVENT_REFRESH, NULL);
                    lv_unlock();
                }
            } else if (param_id == 7) {
                uint8_t h = (value >> 8) & 0xFF;
                uint8_t mn = value & 0xFF;
                if (h > 23 || mn > 59) {
                    status = 1;
                } else {
                    rtc_set_time(h, mn);
                    lv_lock();
                    lv_obj_send_event(lv_screen_active(), LV_EVENT_REFRESH, NULL);
                    lv_unlock();
                }
            } else if (param_id == 8) {
                if (value > 1000) {
                    status = 1;
                } else {
                    lcd_backlight_set_brightness((uint16_t)value);
                    settings_set_config(SETTINGS_CONFIG_U32_BRIGHTNESS, value);
                    lv_lock();
                    lv_obj_send_event(lv_screen_active(), LV_EVENT_REFRESH, NULL);
                    lv_unlock();
                }
            } else if (param_id == 9) {
                float e_val;
                memcpy(&e_val, &value, 4);
                if (isnan(e_val) || e_val < 0.1f || e_val > 1.0f) {
                    status = 1;
                } else {
                    emissivity = e_val;
                }
            } else if (param_id == 10) {
                settings_reset();
                lcd_backlight_set_brightness((uint16_t)settings_get_config(SETTINGS_CONFIG_U32_BRIGHTNESS));
                lv_lock();
                lv_obj_send_event(lv_screen_active(), LV_EVENT_REFRESH, NULL);
                lv_unlock();
            } else if (param_id == 11) {
                if (value > SETTINGS_LANGUAGE_ZH) {
                    status = 1;
                } else {
                    settings_set_config(SETTINGS_CONFIG_U32_LANGUAGE, value);
                    lv_lock();
                    lv_obj_send_event(lv_screen_active(), LV_EVENT_REFRESH, NULL);
                    lv_unlock();
                }
            } else if (param_id == 12) {
                if (value > SCALE_ALGORITHM_BILINEAR_FAST) {
                    status = 1;
                } else {
                    settings_set_config(SETTINGS_CONFIG_U32_SCALE_ALGORITHM, value);
                    lv_lock();
                    lv_obj_send_event(lv_screen_active(), LV_EVENT_REFRESH, NULL);
                    lv_unlock();
                }
            } else {
                status = 1;
            }
        } else {
            status = 1;
        }

        memset(ctrl_tx_buffer, 0, 8);
        ctrl_tx_buffer[0] = 0xAA;
        ctrl_tx_buffer[1] = 0x55;
        ctrl_tx_buffer[2] = USB_CMD_SETTINGS_SET;
        ctrl_tx_buffer[3] = status;
        usbd_ep_start_write(0, 0x85, ctrl_tx_buffer, 8);
    }
    else if (cmd == USB_CMD_SCREEN_READ_CHUNK) {
        uint8_t status = 0;
        uint32_t offset = 0;
        uint32_t length = 0;
        if (len >= 12) {
            offset = (uint32_t)data[4] | ((uint32_t)data[5] << 8) | ((uint32_t)data[6] << 16) | ((uint32_t)data[7] << 24);
            length = (uint32_t)data[8] | ((uint32_t)data[9] << 8) | ((uint32_t)data[10] << 16) | ((uint32_t)data[11] << 24);
        } else {
            status = 1;
        }

        if (status == 0) {
            if (length == 0 || offset >= 153600 || length > (153600 - offset) || (offset % 640 != 0) || (length % 640 != 0) || length > 30720) {
                status = 1;
                length = 0;
            }
        }

        if (status == 0 && length > 0) {
            /* 等待上一次 DATA_IN_EP 发送完成，避免覆盖 usb_capture_buf 或冲突端点传输 */
            uint32_t tx_wait_ms = 0;
            while (thermal_data_tx_busy && tx_wait_ms < 100) {
                vTaskDelay(pdMS_TO_TICKS(1));
                tx_wait_ms += 1;
            }
            if (thermal_data_tx_busy) {
                status = 1;
                length = 0;
            }
        }

        if (status == 0 && length > 0) {
            int32_t y1 = (int32_t)(offset / 640);
            int32_t y2 = (int32_t)((offset + length) / 640 - 1);

            usb_cap_y1 = y1;
            usb_cap_y2 = y2;
            usb_cap_active = true;

            lv_lock();
            lv_area_t area = {0, (lv_coord_t)y1, 319, (lv_coord_t)y2};
            lv_obj_invalidate_area(lv_screen_active(), &area);
            lv_unlock();

            uint32_t wait_ms = 0;
            while (usb_cap_active && wait_ms < 200) {
                vTaskDelay(pdMS_TO_TICKS(2));
                wait_ms += 2;
            }
            if (usb_cap_active) {
                usb_cap_active = false;
                status = 1;
                length = 0;
            }
        }

        /* 先挂起 DATA_IN_EP 数据传输并校验结果，再通过 0x85 通知上位机读取 */
        if (status == 0 && length > 0) {
            thermal_data_tx_busy = true;
            if (usbd_ep_start_write(0, DATA_IN_EP, usb_capture_buf, length) != 0) {
                thermal_data_tx_busy = false;
                status = 1;
                length = 0;
            }
        }

        memset(ctrl_tx_buffer, 0, 8);
        ctrl_tx_buffer[0] = 0xAA;
        ctrl_tx_buffer[1] = 0x55;
        ctrl_tx_buffer[2] = USB_CMD_SCREEN_READ_CHUNK;
        ctrl_tx_buffer[3] = status;
        ctrl_tx_buffer[4] = length & 0xFF;
        ctrl_tx_buffer[5] = (length >> 8) & 0xFF;
        ctrl_tx_buffer[6] = (length >> 16) & 0xFF;
        ctrl_tx_buffer[7] = (length >> 24) & 0xFF;

        usbd_ep_start_write(0, 0x85, ctrl_tx_buffer, 8);
    }

    usbd_ep_start_read(0, 0x05, ctrl_rx_buffer, 64);
}
