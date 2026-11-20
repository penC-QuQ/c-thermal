#include "board_api.h"
#include "boot_flag.h"
#include "bootuf2_desc.h"
#include "at32f435_437.h"
#include "system_at32f435_437.h"
#include "usbd_core.h"
#include "usbd_msc.h"

#define BOARD_RAM_START 0x20000000u
#define BOARD_RAM_END   0x2007FFFFu

static volatile uint32_t board_tick_ms;
static bool usb_initialized;
static volatile bool usb_configured;
static bool reset_from_wdt;
static bool reset_from_power;

/* 只用 HICK：HICK48 同时作为 sclk(48MHz) 和 USB 时钟，不依赖 HEXT/PLL */
void board_init(void) {
    gpio_init_type gpio_init_struct;

    reset_from_wdt = (crm_flag_get(CRM_WDT_RESET_FLAG) == SET) ||
                     (crm_flag_get(CRM_WWDT_RESET_FLAG) == SET);
    reset_from_power = (crm_flag_get(CRM_POR_RESET_FLAG) == SET) ||
                       (crm_flag_get(CRM_NRST_RESET_FLAG) == SET) ||
                       (crm_flag_get(CRM_LOWPOWER_RESET_FLAG) == SET);

    nvic_priority_group_config(NVIC_PRIORITY_GROUP_4);

    crm_reset();
    crm_periph_clock_enable(CRM_PWC_PERIPH_CLOCK, TRUE);
    pwc_ldo_output_voltage_set(PWC_LDO_OUTPUT_1V3);
    flash_clock_divider_set(FLASH_CLOCK_DIV_2);
    crm_ahb_div_set(CRM_AHB_DIV_1);
    crm_apb2_div_set(CRM_APB2_DIV_1);
    crm_apb1_div_set(CRM_APB1_DIV_1);
    crm_usb_clock_source_select(CRM_USB_CLOCK_SOURCE_HICK);
    system_core_clock_update();

    SysTick_Config(system_core_clock / 1000u);

    crm_periph_clock_enable(CRM_GPIOA_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK, TRUE);

    gpio_default_para_init(&gpio_init_struct);
    gpio_init_struct.gpio_mode = GPIO_MODE_INPUT;
    gpio_init_struct.gpio_pull = GPIO_PULL_UP;
    gpio_init_struct.gpio_pins = GPIO_PINS_10 | GPIO_PINS_11 | GPIO_PINS_12;
    gpio_init(GPIOB, &gpio_init_struct);

    gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
    gpio_init_struct.gpio_pins = GPIO_PINS_0;
    gpio_init(GPIOA, &gpio_init_struct);

    /* PB13 低电平开外设电源，上电先保持高电平关断，等进入 UF2 再打开 */
    gpio_bits_set(GPIOB, GPIO_PINS_13);
    gpio_init_struct.gpio_mode = GPIO_MODE_OUTPUT;
    gpio_init_struct.gpio_out_type = GPIO_OUTPUT_OPEN_DRAIN;
    gpio_init_struct.gpio_pull = GPIO_PULL_UP;
    gpio_init_struct.gpio_pins = GPIO_PINS_13;
    gpio_init(GPIOB, &gpio_init_struct);

    board_wdt_feed();
}

void board_peripheral_power_enable(void) {
    gpio_bits_reset(GPIOB, GPIO_PINS_13);
}

void board_dfu_init(void) {
    static struct usbd_interface intf_msc;

    usbd_desc_register(0, &bootuf2_descriptor);
    usbd_add_interface(0, usbd_msc_init_intf(0, &intf_msc, BOOTUF2_OUT_EP, BOOTUF2_IN_EP));

    if (usbd_initialize(0, OTGFS1_BASE, usbd_event_handler) == 0) {
        usb_initialized = true;
    }
}

uint32_t board_millis(void) {
    return board_tick_ms;
}

void board_delay_ms(uint32_t ms) {
    uint32_t start = board_tick_ms;
    while ((board_tick_ms - start) < ms) {
    }
}

bool board_encoder_left_down(void) {
    return gpio_input_data_bit_read(GPIOB, GPIO_PINS_11) == RESET;
}

bool board_encoder_right_down(void) {
    return gpio_input_data_bit_read(GPIOB, GPIO_PINS_10) == RESET;
}

bool board_encoder_key_down(void) {
    return gpio_input_data_bit_read(GPIOB, GPIO_PINS_12) == RESET;
}

bool board_power_key_down(void) {
    return gpio_input_data_bit_read(GPIOA, GPIO_PINS_0) == SET;
}

bool board_usb_configured(void) {
    return usb_configured;
}

void board_usb_set_configured(bool configured) {
    usb_configured = configured;
}

void board_power_off(void) {
    pwc_wakeup_pin_enable(PWC_WAKEUP_PIN_1, TRUE);
    pwc_standby_mode_enter();
    while (1) {
    }
}

/* App 打开的 IWDG 可能跨系统复位继续运行，Bootloader 只喂狗、不启动 */
void board_wdt_feed(void) {
    wdt_counter_reload();
}

bool board_reset_from_wdt(void) {
    return reset_from_wdt;
}

bool board_reset_from_power(void) {
    return reset_from_power;
}

bool board_app_valid(void) {
    uint32_t app_sp = *(volatile uint32_t *)APP_START;
    uint32_t app_reset = *(volatile uint32_t *)(APP_START + 4);

    if ((app_sp < BOARD_RAM_START) || (app_sp > BOARD_RAM_END)) {
        return false;
    }
    if ((app_reset < APP_START) || (app_reset >= APP_END)) {
        return false;
    }
    return (app_reset & 0x01u) != 0;
}

static void __attribute__((noreturn)) board_jump(uint32_t sp, uint32_t reset) {
    __ASM volatile(
        "msr msp, %0\n"
        "movs r0, #0\n"
        "msr control, r0\n"
        "isb\n"
        "msr primask, r0\n"
        "bx %1\n" ::"r"(sp),
        "r"(reset)
        : "r0");
    __builtin_unreachable();
}

void board_app_jump(void) {
    uint32_t app_sp = *(volatile uint32_t *)APP_START;
    uint32_t app_reset = *(volatile uint32_t *)(APP_START + 4);

    if (usb_initialized) {
        usbd_deinitialize(0);
        usb_initialized = false;
    }

    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL = 0;

    __disable_irq();
    for (uint32_t i = 0; i < (sizeof(NVIC->ICER) / sizeof(NVIC->ICER[0])); i++) {
        NVIC->ICER[i] = 0xFFFFFFFFu;
        NVIC->ICPR[i] = 0xFFFFFFFFu;
    }

    SCB->VTOR = APP_START;
    board_jump(app_sp, app_reset);
}

void SysTick_Handler(void) {
    board_tick_ms++;
}
