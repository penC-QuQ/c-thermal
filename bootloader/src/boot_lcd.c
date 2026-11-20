#include "boot_lcd.h"
#include "board_api.h"
#include "at32f435_437.h"

#define XMC_LCD_COMMAND 0x64000000u
#define XMC_LCD_DATA    0x64000001u

#define LCD_BACKLIGHT_FREQ 32000u

static uint16_t backlight_period;

static void lcd_wr_command(uint8_t command) {
    *(__IO uint8_t *)XMC_LCD_COMMAND = command;
}

static void lcd_wr_data(uint8_t data) {
    *(__IO uint8_t *)XMC_LCD_DATA = data;
}

static void lcd_setblock(uint16_t xstart, uint16_t ystart, uint16_t xend, uint16_t yend) {
    lcd_wr_command(0x2a);
    lcd_wr_data(xstart >> 8);
    lcd_wr_data(xstart);
    lcd_wr_data(xend >> 8);
    lcd_wr_data(xend);

    lcd_wr_command(0x2b);
    lcd_wr_data(ystart >> 8);
    lcd_wr_data(ystart);
    lcd_wr_data(yend >> 8);
    lcd_wr_data(yend);

    lcd_wr_command(0x2c);
}

static void lcd_write_color(uint32_t count, uint16_t color) {
    volatile uint8_t *data = (volatile uint8_t *)XMC_LCD_DATA;
    uint8_t high = (uint8_t)(color >> 8);
    uint8_t low = (uint8_t)color;

    while (count-- != 0) {
        *data = high;
        *data = low;
    }
}

static void backlight_init(void) {
    gpio_init_type gpio_init_struct;
    crm_clocks_freq_type clocks = {0};
    tmr_output_config_type output_struct;

    crm_periph_clock_enable(CRM_GPIOA_PERIPH_CLOCK, TRUE);

    gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
    gpio_init_struct.gpio_out_type = GPIO_OUTPUT_OPEN_DRAIN;
    gpio_init_struct.gpio_pull = GPIO_PULL_UP;
    gpio_init_struct.gpio_pins = GPIO_PINS_1;
    gpio_init(GPIOA, &gpio_init_struct);
    gpio_bits_reset(GPIOA, GPIO_PINS_1);

    crm_periph_clock_enable(CRM_TMR5_PERIPH_CLOCK, TRUE);
    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE1, GPIO_MUX_2);

    crm_clocks_freq_get(&clocks);
    backlight_period = (uint16_t)(((clocks.apb2_freq * 2u) / LCD_BACKLIGHT_FREQ) - 1u);

    tmr_base_init(TMR5, backlight_period, 0);
    tmr_cnt_dir_set(TMR5, TMR_COUNT_UP);

    tmr_output_default_para_init(&output_struct);
    output_struct.oc_mode = TMR_OUTPUT_CONTROL_PWM_MODE_B;
    output_struct.oc_output_state = TRUE;
    output_struct.oc_polarity = TMR_OUTPUT_ACTIVE_LOW;
    output_struct.oc_idle_state = TRUE;
    output_struct.occ_output_state = TRUE;
    output_struct.occ_polarity = TMR_OUTPUT_ACTIVE_HIGH;
    output_struct.occ_idle_state = FALSE;
    tmr_output_channel_config(TMR5, TMR_SELECT_CHANNEL_2, &output_struct);
    tmr_channel_value_set(TMR5, TMR_SELECT_CHANNEL_2, backlight_period);

    tmr_output_enable(TMR5, TRUE);
    tmr_counter_enable(TMR5, TRUE);
}

