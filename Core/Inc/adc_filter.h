/**
 * @file adc_filter.h
 * @brief ADC滑动平均滤波模块
 */
#ifndef  __ADC_FILTER_H
#define  __ADC_FILTER_H


#include <stdint.h>

#define ADC_FILTER_SIZE    4U

typedef struct  {
    uint32_t buffer[ADC_FILTER_SIZE];
    uint32_t sum;
    uint32_t index;
    uint32_t count;
} AdcFilter_t;

uint32_t adc_filter_update(AdcFilter_t* filter, uint32_t input);

#endif
