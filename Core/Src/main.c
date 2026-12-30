/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "adc.h"
#include "gpio.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_adc.h"
#include "stm32f1xx_hal_adc_ex.h"
#include "stm32f1xx_hal_def.h"
#include <stdint.h>

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
#define ADC_FILTER_SIZE   4U
typedef struct {
  uint32_t buffer[ADC_FILTER_SIZE]; /* 历史采样 */
  uint32_t sum;       /* 历史累加值 */
  uint32_t index;     /* 下一次写入位置 */
  uint32_t count;     /* 有效数据数量 */
} ADC_Filter_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define ADC_SAMPLE_COUNT  16U
#define ADC_SAMPLE_INTERVAL_MS    500U
#define AUX_TASK_INTERVAL_MS      20U

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

volatile uint32_t adc_raw = 0u;
volatile uint32_t adc_count = 0u;
volatile uint32_t adc_error_count = 0u;
volatile uint32_t adc_avg = 0U;
volatile uint32_t adc_avg_count = 0U;
volatile uint32_t adc_samples[ADC_SAMPLE_COUNT];
volatile uint8_t adc_valid = 0U;

static volatile uint32_t AdcStartCount = 0U;
static volatile uint32_t AuxTaskCount  = 0U;
static volatile uint32_t AdcRaw = 0U;
static volatile uint32_t AdcInterruptCount = 0U;
static volatile uint32_t AdcProcessCount = 0U;
static volatile uint32_t AdcErrorCount = 0U;
static volatile uint8_t AdcDataReady = 0U;
static ADC_Filter_t adc_filter = {0};
volatile uint32_t adc_filtered = 0U;

static const uint32_t test_data[] =
{
    0U, 0U, 0U, 0U,
    4000U, 4000U, 4000U, 4000U
};
volatile uint32_t test_index = 0U;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
static HAL_StatusTypeDef ADC_ReadOnce(uint32_t* value)
{
  HAL_StatusTypeDef status;
  HAL_StatusTypeDef stop_status;
  uint32_t raw = 0U;
  /* 启动ADC */
  status = HAL_ADC_Start(&hadc1);
  if (status != HAL_OK) {
    return status;
  }
  /* 等待转换完成 */
  status = HAL_ADC_PollForConversion(&hadc1, 10U);
  if (status == HAL_OK) {
    raw = HAL_ADC_GetValue(&hadc1);
  }
  /* 无论转换是否成功，都尝试停止已启动的ADC */
  stop_status = HAL_ADC_Stop(&hadc1);
  if (status != HAL_OK) {
    return status;
  }
  if (stop_status != HAL_OK) {
    return stop_status;
  }
  *value = raw;
  return HAL_OK;
}

/**
 * @brief  更新滑动平均滤波器
 * @param  filter 滤波器结构体指针，必须有效
 * @param  input  新采样数据
 * @return 滤波后的平均值
 */
static uint32_t ADC_FilterUpdate(ADC_Filter_t* filter, uint32_t input)
{
  /* 从累加值中减去即将被覆盖的旧数据 */
  filter->sum -= filter->buffer[filter->index];
  /* 将新数据写入当前数组位置 */
  filter->buffer[filter->index] = input;
  /* 将新数据加入累加值 */
  filter->sum += input;
  /* 更新数组索引 */
  ++filter->index;
  /* 判断索引是否需要回绕 */
  if (filter->index >= ADC_FILTER_SIZE) {
    filter->index = 0U;
  }
  /* 更新有效数据数量，不能超过窗口大小 */
  if (filter->count < ADC_FILTER_SIZE) {
    ++filter->count;
  }
  /* 返回当前有效数据的平均值 */
  return (filter->sum / filter->count);
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */
   uint32_t current_tick = 0U;
   uint32_t adc_last_tick = 0U;
   uint32_t aux_last_tick = 0U;
   uint8_t adc_busy = 0U;
  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_ADC1_Init();
  /* USER CODE BEGIN 2 */
  /* ADC上电校准 */
  if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK) {
      ++AdcErrorCount;
      Error_Handler();
  } 
  /* 初始化任务时间 */
  current_tick = HAL_GetTick();
  adc_last_tick = current_tick;
  aux_last_tick = current_tick;
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    /* USER CODE BEGIN 3 */
    
    /* 获取当前系统时间 */
    current_tick = HAL_GetTick();
    
    /* 处理ADC转换完成事件 */
    if (AdcDataReady != 0U) {
        /* 清除数据就绪标志 */
        AdcDataReady = 0U;
    
        /* 更新采样处理次数 */
        ++AdcProcessCount;
    
        /* 滑动平均滤波 */
        adc_filtered = ADC_FilterUpdate(&adc_filter, AdcRaw);
    
        /* 停止ADC中断转换 */
        if (HAL_ADC_Stop_IT(&hadc1) != HAL_OK) {
            ++AdcErrorCount;
            Error_Handler();
        }
    
        /* 恢复ADC空闲状态 */
        adc_busy = 0U;
    }
    
    /* ADC周期采样任务 */
    if ((current_tick - adc_last_tick) >= ADC_SAMPLE_INTERVAL_MS) {
        adc_last_tick = current_tick;
    
        if (adc_busy == 0U) {
            /* 设置ADC忙碌状态 */
            adc_busy = 1U;
    
            /* 启动ADC中断转换 */
            if (HAL_ADC_Start_IT(&hadc1) == HAL_OK) {
                ++AdcStartCount;
            } else {
                /* 启动失败，恢复空闲状态 */
                ++AdcErrorCount;
                adc_busy = 0U;
            }
        }
    }
    
    /* 独立执行辅助周期任务 */
    if ((current_tick - aux_last_tick) >= AUX_TASK_INTERVAL_MS) {
        aux_last_tick = current_tick;
    
        ++AuxTaskCount;
    }
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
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

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
/**
 * @brief ADC规则通道转换完成回调函数
 * @param[in] hadc ADC句柄
 * @return 无
 */
 void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc)
 {
  if (hadc->Instance == ADC1) {
    /* 读取ADC转换结果 */
    AdcRaw = HAL_ADC_GetValue(hadc);
    /* 转换完成次数自增 */
    AdcInterruptCount++;
    /* 设置数据就绪标志 */
    AdcDataReady = 1U;
  }
 }
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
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
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
