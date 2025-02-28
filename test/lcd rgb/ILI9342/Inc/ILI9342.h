#ifndef __ILI9342_H_
#define __ILI9342_H_

#include "stm32f4xx_hal.h"

#define SDA_PIN		GPIO_PIN_0
#define SCL_PIN		GPIO_PIN_1
#define CS_PIN		GPIO_PIN_2


#define VS_PIN		GPIO_PIN_4
#define HS_PIN		GPIO_PIN_5
#define DCLK_PIN	GPIO_PIN_6

#define D0_PIN 		GPIO_PIN_8
#define D1_PIN 		GPIO_PIN_9
#define D2_PIN 		GPIO_PIN_10
#define D3_PIN 		GPIO_PIN_11
#define D4_PIN 		GPIO_PIN_12
#define D5_PIN 		GPIO_PIN_13


#define DCLK_HIGH()		GPIOA->ODR |= DCLK_PIN;for(uint32_t i = 60000; i!=0; i--)
#define DCLK_LOW()		GPIOA->ODR &= ~DCLK_PIN
#define VS_HIGH()		GPIOA->ODR |= VS_PIN
#define VS_LOW()		GPIOA->ODR &= ~VS_PIN
#define HS_HIGH()		GPIOA->ODR |= HS_PIN
#define HS_LOW()		GPIOA->ODR &= ~HS_PIN

#define D0_HIGH()		GPIOA->ODR |= D0_PIN
#define D0_LOW()		GPIOA->ODR &= ~D0_PIN
#define D1_HIGH()		GPIOA->ODR |= D1_PIN
#define D1_LOW()		GPIOA->ODR &= ~D1_PIN
#define D2_HIGH()		GPIOA->ODR |= D2_PIN
#define D2_LOW()		GPIOA->ODR &= ~D2_PIN
#define D3_HIGH()		GPIOA->ODR |= D3_PIN
#define D3_LOW()		GPIOA->ODR &= ~D3_PIN
#define D4_HIGH()		GPIOA->ODR |= D4_PIN
#define D4_LOW()		GPIOA->ODR &= ~D4_PIN
#define D5_HIGH()		GPIOA->ODR |= D5_PIN
#define D5_LOW()		GPIOA->ODR &= ~D5_PIN

#define Set_D0_D5(data)		GPIOA->ODR &= ~0x3F00;GPIOA->ODR |= ((data<<8)&0x3F00)
#define DCLKS(num)			for(uint32_t i = num; i!=0; i--){DCLK_LOW();DCLK_HIGH();}


#define SDA_HIGH()		GPIOA->ODR |= SDA_PIN
#define SDA_LOW()		GPIOA->ODR &= ~SDA_PIN
#define SCL_HIGH()		GPIOA->ODR |= SCL_PIN
#define SCL_LOW()		GPIOA->ODR &= ~SCL_PIN
#define CS_HIGH()		GPIOA->ODR |= CS_PIN
#define CS_LOW()		GPIOA->ODR &= ~CS_PIN


#define DATA	1
#define CMD		0

#define ILI9342_CMD_Column_Address_Set				0x2A
#define ILI9342_CMD_Page_Address_Set				0x2B
#define ILI9342_CMD_Memory_Write					0x2C

#define ILI9342_CMD_Software_Reset					0x01
#define ILI9342_CMD_Display_ON						0x29
#define ILI9342_CMD_Memory_Access_Control			0x36
#define ILI9342_CMD_Pixel_Format_Set				0x3A
#define ILI9342_CMD_Power_Control_1					0xC0
#define ILI9342_CMD_Power_Control_2					0xC1
#define ILI9342_CMD_Sleep_Out						0x11
#define ILI9342_CMD_RGB_Interface_Signal_Control	0xB0
#define ILI9342_CMD_Interface_Control				0xF6

void ILI9342_Init();
void ILI9342_Write_Bus(char DC,char data);
void ILI9342_SetAddrWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1);

#endif