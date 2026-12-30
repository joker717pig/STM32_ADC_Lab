/**
 * @file adc_filter.c
 * @brief ADC滑动平均滤波算法实现
 */
#include "adc_filter.h"
#include <stdint.h>

/**
 * @brief 更新滑动平均滤波器
 * @param[in,out] filter 有效的滤波器实例
 * @param[in] input 当前采样值
 * @return 滤波后的平均值
 */
 uint32_t adc_filter_update(AdcFilter_t * filter, uint32_t input)
 {
    /* 移除最旧的采样数据 */
    filter->sum -= filter->buffer[filter->index];
    /* 写入新数据 */
    filter->buffer[filter->index] = input;
    /* 更新累加值 */
    filter->sum += input;
    /* 更新环形缓冲区索引 */
    ++filter->index;
    if (filter->index >= ADC_FILTER_SIZE) {
        filter->index = 0U;
    }
    /* 窗口未填满时，按有效数量计算 */
    if (filter->count < ADC_FILTER_SIZE) {
        ++filter->count;
    }
    return filter->sum / filter->count;
 }
 