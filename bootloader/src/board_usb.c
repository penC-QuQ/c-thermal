#include "board_api.h"
#include "at32f435_437.h"
#include "usbd_core.h"

void usb_dc_low_level_init(uint8_t busid) {
    gpio_init_type gpio_init_struct;

    (void)busid;

    crm_periph_clock_enable(CRM_OTGFS1_PERIPH_CLOCK, TRUE);
    crm_usb_clock_source_select(CRM_USB_CLOCK_SOURCE_HICK);
    crm_periph_clock_enable(CRM_ACC_PERIPH_CLOCK, TRUE);

    acc_write_c1(7980);
    acc_write_c2(8000);
    acc_write_c3(8020);
    acc_sof_select(ACC_SOF_OTG1);
    acc_calibration_mode_enable(ACC_CAL_HICKTRIM, TRUE);

    gpio_default_para_init(&gpio_init_struct);
    crm_periph_clock_enable(CRM_GPIOA_PERIPH_CLOCK, TRUE);

    gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
    gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
    gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
    gpio_init_struct.gpio_pins = GPIO_PINS_11 | GPIO_PINS_12;
    gpio_init(GPIOA, &gpio_init_struct);

    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE11, GPIO_MUX_10);
    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE12, GPIO_MUX_10);

    nvic_irq_enable(OTGFS1_IRQn, 0, 0);
    usb_connect(OTG1_GLOBAL);
}

void usb_dc_low_level_deinit(uint8_t busid) {
    (void)busid;
    nvic_irq_disable(OTGFS1_IRQn);
    usb_disconnect(OTG1_GLOBAL);
    crm_periph_clock_enable(CRM_OTGFS1_PERIPH_CLOCK, FALSE);
}

void OTGFS1_IRQHandler(void) {
    USBD_IRQHandler(0);
}
