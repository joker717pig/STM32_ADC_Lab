/**
 * @file adc_driver.h
 * @brief ADC1 单通道周期采样接口，仅由主循环调用。
 */
#ifndef __ADC_DRIVER_H
#define __ADC_DRIVER_H

#include <stdint.h>

/**
 * @brief 初始化ADC驱动
 * @return 成功返回1，失败返回0
 */
uint8_t adc_driver_init(void);
/**
 * @brief ADC周期处理任务
 * @param[in] now 当前系统毫秒时间
 * @return 无
 */
void adc_driver_task(uint32_t now);
/**
 * @brief 获取最近一次有效滤波结果
 * @param[out] value 滤波结果
 * @return 有效返回1，无效返回0
 */
 uint8_t adc_driver_get_filtered(uint32_t* value);

#endif
