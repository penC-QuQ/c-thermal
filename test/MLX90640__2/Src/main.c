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
#include "MLX90640_API.h"
#include "MLX90640_I2C_Driver.h"
#include "colour.h"

#include "BSP_GPIO.h"
#include "BSP_USART.h"

void SystemClock_Config(void);


uint8_t  img_8bit[768]={0};
uint8_t img_rgb_24bit[2304];

int main(void)
{
	HAL_Init();
	SystemClock_Config();
	MX_GPIO_Init();
	MX_USART1_UART_Init();
	MLX90640_I2CInit();

	printf("你好你好！！！\r\n");


	float emissivity = 0.95; 
	float tr; 
	static uint16_t eeMLX90640[832];  
	static uint16_t mlx90640Frame[834];  
	paramsMLX90640 mlx90640; 
	static float mlx90640To[768]; 
	int status; 

	status = MLX90640_DumpEE (0x66, eeMLX90640);   
	status = MLX90640_ExtractParameters(eeMLX90640, &mlx90640); 
	MLX90640_SetRefreshRate(0x66,0x04);
	while (1)
	{
	
		status = MLX90640_GetFrameData (0x66, mlx90640Frame);   
		tr = MLX90640_GetTa(mlx90640Frame, &mlx90640) - 8;

		MLX90640_CalculateTo(mlx90640Frame, &mlx90640, emissivity, tr, mlx90640To);
	
		//寻找最小值
		float min = mlx90640To[0];
		for(uint32_t i=1; i<768; i++){
			if(mlx90640To[i] < min){
				min = mlx90640To[i];
			}
		}

		//寻找最大值
		float max = mlx90640To[0];
		for(uint32_t i=1; i<768; i++){
			if(mlx90640To[i] > max){
				max = mlx90640To[i];
			}
		}

		/* uint16_t p=0;
		for(uint32_t i=0; i<24; i++){
			for(uint32_t j=0; j<32; j++){
				printf(",%0.2f",mlx90640To[p]);
				p++;
			}
			printf("\r\n");
		}
		printf("\r\n"); */


		

		float k = 255/(max-min);
		for(uint32_t i=0; i<768; i++){
			img_8bit[i] = (mlx90640To[i]-min)*k;
		}

		Map_Gradient_Ramp(img_8bit,img_rgb_24bit);


		printf("image:%d,%d,%d,%d,%d\n",0,2304,32,24,13);
		HAL_UART_Transmit(&huart1,(uint8_t*)img_rgb_24bit,2304,1000);
		printf("\n");
		printf("max=%0.2f,min=%0.2f,center=%0.2f\r\n",max,min,mlx90640To[383]);


	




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
