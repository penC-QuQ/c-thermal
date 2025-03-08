/**
  **************************************************************************
  * @file     main.c
  * @brief    main program
  **************************************************************************
  *                       Copyright notice & Disclaimer
  *
  * The software Board Support Package (BSP) that is made available to
  * download from Artery official website is the copyrighted work of Artery.
  * Artery authorizes customers to use, copy, and distribute the BSP
  * software and its related documentation for the purpose of design and
  * development in conjunction with Artery microcontrollers. Use of the
  * software is governed by this copyright notice and the following disclaimer.
  *
  * THIS SOFTWARE IS PROVIDED ON "AS IS" BASIS WITHOUT WARRANTIES,
  * GUARANTEES OR REPRESENTATIONS OF ANY KIND. ARTERY EXPRESSLY DISCLAIMS,
  * TO THE FULLEST EXTENT PERMITTED BY LAW, ALL EXPRESS, IMPLIED OR
  * STATUTORY OR OTHER WARRANTIES, GUARANTEES OR REPRESENTATIONS,
  * INCLUDING BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY,
  * FITNESS FOR A PARTICULAR PURPOSE, OR NON-INFRINGEMENT.
  *
  **************************************************************************
  */

#include "at32f435_437_board.h"
#include "at32f435_437_clock.h"
#include "FreeRTOS.h"
#include "task.h"
#include "xmc_lcd.h"
#include "i2c_application.h"
#include "soft_i2c.h"


uint16_t point_color;
i2c_handle_type i2c = {.i2cx = I2C1};
i2c_status_type i2c_status;
uint8_t data;

void task1();


int main(void)
{
  system_clock_config();

  at32_board_init();
	uart_print_init(115200);
  //i2c_config(&i2c);
  Soft_I2C_Init();
  /* configures xmc&lcd */
  lcd_init();

  /* clear the lcd */
  point_color = WHITE;
  lcd_clear(point_color);


	printf("初始化成功\r\n");


/* xTaskCreate(task1,"task",200,(void*)0,2,NULL);

  vTaskStartScheduler(); */

  while(1)
  {
    /* display number on lcd */
    //i2c_status = i2c_memory_read(&i2c,I2C_MEM_ADDR_WIDIH_8,0x30,0x21,&data,1,0xFFFF);

    /* i2c_status = i2c_master_transmit(&i2c,0x60,(uint8_t[]){0x21},1,0xFFFFF);
    printf("%d,",i2c_status);
    i2c_status = i2c_master_receive(&i2c,0x60,&data,1,0xFFFFF);
    printf("%d,%x\r\n",i2c_status,data); */

    /* I2C_Start();
    I2C_WriteByte(0x60);
    I2C_Wait_ACK();
    I2C_WriteByte(0x21);
    I2C_Wait_ACK();

    I2C_Start();
    I2C_WriteByte(0x61);
    I2C_Wait_ACK();
    data = I2C_ReadByte();
    I2C_Stop();
    printf("%x\r\n",data); */


    //*(uint8_t*)(0x64000001) = 0x55;
    lcd_display_number();
    /* lcd_setblock(0,0,240,320);
    for(uint32_t i = 0; i < 76800; i++){
      lcd_wr_data(0x00);
      lcd_wr_data(0xF8); */
    }
  }
}

void task1(){
  while(1){
    printf("task1\r\n");
    vTaskDelay(500);
  }
}
