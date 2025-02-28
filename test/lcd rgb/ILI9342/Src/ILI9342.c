#include "ILI9342.h"
#include "stm32f4xx_hal.h"

#define Delay()		//or(;0;)
void ILI9342_Write_Bus(char DC,char data);

/**
 * @brief 初始化
 * 
 */
void ILI9342_Init(){
	GPIO_InitTypeDef GPIO_InitStruct;
	/* 配置GPIO */
	GPIO_InitStruct.Mode	= GPIO_MODE_OUTPUT_PP;
	GPIO_InitStruct.Pull	= GPIO_NOPULL;

	GPIO_InitStruct.Pin		= SCL_PIN | SDA_PIN | CS_PIN;
	HAL_GPIO_Init(GPIOA,&GPIO_InitStruct);
	GPIO_InitStruct.Pin		= DCLK_PIN | VS_PIN | HS_PIN;
	HAL_GPIO_Init(GPIOA,&GPIO_InitStruct);
	GPIO_InitStruct.Pin		= D0_PIN | D1_PIN | D2_PIN | D3_PIN | D4_PIN | D5_PIN;
	HAL_GPIO_Init(GPIOA,&GPIO_InitStruct);
	CS_HIGH();

	ILI9342_Write_Bus(CMD,ILI9342_CMD_Software_Reset);
	HAL_Delay(120);
	ILI9342_Write_Bus(CMD,ILI9342_CMD_Memory_Access_Control);
	ILI9342_Write_Bus(DATA,0xc8);	//MY,MX,MV,ML,BGR,MH

	ILI9342_Write_Bus(CMD,ILI9342_CMD_Pixel_Format_Set);
	ILI9342_Write_Bus(DATA,0x66);	//18 bits / pixel

	ILI9342_Write_Bus(CMD,ILI9342_CMD_RGB_Interface_Signal_Control);
	ILI9342_Write_Bus(DATA,0x60);	//SYNC Mode

	ILI9342_Write_Bus(CMD,ILI9342_CMD_Sleep_Out);
	HAL_Delay(120);
	ILI9342_Write_Bus(CMD,ILI9342_CMD_Display_ON);

	ILI9342_Write_Bus(CMD,ILI9342_CMD_Interface_Control);
	ILI9342_Write_Bus(DATA,0x01);
	ILI9342_Write_Bus(DATA,0x00);
	ILI9342_Write_Bus(DATA,0x07);	//6-bit RGB interface
}


/**
 * @brief 写入
 * 
 */
void ILI9342_Write_Bus(char DC,char data){
	uint16_t bit_9 = 0;
	CS_LOW();
	SCL_LOW();

	if(DC == DATA)bit_9 = 0x100;
	bit_9 |= data;

	for(uint16_t i = 0x100;		i != 0;		i >>= 1){
		if((bit_9 & i) == 0){
			SDA_LOW();
		}else{
			SDA_HIGH();
		}
		SCL_HIGH();
		Delay();
		SCL_LOW();
		Delay();
	}

	CS_LOW();
}

/**
 * @brief 写入
 * 
 */
void ILI9342_Write_6bit_RGB_Bus(char data){
	DCLK_LOW();
	Set_D0_D5(data);

}


/**
 * @brief 设置刷新区域
 * 
 */
void ILI9342_SetAddrWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1){
	ILI9342_Write_Bus(CMD,ILI9342_CMD_Column_Address_Set);
	ILI9342_Write_Bus(DATA,x0>>8);
	ILI9342_Write_Bus(DATA,x0 & 0xFF);
	ILI9342_Write_Bus(DATA,x1>>8);
	ILI9342_Write_Bus(DATA,x1 & 0xFF);

	ILI9342_Write_Bus(CMD,ILI9342_CMD_Page_Address_Set);
	ILI9342_Write_Bus(DATA,y0>>8);
	ILI9342_Write_Bus(DATA,y0 & 0xFF);
	ILI9342_Write_Bus(DATA,y1>>8);
	ILI9342_Write_Bus(DATA,y1 & 0xFF);
}