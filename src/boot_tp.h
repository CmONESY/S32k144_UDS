#ifndef BOOT_TP_H
#define BOOT_TP_H

#include "isotp.h"
#include "uds.h"

/* 在 Expressions 中可观察 TP 收发进度和最终结果。 */
extern tp_t g_boot_tp;

/* 每收到一条完整消息加 1，用来确认接收回调是否执行。 */
extern volatile uint32_t g_tp_received;

/* 保留最近一条完整请求，有效范围为 [0, g_uds_request_length)。 */
extern uint8_t g_uds_request[TP_CAPACITY];
extern volatile uint16_t g_uds_request_length;
extern uds_server_t g_uds_server;
extern volatile tp_result_t g_uds_tx_result;

/* CAN 控制器初始化后调用一次，注册 TP 回调并启动 CAN 接收。 */
bool boot_tp_init(void);

/* 在主循环反复调用，处理接收、重启接收、TP 分帧发送和超时。 */
void boot_tp_poll(void);

#endif
