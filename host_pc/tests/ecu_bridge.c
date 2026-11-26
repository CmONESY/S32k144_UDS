/* 在电脑上直接运行工程 src/uds.c，供上位机做真实板端代码互操作测试。
 * 标准输入：毫秒 长度 十六进制UDS字节；标准输出：长度 十六进制响应。
 * 不访问 CAN/Flash，也不修改板端文件。 */
#include "uds.h"
#include <stdio.h>
#include <stdint.h>

int main(void)
{
    uds_server_t server;
    uds_init(&server);
    unsigned long now;
    unsigned length;
    while (scanf("%lu %u", &now, &length) == 2)
    {
        uint8_t request[7];
        uint8_t response[UDS_RESPONSE_CAPACITY];
        if (length == 0U || length > sizeof(request)) return 1;
        for (unsigned i = 0U; i < length; i++)
        {
            unsigned byte;
            if (scanf("%x", &byte) != 1 || byte > 255U) return 1;
            request[i] = (uint8_t)byte;
        }
        unsigned size = uds_process(&server, request, (uint16_t)length,
                                    (uint32_t)now, response);
        printf("%u", size);
        for (unsigned i = 0U; i < size; i++) printf(" %02X", response[i]);
        printf("\n");
        fflush(stdout);
    }
    return 0;
}
