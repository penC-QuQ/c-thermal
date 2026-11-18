#include "main.h"
#include "usb_serial.h"
#include "usbd_core.h"

/* CDC 1.2 里 ACM 类请求编码 */
#define CDC_SET_LINE_CODING        0x20
#define CDC_GET_LINE_CODING        0x21
#define CDC_SET_CONTROL_LINE_STATE 0x22
#define CDC_SEND_BREAK             0x23

#define CDC_LINE_STATE_DTR 0x0001

#define USB_SERIAL_TX_BUF_SIZE 1024
#define USB_SERIAL_RX_BUF_SIZE 256
#define USB_SERIAL_PACKET_SIZE 64

static volatile bool serial_configured = false;
static volatile bool serial_opened = false;
static volatile bool tx_busy = false;

static uint8_t tx_ring[USB_SERIAL_TX_BUF_SIZE];
static volatile uint32_t tx_head = 0;
static volatile uint32_t tx_tail = 0;
static uint8_t rx_ring[USB_SERIAL_RX_BUF_SIZE];
static volatile uint32_t rx_head = 0;
static volatile uint32_t rx_tail = 0;

/* 直接交给 dwc2 端点传输，必须 4 字节对齐（port 里对此有 USB_ASSERT_MSG） */
__attribute__((aligned(4))) static uint8_t tx_packet[USB_SERIAL_PACKET_SIZE];
__attribute__((aligned(4))) static uint8_t rx_packet[USB_SERIAL_PACKET_SIZE];

/* 主机下发的线路编码，GET_LINE_CODING 原样回送；默认 115200 8N1 */
static uint8_t line_coding[7] = { 0x00, 0xC2, 0x01, 0x00, 0x00, 0x00, 0x08 };

/* printf 可能在调度器启动前就被调用，这里用保存 PRIMASK 的临界区，不能用 taskENTER_CRITICAL */
static inline uint32_t irq_save(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static inline void irq_restore(uint32_t primask)
{
    __set_PRIMASK(primask);
}

static uint32_t tx_ring_put(const uint8_t *data, uint32_t len)
{
    uint32_t written = 0;
    uint32_t primask = irq_save();

    while (written < len) {
        uint32_t next = (tx_head + 1) % USB_SERIAL_TX_BUF_SIZE;
        if (next == tx_tail) break;
        tx_ring[tx_head] = data[written];
        tx_head = next;
        written++;
    }

    irq_restore(primask);
    return written;
}

static uint32_t tx_ring_get(uint8_t *data, uint32_t len)
{
    uint32_t read = 0;
    uint32_t primask = irq_save();

    while (read < len && tx_tail != tx_head) {
        data[read] = tx_ring[tx_tail];
        tx_tail = (tx_tail + 1) % USB_SERIAL_TX_BUF_SIZE;
        read++;
    }

    irq_restore(primask);
    return read;
}

static void rx_ring_put(const uint8_t *data, uint32_t len)
{
    uint32_t primask = irq_save();

    for (uint32_t i = 0; i < len; i++) {
        uint32_t next = (rx_head + 1) % USB_SERIAL_RX_BUF_SIZE;
        if (next == rx_tail) break;
        rx_ring[rx_head] = data[i];
        rx_head = next;
    }

    irq_restore(primask);
}

void usb_serial_reset(void)
{
    uint32_t primask = irq_save();

    serial_configured = false;
    serial_opened = false;
    tx_busy = false;
    tx_head = 0;
    tx_tail = 0;
    rx_head = 0;
    rx_tail = 0;

    irq_restore(primask);
}

/* 主机把串口打开（DTR 置位）后才发数据，没打开时日志直接丢，不占总线 */
bool usb_serial_is_opened(void)
{
    return serial_configured && serial_opened;
}

uint32_t usb_serial_write(const uint8_t *data, uint32_t len)
{
    if (data == NULL || len == 0) return 0;
    return tx_ring_put(data, len);
}

void usb_serial_putc(uint8_t ch)
{
    tx_ring_put(&ch, 1);
}

uint32_t usb_serial_read(uint8_t *data, uint32_t len)
{
    uint32_t read = 0;
    uint32_t primask;

    if (data == NULL || len == 0) return 0;

    primask = irq_save();
    while (read < len && rx_tail != rx_head) {
        data[read] = rx_ring[rx_tail];
        rx_tail = (rx_tail + 1) % USB_SERIAL_RX_BUF_SIZE;
        read++;
    }
    irq_restore(primask);

    return read;
}

void usb_serial_poll(void)
{
    uint32_t len;

    if (!serial_configured || !serial_opened || tx_busy) return;

    len = tx_ring_get(tx_packet, sizeof(tx_packet));
    if (len == 0) return;

    tx_busy = true;
    if (usbd_ep_start_write(0, USB_SERIAL_IN_EP, tx_packet, len) != 0) {
        tx_busy = false;
    }
}

void usb_serial_ep_in_done(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid;
    (void)ep;
    (void)nbytes;
    tx_busy = false;
}

void usb_serial_ep_out(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)ep;
    rx_ring_put(rx_packet, nbytes);
    usbd_ep_start_read(busid, USB_SERIAL_OUT_EP, rx_packet, sizeof(rx_packet));
}

void usb_serial_notify(uint8_t busid, uint8_t event, void *arg)
{
    (void)arg;

    if (event == USBD_EVENT_CONFIGURED) {
        serial_configured = true;
        tx_busy = false;
        usbd_ep_start_read(busid, USB_SERIAL_OUT_EP, rx_packet, sizeof(rx_packet));
    }
}

int usb_serial_class_request(uint8_t busid, struct usb_setup_packet *setup, uint8_t **data, uint32_t *len)
{
    (void)busid;

    switch (setup->bRequest) {
        case CDC_SET_LINE_CODING:
            if (*len >= sizeof(line_coding)) {
                memcpy(line_coding, *data, sizeof(line_coding));
            }
            *len = 0;
            return 0;

        case CDC_GET_LINE_CODING:
            *data = line_coding;
            *len = sizeof(line_coding);
            return 0;

        case CDC_SET_CONTROL_LINE_STATE:
            /* bit0 = DTR：终端/上位机打开串口时置位，关闭时清零 */
            serial_opened = (setup->wValue & CDC_LINE_STATE_DTR) != 0;
            *len = 0;
            return 0;

        case CDC_SEND_BREAK:
            *len = 0;
            return 0;

        default:
            return -1;
    }
}
