/**
 * @file adc_driver.c
 * @brief ADC1 中断采样、超时保护和滤波调度。
 */
#include "adc_driver.h"
#include "adc_filter.h"
#include "adc.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_adc_ex.h"
#include <stddef.h>
#include <stdint.h>

#define ADC_SAMPLE_INTERVAL_MS  100U
#define ADC_TIMEOUT_MS          5U


/* 0U 正常运行，1U 仅丢弃第 5 次回调的就绪通知。修改后重新编译。 */
#ifndef ADC_FAULT_INJECT_ENABLE
#define ADC_FAULT_INJECT_ENABLE    0U
#endif
#define ADC_FAULT_INJECT_INDEX     5U

/* 主循环独占滤波器和调度时间。 */
static AdcFilter_t AdcFilter = {0};
static uint32_t AdcLastTick = 0U;
static uint32_t AdcStartTick = 0U;

/* 原始值由中断更新，滤波值只在主循环接收有效样本后更新。 */
static volatile uint32_t AdcFiltered = 0U;
static volatile uint8_t AdcBusy = 0U;
static volatile uint32_t AdcRaw = 0U;
static volatile uint32_t AdcStartCount = 0U;
static volatile uint32_t AdcInterruptCount = 0U;
static volatile uint32_t AdcProcessCount = 0U;

/* ADC异常统计 */
static volatile uint32_t AdcErrorCount = 0U;
static volatile uint32_t AdcTimeoutCount = 0U;
static volatile uint32_t AdcStartErrorCount = 0U;
static volatile uint32_t AdcStopErrorCount = 0U;
static volatile uint32_t AdcRecoveryCount = 0U;

/* ADC运行状态 */
static volatile uint8_t AdcDataReady = 0U;
static volatile uint8_t AdcFault = 0U;
static uint8_t AdcValid = 0U;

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
        AdcFiltered = adc_filter_update(&AdcFilter, AdcRaw);
        AdcValid = 1U;
        ++AdcProcessCount;
    } else {
        AdcValid = 0U;
        ++AdcTimeoutCount;
        ++AdcErrorCount;
        if (stop_status == HAL_OK) {
            /* 本次样本丢弃，等待下一个采样周期 */
            ++AdcRecoveryCount;
        }
    }
    if (stop_status != HAL_OK) {
        /* 外设状态不确定，锁定ADC复位，辅助任务继续运行 */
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
    /* 启动函数返回前就可能进入中断， 先准备好共享状态 */
    AdcDataReady = 0U;
    AdcStartTick = now;
    AdcBusy = 1U;
    if (HAL_ADC_Start_IT(&hadc1) == HAL_OK) {
        ++AdcStartCount;
    } else {
        AdcBusy = 0U;
        AdcValid = 0U;
        ++AdcStartErrorCount;
        ++AdcErrorCount;
    }
 }

 /** @brief 上电校准；失败后禁止调度。 */
uint8_t adc_driver_init(void)
{
    if (HAL_ADCEx_Calibration_Start(&hadc1) != HAL_OK) {
        ++AdcErrorCount;
        AdcFault = 1U;
        return 0U;
    }
    AdcLastTick = HAL_GetTick();
    return 1U;
}
/** @brief 先处理上一个样本，再判断是否开始新转换。 */
void adc_driver_task(uint32_t now)
{
    adc_check_completion(now);
    adc_start_if_due(now);
}

/** @brief 只读访问，不将合法的零值当作错误。 */
uint8_t adc_driver_get_filtered(uint32_t* value)
{
    if ((value == NULL) || (AdcValid == 0U) || (AdcFault != 0U)) {
        return 0U;
    }

    *value = AdcFiltered;
    return 1U;
}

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
