/**
 * @file main.c
 * @author your name (you@domain.com)
 * @brief 
 * @version 0.1
 * @date 2025-02-11
 * 
 * @copyright Copyright (c) 2025
 * 
 */






#include "main.h"
#include "usart.h"
#include "gpio.h"
#include "ILI9342.h"

#include "BSP_GPIO.h"
#include "BSP_USART.h"

void SystemClock_Config(void);

int main(void)
{

	HAL_Init();

	SystemClock_Config();

	MX_GPIO_Init();
	MX_USART1_UART_Init();
	ILI9342_Init();


	printf("Hello world!\r\n");
	HAL_UART_Receive_IT(&huart1, &rx1_buf, 1);

	while (1)
	{
		//HAL_GPIO_TogglePin(RED_GPIO_Port,RED_Pin);
		/* ILI9342_SetAddrWindow(0,0,320-1,240-1);
		ILI9342_Write_Bus(CMD,ILI9342_CMD_Memory_Write);
		for(uint32_t i =76800; i!=0; i--){
			ILI9342_Write_Bus(DATA,0x3f<<2);
			ILI9342_Write_Bus(DATA,0);
			ILI9342_Write_Bus(DATA,0);
		}

		ILI9342_SetAddrWindow(0,0,320-1,240-1);
		ILI9342_Write_Bus(CMD,ILI9342_CMD_Memory_Write);
		for(uint32_t i =76800; i!=0; i--){
			ILI9342_Write_Bus(DATA,0);
			ILI9342_Write_Bus(DATA,0x3f<<2);
			ILI9342_Write_Bus(DATA,0);
		}

		ILI9342_SetAddrWindow(0,0,320-1,240-1);
		ILI9342_Write_Bus(CMD,ILI9342_CMD_Memory_Write);
		for(uint32_t i =76800; i!=0; i--){
			ILI9342_Write_Bus(DATA,0);
			ILI9342_Write_Bus(DATA,0);
			ILI9342_Write_Bus(DATA,0x3f<<2);
		}

		ILI9342_SetAddrWindow(0,0,320-1,240-1);
		ILI9342_Write_Bus(CMD,ILI9342_CMD_Memory_Write);
		for(uint32_t i =76800; i!=0; i--){
			ILI9342_Write_Bus(DATA,0x3f<<2);
			ILI9342_Write_Bus(DATA,0x3f<<2);
			ILI9342_Write_Bus(DATA,0x3f<<2);
		} */
		DCLK_LOW();
		VS_LOW();
		DCLKS(560);
		VS_HIGH();
		DCLKS(560);
		for(uint32_t i = 240; i!=0; i--){
			DCLK_LOW();
			HS_LOW();
			DCLKS(10);
			DCLK_LOW();
			HS_HIGH();
			DCLKS(20);
			for(uint32_t i = 320; i!=0; i--){
				DCLK_LOW();
				Set_D0_D5(0x3F);
				DCLK_HIGH();
				DCLK_LOW();
				Set_D0_D5(0x00);
				DCLK_HIGH();
				DCLK_LOW();
				Set_D0_D5(0x00);
				DCLK_HIGH();
			}
			DCLKS(10);
		}
		DCLKS(1120);
	}
}

void SystemClock_Config(void)
{
	RCC_OscInitTypeDef RCC_OscInitStruct = {0};
	RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};


	__HAL_RCC_PWR_CLK_ENABLE();
	__HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);


	RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
	RCC_OscInitStruct.HSEState = RCC_HSE_ON;
	RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
	RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
	RCC_OscInitStruct.PLL.PLLM = 12;
	RCC_OscInitStruct.PLL.PLLN = 96;
	RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
	RCC_OscInitStruct.PLL.PLLQ = 4;
	if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
	{
		Error_Handler();
	}

	/** Initializes the CPU, AHB and APB buses clocks
	*/
	RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
															|RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
	RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
	RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
	RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
	RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

	if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
	{
		Error_Handler();
	}
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
	* @brief  This function is executed in case of error occurrence.
	* @retval None
	*/
void Error_Handler(void)
{
	/* USER CODE BEGIN Error_Handler_Debug */
	/* User can add his own implementation to report the HAL error return state */

	/* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
/**
	* @brief  Reports the name of the source file and the source line number
	*         where the assert_param error has occurred.
	* @param  file: pointer to the source file name
	* @param  line: assert_param error line source number
	* @retval None
	*/
void assert_failed(uint8_t *file, uint32_t line)
{
	/* USER CODE BEGIN 6 */
	/* User can add his own implementation to report the file name and line number,
		 tex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
	/* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
