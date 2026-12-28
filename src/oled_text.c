#include "oled_text.h"
#include <string.h>

/* 5x7 点阵，每个字节代表一列，最低位在上方。只保留本界面用到的字符。 */
static const uint8_t font['Z' - ' ' + 1][5] = {
    ['-' - ' '] = {8,8,8,8,8},
    ['.' - ' '] = {0,96,96,0,0},
    ['0' - ' '] = {62,81,73,69,62},
    ['1' - ' '] = {0,66,127,64,0},
    ['2' - ' '] = {98,81,73,73,70},
    ['3' - ' '] = {34,65,73,73,54},
    ['4' - ' '] = {24,20,18,127,16},
    ['5' - ' '] = {39,69,69,69,57},
    ['6' - ' '] = {60,74,73,73,48},
    ['7' - ' '] = {1,113,9,5,3},
    ['8' - ' '] = {54,73,73,73,54},
    ['9' - ' '] = {6,73,73,41,30},
    ['A' - ' '] = {126,9,9,9,126},
    ['B' - ' '] = {127,73,73,73,54},
    ['C' - ' '] = {62,65,65,65,34},
    ['D' - ' '] = {127,65,65,34,28},
    ['E' - ' '] = {127,73,73,73,65},
    ['F' - ' '] = {127,9,9,9,1},
    ['G' - ' '] = {62,65,73,73,122},
    ['I' - ' '] = {0,65,127,65,0},
    ['K' - ' '] = {127,8,20,34,65},
    ['L' - ' '] = {127,64,64,64,64},
    ['M' - ' '] = {127,2,12,2,127},
    ['N' - ' '] = {127,4,8,16,127},
    ['O' - ' '] = {62,65,65,65,62},
    ['P' - ' '] = {127,9,9,9,6},
    ['R' - ' '] = {127,9,25,41,70},
    ['S' - ' '] = {38,73,73,73,50},
    ['T' - ' '] = {1,1,127,1,1},
    ['U' - ' '] = {63,64,64,64,63},
    ['W' - ' '] = {63,64,56,64,63},
    ['X' - ' '] = {99,20,8,20,99}
};

void oled_render_page(uint8_t pixels[128], const char *text, uint8_t page)
{
    unsigned count = strlen(text);
    if (count > 10U) count = 10U;
    unsigned x = (128U - count * 12U) / 2U;
    memset(pixels, 0, 128U);
    for (unsigned i = 0; i < count; ++i) {
        const unsigned ch = (unsigned char)text[i];
        if (ch >= ' ' && ch <= 'Z') {
            for (unsigned col = 0; col < 5U; ++col) {
                /* 偶数页画上半字，奇数页画下半字。横纵各放大两倍。 */
                uint8_t bits = font[ch - ' '][col] >> (4U * (page & 1U));
                uint8_t dots = 0;
                for (unsigned bit = 0; bit < 4U; ++bit) {
                    if (bits & (1U << bit)) dots |= 3U << (bit * 2U);
                }
                pixels[x + col * 2U] = dots;
                pixels[x + col * 2U + 1U] = dots;
            }
        }
        x += 12U;
    }
}

/* 定点数格式化，不引入浮点 printf。例：-35 表示 -3.5 摄氏度。 */
void oled_format_temp(char text[11], int16_t tenths)
{
    unsigned value = tenths < 0 ? -(int)tenths : tenths;
    unsigned n = 0;
    if (tenths < 0) text[n++] = '-';
    for (unsigned divisor = 10000; divisor >= 10; divisor /= 10) {
        if (value >= divisor || divisor == 10) text[n++] = '0' + value / divisor % 10;
    }
    text[n++] = '.';
    text[n++] = '0' + value % 10;
    text[n++] = ' ';
    text[n++] = 'C';
    text[n] = 0;
}
