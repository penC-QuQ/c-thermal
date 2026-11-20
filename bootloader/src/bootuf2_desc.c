/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2024 Zhaqian
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include "usbd_core.h"
#include "usbd_msc.h"
#include "bootuf2_desc.h"
#include "bootuf2.h"
#include "board_api.h"

#define USB_CONFIG_SIZE (9 + MSC_DESCRIPTOR_LEN)

volatile uint32_t bootuf2_last_write_ms;

static const uint8_t device_descriptor[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_0, 0x00, 0x00, 0x00, USBD_VID, USBD_PID, 0x0200, 0x01),
};

static const uint8_t config_descriptor_fs[] = {
    USB_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, 0x01, 0x01, USB_CONFIG_BUS_POWERED, USBD_MAX_POWER),
    MSC_DESCRIPTOR_INIT(0x00, BOOTUF2_OUT_EP, BOOTUF2_IN_EP, BOOTUF2_MAX_MPS_FS, 0x00)
};

static const char *string_descriptors[] = {
    (const char[]){WBVAL(USBD_LANGID_STRING)},
    USB_MANUFACTURER,
    USB_PRODUCT,
    "CTHERMAL0001",
};

static const uint8_t *device_descriptor_callback(uint8_t speed) {
    (void)speed;
    return device_descriptor;
}

static const uint8_t *config_descriptor_callback(uint8_t speed) {
    (void)speed;
    return config_descriptor_fs;
}

static const char *string_descriptor_callback(uint8_t speed, uint8_t index) {
    (void)speed;
    if (index > 3) {
        return NULL;
    }
    return string_descriptors[index];
}

const struct usb_descriptor bootuf2_descriptor = {
    .device_descriptor_callback = device_descriptor_callback,
    .config_descriptor_callback = config_descriptor_callback,
    .string_descriptor_callback = string_descriptor_callback,
};

void usbd_event_handler(uint8_t busid, uint8_t event) {
    (void)busid;

    switch (event) {
        case USBD_EVENT_CONFIGURED:
            board_usb_set_configured(true);
            bootuf2_init();
            bootuf2_last_write_ms = board_millis();
            break;

        case USBD_EVENT_RESET:
        case USBD_EVENT_DISCONNECTED:
        case USBD_EVENT_DEINIT:
        case USBD_EVENT_SUSPEND:
            board_usb_set_configured(false);
            break;

        case USBD_EVENT_RESUME:
            board_usb_set_configured(true);
            break;

        default:
            break;
    }
}

void bootuf2_note_activity(void) {
    bootuf2_last_write_ms = board_millis();
}

void usbd_msc_get_cap(uint8_t busid, uint8_t lun, uint32_t *block_num, uint32_t *block_size) {
    (void)busid;
    (void)lun;

    *block_num = bootuf2_get_sector_count();
    *block_size = bootuf2_get_sector_size();
}

int usbd_msc_sector_read(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length) {
    (void)busid;
    (void)lun;

    return boot2uf2_read_sector(sector, buffer, length / bootuf2_get_sector_size());
}

int usbd_msc_sector_write(uint8_t busid, uint8_t lun, uint32_t sector, uint8_t *buffer, uint32_t length) {
    (void)busid;
    (void)lun;

    bootuf2_last_write_ms = board_millis();
    return bootuf2_write_sector(sector, buffer, length / bootuf2_get_sector_size());
}