static void xmc_init(void) {
    gpio_init_type gpio_init_struct = {0};
    xmc_norsram_init_type xmc_norsram_init_struct;
    xmc_norsram_timing_init_type rw_timing_struct;
    xmc_norsram_timing_init_type w_timing_struct;

    crm_periph_clock_enable(CRM_GPIOA_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOC_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOD_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOE_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOF_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_XMC_PERIPH_CLOCK, TRUE);

    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE15, GPIO_MUX_12);
    gpio_pin_mux_config(GPIOC, GPIO_PINS_SOURCE3, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOC, GPIO_PINS_SOURCE5, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOC, GPIO_PINS_SOURCE2, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOB, GPIO_PINS_SOURCE14, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOC, GPIO_PINS_SOURCE6, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOC, GPIO_PINS_SOURCE11, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOC, GPIO_PINS_SOURCE12, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE2, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE3, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE4, GPIO_MUX_14);
    gpio_pin_mux_config(GPIOA, GPIO_PINS_SOURCE5, GPIO_MUX_14);

    gpio_init_struct.gpio_pins = GPIO_PINS_2 | GPIO_PINS_3 | GPIO_PINS_4 | GPIO_PINS_5 | GPIO_PINS_15;
    gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
    gpio_init_struct.gpio_out_type = GPIO_OUTPUT_PUSH_PULL;
    gpio_init_struct.gpio_pull = GPIO_PULL_NONE;
    gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_init(GPIOA, &gpio_init_struct);

    gpio_init_struct.gpio_pins = GPIO_PINS_14;
    gpio_init(GPIOB, &gpio_init_struct);

    gpio_init_struct.gpio_pins = GPIO_PINS_2 | GPIO_PINS_3 | GPIO_PINS_5 | GPIO_PINS_6 | GPIO_PINS_11 | GPIO_PINS_12;
    gpio_init(GPIOC, &gpio_init_struct);

    gpio_init_struct.gpio_pins = GPIO_PINS_7;
    gpio_init_struct.gpio_mode = GPIO_MODE_OUTPUT;
    gpio_init(GPIOA, &gpio_init_struct);

    xmc_norsram_default_para_init(&xmc_norsram_init_struct);
    xmc_norsram_init_struct.subbank = XMC_BANK1_NOR_SRAM2;
    xmc_norsram_init_struct.data_addr_multiplex = XMC_DATA_ADDR_MUX_DISABLE;
    xmc_norsram_init_struct.device = XMC_DEVICE_SRAM;
    xmc_norsram_init_struct.bus_type = XMC_BUSTYPE_8_BITS;
    xmc_norsram_init_struct.burst_mode_enable = XMC_BURST_MODE_DISABLE;
    xmc_norsram_init_struct.asynwait_enable = XMC_ASYN_WAIT_DISABLE;
    xmc_norsram_init_struct.wait_signal_lv = XMC_WAIT_SIGNAL_LEVEL_LOW;
    xmc_norsram_init_struct.wrapped_mode_enable = XMC_WRAPPED_MODE_DISABLE;
    xmc_norsram_init_struct.wait_signal_config = XMC_WAIT_SIGNAL_SYN_BEFORE;
    xmc_norsram_init_struct.write_enable = XMC_WRITE_OPERATION_ENABLE;
    xmc_norsram_init_struct.wait_signal_enable = XMC_WAIT_SIGNAL_DISABLE;
    xmc_norsram_init_struct.write_timing_enable = XMC_WRITE_TIMING_ENABLE;
    xmc_norsram_init_struct.write_burst_syn = XMC_WRITE_BURST_SYN_DISABLE;
    xmc_nor_sram_init(&xmc_norsram_init_struct);

    xmc_norsram_timing_default_para_init(&rw_timing_struct, &w_timing_struct);
    rw_timing_struct.subbank = XMC_BANK1_NOR_SRAM2;
    rw_timing_struct.write_timing_enable = XMC_WRITE_TIMING_ENABLE;
    rw_timing_struct.addr_setup_time = 0xf;
    rw_timing_struct.addr_hold_time = 0x0;
    rw_timing_struct.data_setup_time = 0xf;
    rw_timing_struct.bus_latency_time = 0x0;
    rw_timing_struct.clk_psc = 0x0;
    rw_timing_struct.data_latency_time = 0x0;
    rw_timing_struct.mode = XMC_ACCESS_MODE_A;

    w_timing_struct.subbank = XMC_BANK1_NOR_SRAM2;
    w_timing_struct.write_timing_enable = XMC_WRITE_TIMING_ENABLE;
    w_timing_struct.addr_setup_time = 0x2;
    w_timing_struct.addr_hold_time = 0x0;
    w_timing_struct.data_setup_time = 0x2;
    w_timing_struct.bus_latency_time = 0x0;
    w_timing_struct.clk_psc = 0x0;
    w_timing_struct.data_latency_time = 0x0;
    w_timing_struct.mode = XMC_ACCESS_MODE_A;
    xmc_nor_sram_timing_config(&rw_timing_struct, &w_timing_struct);

    xmc_ext_timing_config(XMC_BANK1_NOR_SRAM2, 0x08, 0x08);
    xmc_nor_sram_enable(XMC_BANK1_NOR_SRAM2, TRUE);
}

