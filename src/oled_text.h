#ifndef OLED_TEXT_H
#define OLED_TEXT_H

#include <stdint.h>

/* 每行最多 10 个双倍大小字符，分上下两页送到 SSD1306。 */
void oled_render_page(uint8_t pixels[128], const char *text, uint8_t page);
void oled_format_temp(char text[11], int16_t tenths);

#endif
