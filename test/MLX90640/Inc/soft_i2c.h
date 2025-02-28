#ifndef __SOFT_I2C_H_
#define __SOFT_I2C_H_

#include "main.h"

#define I2C_SDA_PIN     GPIO_PIN_7
#define I2C_SCL_PIN     GPIO_PIN_6
#define I2C_SDA_GPIO_PORT    GPIOB
#define I2C_SCL_GPIO_PORT    GPIOB

typedef enum {
	LOW = 0,
	HIGH
} I2C_Bus_Status_t;

typedef enum {
	ACK = 0,
	NACK
}  I2C_Responed_t;

typedef enum {
	I2C_RW_WRITE = 0,
	I2C_RW_READ
}  I2C_RW_t; 

#define I2C_Delay()     for(uint32_t i=10;i!=0;i--)
//#define I2C_SCL_OUTPUT(status) HAL_GPIO_WritePin(I2C_SCL_GPIO_PORT,I2C_SCL_PIN,(GPIO_PinState)status)
//#define I2C_SDA_OUTPUT(status) HAL_GPIO_WritePin(I2C_SDA_GPIO_PORT,I2C_SDA_PIN,(GPIO_PinState)status)
#define I2C_SCL_OUTPUT_HIGH()     I2C_SCL_GPIO_PORT->ODR |= I2C_SCL_PIN
#define I2C_SCL_OUTPUT_LOW()      I2C_SCL_GPIO_PORT->ODR &= ~I2C_SCL_PIN
#define I2C_SDA_OUTPUT_HIGH()     I2C_SDA_GPIO_PORT->ODR |= I2C_SDA_PIN
#define I2C_SDA_OUTPUT_LOW()      I2C_SDA_GPIO_PORT->ODR &= ~I2C_SDA_PIN
#define I2C_SDA_Read()            (I2C_SDA_GPIO_PORT->IDR & I2C_SDA_PIN)



void Soft_I2C_Init();
//void I2C_SCL_OUTPUT(I2C_Bus_Status_t status);
//void I2C_SDA_OUTPUT(I2C_Bus_Status_t status);
//GPIO_PinState I2C_SDA_Read();
//void I2C_Delay();
void I2C_Start();
void I2C_WriteByte(uint8_t byte);
void I2C_WriteAddress(uint8_t address,  I2C_RW_t rw);
uint8_t I2C_ReadByte();
void I2C_ACK();
void I2C_NACK();
I2C_Responed_t I2C_Wait_ACK();
void I2C_Stop();

#endif