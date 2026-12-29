#ifndef SPEED_ADC_H
#define SPEED_ADC_H

#include <stdbool.h>
#include <stdint.h>

/* 板上 ADC1 旋钮模拟车速。可在 S32DS Expressions 中同时观察这三个变量。 */
extern volatile uint16_t g_adc_raw;
extern volatile uint16_t g_speed_kmh;
extern volatile bool g_speed_valid;

void speed_adc_init(uint32_t now);
void speed_adc_poll(uint32_t now);
void speed_adc_deinit(void);

#endif
