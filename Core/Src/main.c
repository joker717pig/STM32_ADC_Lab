/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : ADC1 interrupt sampling, moving average and timeout recovery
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
/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "stm32f1xx_hal_adc_ex.h"
#include <stdint.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
#define ADC_FILTER_SIZE    4U

typedef struct {
    uint32_t buffer[ADC_FILTER_SIZE];  /* 只保存已收到通知的样本 */
    uint32_t sum;
    uint32_t index;                    /* 下一次写入位置 */
    uint32_t count;                    /* 窗口未填满时的实际样本数 */
} AdcFilter_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define ADC_SAMPLE_INTERVAL_MS     100U
#define AUX_TASK_INTERVAL_MS       20U
#define ADC_TIMEOUT_MS             5U

/* 0U 正常运行，1U 仅丢弃第 5 次回调的就绪通知。修改后重新编译。 */
#ifndef ADC_FAULT_INJECT_ENABLE
#define ADC_FAULT_INJECT_ENABLE    0U
#endif
#define ADC_FAULT_INJECT_INDEX     5U
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* 主循环独占滤波器和调度时间。 */
static AdcFilter_t AdcFilter = {0};
static uint32_t AdcLastTick = 0U;
static uint32_t AdcStartTick = 0U;
static uint32_t AuxLastTick = 0U;

/* 原始值由中断更新，滤波值只在主循环接收有效样本后更新。 */
static volatile uint32_t AdcFiltered = 0U;
static volatile uint8_t AdcBusy = 0U;
static volatile uint32_t AdcRaw = 0U;
static volatile uint32_t AdcStartCount = 0U;
static volatile uint32_t AdcInterruptCount = 0U;
static volatile uint32_t AdcProcessCount = 0U;
static volatile uint32_t AuxTaskCount = 0U;

/* ADC异常统计 */
static volatile uint32_t AdcErrorCount = 0U;
static volatile uint32_t AdcTimeoutCount = 0U;
static volatile uint32_t AdcStartErrorCount = 0U;
static volatile uint32_t AdcStopErrorCount = 0U;
static volatile uint32_t AdcRecoveryCount = 0U;

/* ADC运行状态 */
static volatile uint8_t AdcDataReady = 0U;
static volatile uint8_t AdcFault = 0U;

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/**
 * @brief 将一个有效样本加入四点滑动窗口
 * @param[in] input ADC 原始值
 * @return 当前窗口的整数平均值
 */
static uint32_t adc_filter_update(uint32_t input)
{
    AdcFilter.sum -= AdcFilter.buffer[AdcFilter.index];
    AdcFilter.buffer[AdcFilter.index] = input;
    AdcFilter.sum += input;

    ++AdcFilter.index;
    if (AdcFilter.index >= ADC_FILTER_SIZE) {
        AdcFilter.index = 0U;
    }
    if (AdcFilter.count < ADC_FILTER_SIZE) {
        ++AdcFilter.count;
    }

    return AdcFilter.sum / AdcFilter.count;
}

/**
 * @brief 处理就绪或超时事件，每次启动最多结算一次
 * @param[in] now 当前毫秒计数
 * @return 无
 */
static void adc_check_completion(uint32_t now)
{
    HAL_StatusTypeDef stop_status = HAL_ERROR;

    if ((AdcBusy == 0U) || (AdcFault != 0U)) {
        return;
    }
    if ((AdcDataReady == 0U) && ((now - AdcStartTick) < ADC_TIMEOUT_MS)) {
        return;
    }

    /* 先停止单次转换，再检查通知，保留停止过程中已经到达的结果。 */
    stop_status = HAL_ADC_Stop_IT(&hadc1);
    AdcBusy = 0U;

    if (AdcDataReady != 0U) {
        AdcDataReady = 0U;
        AdcFiltered = adc_filter_update(AdcRaw);
        ++AdcProcessCount;
    } else {
        ++AdcTimeoutCount;
        ++AdcErrorCount;
        if (stop_status == HAL_OK) {
            /* 本次样本丢弃，等待下一个采样周期。 */
            ++AdcRecoveryCount;
        }
    }

    if (stop_status != HAL_OK) {
        /* 外设状态不确定，锁定 ADC 至复位，辅助任务继续运行。 */
        ++AdcStopErrorCount;
        ++AdcErrorCount;
        AdcFault = 1U;
    }
}

/**
 * @brief 每个周期最多启动一次 ADC1 中断转换
 * @param[in] now 当前毫秒计数
 * @return 无
 */
static void adc_start_if_due(uint32_t now)
{
    if ((AdcFault != 0U) || ((now - AdcLastTick) < ADC_SAMPLE_INTERVAL_MS)) {
        return;
    }

    AdcLastTick = now;
    if (AdcBusy != 0U) {
        return;
    }

    /* 启动函数返回前就可能进入中断，先准备好共享状态。 */
    AdcDataReady = 0U;
    AdcStartTick = now;
    AdcBusy = 1U;
    if (HAL_ADC_Start_IT(&hadc1) == HAL_OK) {
        ++AdcStartCount;
    } else {
        AdcBusy = 0U;
        ++AdcStartErrorCount;
        ++AdcErrorCount;
    }
}

/**
 * @brief 独立运行辅助任务，用于检查 ADC 故障是否影响调度
 * @param[in] now 当前毫秒计数
 * @return 无
 */
static void auxiliary_task(uint32_t now)
{
    if ((now - AuxLastTick) >= AUX_TASK_INTERVAL_MS) {
        AuxLastTick = now;
        ++AuxTaskCount;
    }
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
    /* 启动前只校准一次。 */
    if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK) {
        ++AdcErrorCount;
        Error_Handler();
    }

    current_tick = HAL_GetTick();
    AdcLastTick = current_tick;
    AuxLastTick = current_tick;
    /* USER CODE END 2 */

    /* Infinite loop */
    /* USER CODE BEGIN WHILE */
    while (1) {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
        current_tick = HAL_GetTick();
        adc_check_completion(current_tick);
        adc_start_if_due(current_tick);
        auxiliary_task(current_tick);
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
    if ((hadc->Instance == ADC1) && (AdcBusy != 0U)) {
        /* 读取ADC转换结果 */
        AdcRaw = HAL_ADC_GetValue(hadc);

        /* 记录实际进入回调的次数 */
        ++AdcInterruptCount;

#if ADC_FAULT_INJECT_ENABLE
        /* 模拟指定次数的完成通知丢失 */
        if (AdcInterruptCount == ADC_FAULT_INJECT_INDEX) {
            return;
        }
#endif

        /* 通知主循环处理采样数据 */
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
  while (1) {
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
    (void)file;
    (void)line;
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
