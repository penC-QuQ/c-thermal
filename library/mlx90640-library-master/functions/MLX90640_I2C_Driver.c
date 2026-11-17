#include "MLX90640_I2C_Driver.h"
#include "soft_i2c.h"

void MLX90640_I2CInit(void){
	Soft_I2C_Init();
}

int MLX90640_I2CGeneralReset(void){
	Soft_I2C_Lock();
	I2C_Start();
	I2C_WriteAddress(0x00,I2C_RW_WRITE);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	I2C_WriteByte(0x06);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	I2C_Stop();
	Soft_I2C_Unlock();

	return 0;
}

int MLX90640_I2CRead(uint8_t slaveAddr,uint16_t startAddress, uint16_t nMemAddressRead, uint16_t *data){
	if(nMemAddressRead == 0 || data == 0) return 0;
	Soft_I2C_Lock();
	I2C_Start();
	I2C_WriteAddress(slaveAddr,I2C_RW_WRITE);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	I2C_WriteByte(startAddress>>8);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	I2C_WriteByte(startAddress);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }

	I2C_Start();
	I2C_WriteAddress(slaveAddr,I2C_RW_READ);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	for(uint16_t i = nMemAddressRead-1;	i!=0;	i--){
		*data = I2C_ReadByte()<<8;
		I2C_ACK();
		*data |= I2C_ReadByte();
		I2C_ACK();
		data++;
	}
	*data = I2C_ReadByte()<<8;
	I2C_ACK();
	*data |= I2C_ReadByte();
	I2C_NACK();
	I2C_Stop();
	Soft_I2C_Unlock();
	
	return 0;
}

int MLX90640_I2CWrite(uint8_t slaveAddr,uint16_t writeAddress, uint16_t data){
	Soft_I2C_Lock();
	I2C_Start();
	I2C_WriteAddress(slaveAddr,I2C_RW_WRITE);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	I2C_WriteByte(writeAddress>>8);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	I2C_WriteByte(writeAddress);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	I2C_WriteByte(data>>8);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	I2C_WriteByte(data);
	if(I2C_Wait_ACK() != ACK){ I2C_Stop(); Soft_I2C_Unlock(); return -1; }
	I2C_Stop();
	Soft_I2C_Unlock();

	return 0;
}