static void panel_init(void) {
    static const uint8_t gamma_positive[14] = {
        0xf0, 0x00, 0x0a, 0x10, 0x12, 0x1b, 0x39,
        0x44, 0x47, 0x28, 0x12, 0x10, 0x16, 0x1b
    };
    static const uint8_t gamma_negative[14] = {
        0xf0, 0x00, 0x0a, 0x10, 0x11, 0x1a, 0x3b,
        0x34, 0x4e, 0x3a, 0x17, 0x16, 0x21, 0x22
    };

    lcd_wr_command(0x36);
    lcd_wr_data(0x60);
    lcd_wr_command(0x3a);
    lcd_wr_data(0x55);
    lcd_wr_command(0x21);

    lcd_wr_command(0x2a);
    lcd_wr_data(0x00);
    lcd_wr_data(0x00);
    lcd_wr_data(0x01);
    lcd_wr_data(0x3f);
    lcd_wr_command(0x2b);
    lcd_wr_data(0x00);
    lcd_wr_data(0x00);
    lcd_wr_data(0x00);
    lcd_wr_data(0xef);

    lcd_wr_command(0xb2);
    lcd_wr_data(0x0c);
    lcd_wr_data(0x0c);
    lcd_wr_data(0x00);
    lcd_wr_data(0x33);
    lcd_wr_data(0x33);
    lcd_wr_command(0xb7);
    lcd_wr_data(0x35);
    lcd_wr_command(0xbb);
    lcd_wr_data(0x30);
    lcd_wr_command(0xc3);
    lcd_wr_data(0x1c);
    lcd_wr_command(0xc4);
    lcd_wr_data(0x18);
    lcd_wr_command(0xc6);
    lcd_wr_data(0x0f);
    lcd_wr_command(0xd0);
    lcd_wr_data(0xa4);
    lcd_wr_data(0xa2);

    lcd_wr_command(0xe0);
    for (uint32_t i = 0; i < sizeof(gamma_positive); i++) {
        lcd_wr_data(gamma_positive[i]);
    }
    lcd_wr_command(0xe1);
    for (uint32_t i = 0; i < sizeof(gamma_negative); i++) {
        lcd_wr_data(gamma_negative[i]);
    }

    lcd_wr_command(0x3a);
    lcd_wr_data(0x55);
    lcd_wr_command(0x11);
    board_delay_ms(120);
    lcd_wr_command(0x29);
}

void boot_lcd_init(void) {
    backlight_init();
    xmc_init();
    board_delay_ms(50);

    gpio_bits_set(GPIOA, GPIO_PINS_7);
    board_delay_ms(1);
    gpio_bits_reset(GPIOA, GPIO_PINS_7);
    board_delay_ms(10);
    gpio_bits_set(GPIOA, GPIO_PINS_7);
    board_delay_ms(120);

    panel_init();
}

void boot_lcd_set_backlight(uint16_t brightness) {
    uint16_t pulse_value;

    if (brightness > 1000u) {
        brightness = 1000u;
    }
    pulse_value = (uint16_t)(((1000u - brightness) * backlight_period) / 1000u);
    tmr_channel_value_set(TMR5, TMR_SELECT_CHANNEL_2, pulse_value);
}

void boot_lcd_fill_rect(int x, int y, int w, int h, uint16_t color) {
    if ((w <= 0) || (h <= 0)) {
        return;
    }
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if ((x >= BOOT_LCD_WIDTH) || (y >= BOOT_LCD_HEIGHT) || (w <= 0) || (h <= 0)) {
        return;
    }
    if ((x + w) > BOOT_LCD_WIDTH) {
        w = BOOT_LCD_WIDTH - x;
    }
    if ((y + h) > BOOT_LCD_HEIGHT) {
        h = BOOT_LCD_HEIGHT - y;
    }

    lcd_setblock((uint16_t)x, (uint16_t)y, (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));
    lcd_write_color((uint32_t)w * (uint32_t)h, color);
}

void boot_lcd_fill_screen(uint16_t color) {
    boot_lcd_fill_rect(0, 0, BOOT_LCD_WIDTH, BOOT_LCD_HEIGHT, color);
}

void boot_lcd_write_line(int x, int y, const uint16_t *buf, int w) {
    if ((buf == NULL) || (w <= 0) || (y < 0) || (y >= BOOT_LCD_HEIGHT)) {
        return;
    }
    if (x < 0) {
        buf -= x;
        w += x;
        x = 0;
    }
    if (x >= BOOT_LCD_WIDTH) {
        return;
    }
    if ((x + w) > BOOT_LCD_WIDTH) {
        w = BOOT_LCD_WIDTH - x;
    }
    if (w <= 0) {
        return;
    }

    lcd_setblock((uint16_t)x, (uint16_t)y, (uint16_t)(x + w - 1), (uint16_t)y);
    for (int i = 0; i < w; i++) {
        uint16_t color = buf[i];
        *(__IO uint8_t *)XMC_LCD_DATA = (uint8_t)(color >> 8);
        *(__IO uint8_t *)XMC_LCD_DATA = (uint8_t)color;
    }
}
