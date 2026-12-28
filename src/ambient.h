#ifndef AMBIENT_H
#define AMBIENT_H
#include <stdbool.h>
#include <stdint.h>

/* 只在 OLED 没有未完成的传输时调用。true 表示温度采集暂时占用刷新时段。 */
bool ambient_poll(uint32_t now);
extern volatile bool g_temp_valid;
extern volatile int16_t g_temp_tenths;
extern volatile uint8_t g_sensor_address;
#endif
