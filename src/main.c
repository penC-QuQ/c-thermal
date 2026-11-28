#include "main.h"
#include "settings_page.h"
#include "usb_protocol.h"
#include "task_sd.h"
#include "boot_flag.h"
#include "watchdog.h"


i2c_handle_type i2c = {.i2cx = I2C1};
i2c_status_type i2c_status;
uint8_t data;

lv_indev_t * indev;

TaskHandle_t task_thermal_handle;
TaskHandle_t task_sd_handle;

FATFS fs;
FRESULT fr;

lv_event_code_t LV_EVENT_POWER_KEY_CLICKED;



void vApplicationStackOverflowHook( TaskHandle_t xTask,  char * pcTaskName );

static void system_init();


int main(void)
{
    system_init();

    xTaskCreate(task_usb,"usb",512,(void*)0,2,NULL);
    // xTaskCreate(task_print_sys_status,"print_sys_status",100,(void*)0,3,NULL);
    xTaskCreate(task_lvgl,"lvgl",3584,(void*)0,3,NULL);
    xTaskCreate(task_thermal,"thermal",1500,(void*)0,3,  &task_thermal_handle);
    xTaskCreate(task_indev,"indev",512,(void*)0,3,NULL);
    xTaskCreate(task_battery_monitor,"battery_monitor",500,(void*)0,2,NULL);
    xTaskCreate(task_sd,"sd",640,(void*)0,2,&task_sd_handle);
    xTaskCreate(task_watchdog,"watchdog",256,(void*)0,2,NULL);

    watchdog_start();

    vTaskStartScheduler();
}



static void system_init() {
    system_clock_config();
    
    nvic_priority_group_config(NVIC_PRIORITY_GROUP_4);
    delay_init();
    Power_Init();
    if (boot_flag_should_stay_off()) {
        Power_Showdown();
        return;
    }
    if (!boot_flag_skip_power_on()) {
        Power_StartingUp(); //开机检测（长按开机键
    }
    Power_Peripheral_Enable(); //打开外围电路电源
    
    delay_ms(500);
    
    uart_print_init(115200);
    Soft_I2C_Init();
    Encoder_Init();
    rtc_init();
    settings_init();
    task_sd_premount();

    usbd_init();

    lv_init();
    lv_port_disp_init(); 
    lcd_backlight_set_brightness((uint16_t)settings_get_config(SETTINGS_CONFIG_U32_BRIGHTNESS));


    // 配置输入设备拨轮
    indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_ENCODER); 
    lv_indev_set_read_cb(indev, Encoder_lvgl_indev_cb); 
    LV_EVENT_POWER_KEY_CLICKED = (lv_event_code_t)lv_event_register_id();


    usb_protocol_init();

    printf("初始化完成\r\n");
}



//堆栈溢出挂钩函数
void vApplicationStackOverflowHook( TaskHandle_t xTask,  char * pcTaskName ){
    (void)xTask;
    (void)pcTaskName;
    boot_flag_mark_panic_task(0xF0u);
    boot_flag_panic();
}

void vApplicationTickHook(){
    lv_tick_inc(1);
}

void usb_dc_low_level_init(uint8_t busid)
{
    (void)busid;
    gpio_init_type gpio_init_struct;


    /* enable otgfs clock */
    crm_periph_clock_enable(CRM_OTGFS1_PERIPH_CLOCK, TRUE);

    /* select usb 48m clcok source */
    crm_usb_clock_source_select(CRM_USB_CLOCK_SOURCE_HICK);

    /* enable the acc calibration ready interrupt */
    crm_periph_clock_enable(CRM_ACC_PERIPH_CLOCK, TRUE);

    /* update the c1\c2\c3 value */
    acc_write_c1(7980);
    acc_write_c2(8000);
    acc_write_c3(8020);
    acc_sof_select(ACC_SOF_OTG1);
    acc_calibration_mode_enable(ACC_CAL_HICKTRIM, TRUE);

    gpio_default_para_init(&gpio_init_struct);

    crm_periph_clock_enable(CRM_GPIOA_PERIPH_CLOCK, TRUE);
    crm_periph_clock_enable(CRM_GPIOB_PERIPH_CLOCK, TRUE);

    gpio_init_struct.gpio_drive_strength = GPIO_DRIVE_STRENGTH_STRONGER;
    gpio_init_struct.gpio_out_type  = GPIO_OUTPUT_PUSH_PULL;
    gpio_init_struct.gpio_mode = GPIO_MODE_MUX;
    gpio_init_struct.gpio_pull = GPIO_PULL_NONE;

    gpio_init_struct.gpio_pins = GPIO_PINS_11 | GPIO_PINS_12;
    gpio_init(GPIOA,  &gpio_init_struct);

    /* enable otg clock */
    crm_periph_clock_enable(CRM_OTGFS1_PERIPH_CLOCK, TRUE);
    /* enable otg irq */
    nvic_irq_enable(OTGFS1_IRQn, 0, 0);
    usb_connect(OTG1_GLOBAL);
}

void usb_dc_low_level_deinit(uint8_t busid)
{
    (void)busid;
    nvic_irq_disable(OTGFS1_IRQn);
    crm_periph_clock_enable(CRM_OTGFS1_PERIPH_CLOCK, FALSE);
    usb_disconnect(OTG1_GLOBAL);
}

