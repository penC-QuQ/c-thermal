#ifndef __POWER_H__
#define __POWER_H__

#include "at32f435_437.h"

void Power_Init();
void Power_Peripheral_Enable();
void Power_Peripheral_Disable();
void Power_Showdown();
void Power_StartingUp();
int8_t Power_Get_Key_Last_State();
void Power_Handle(uint16_t time);

#endif 