#ifndef __SOFT_I2C_H_
#define __SOFT_I2C_H_

#include "at32f435_437.h"

#define I2C_SDA_PIN     GPIO_PINS_7
#define I2C_SCL_PIN     GPIO_PINS_6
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

#define I2C_Delay() for(uint32_t i = 4;i!=0;i--)
//#define I2C_SCL_OUTPUT(status) HAL_GPIO_WritePin(I2C_SCL_GPIO_PORT,I2C_SCL_PIN,(GPIO_PinState)status)
//#define I2C_SDA_OUTPUT(status) HAL_GPIO_WritePin(I2C_SDA_GPIO_PORT,I2C_SDA_PIN,(GPIO_PinState)status)
#define I2C_SCL_OUTPUT_HIGH()     gpio_bits_set(I2C_SCL_GPIO_PORT,I2C_SCL_PIN)
#define I2C_SCL_OUTPUT_LOW()      gpio_bits_reset(I2C_SCL_GPIO_PORT,I2C_SCL_PIN)
#define I2C_SDA_OUTPUT_HIGH()     gpio_bits_set(I2C_SDA_GPIO_PORT,I2C_SDA_PIN)
#define I2C_SDA_OUTPUT_LOW()      gpio_bits_reset(I2C_SDA_GPIO_PORT,I2C_SDA_PIN)
#define I2C_SDA_Read()            gpio_input_data_bit_read(I2C_SDA_GPIO_PORT,I2C_SDA_PIN)



void Soft_I2C_Init();
void Soft_I2C_Lock(void);
void Soft_I2C_Unlock(void);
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