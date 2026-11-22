#include "boot_tp.h"
#include "main.h"
#include "osif.h"
#include "uds.h"
#include "boot_metadata.h"

#include <string.h>

/* 本机作为诊断服务端：接收请求用 0x7E0，回复和 FC 用 0x7E8。 */
#define RX_ID 0x7E0U
#define TX_ID 0x7E8U
#define RX_MB 1U
#define TX_MB 2U

tp_t g_boot_tp;
volatile uint32_t g_tp_received;
uint8_t g_uds_request[TP_CAPACITY];
volatile uint16_t g_uds_request_length;
uds_server_t g_uds_server;
volatile tp_result_t g_uds_tx_result = TP_OK;

static flexcan_msgbuff_t rx;
static flexcan_data_info_t info;
static bool armed;

/* TP 调用此函数，将组好的 8 字节 TP 帧交给 FlexCAN 发送。 */
static bool send_frame(const uint8_t frame[8])
{
    status_t status;

    status = FLEXCAN_DRV_SendBlocking(INST_FLEXCAN_CONFIG_1, TX_MB,
                                     &info, TX_ID, frame, 10U);

    return status == STATUS_SUCCESS;
}

/*
 * TP 收到完整消息后调用这里，data 已去掉 TP 帧头和填充字节。
 * 例如收到 02 3E 00 00 00 00 00 00，这里得到 3E 00，length=2。
 * 保留最新请求供调试，然后把完整消息交给 UDS。UDS 生成的响应交回 TP。
 */
static void request_ready(const uint8_t *data, uint16_t length)
{
    uint8_t response[UDS_RESPONSE_CAPACITY];

    memcpy(g_uds_request, data, length);
    g_uds_request_length = length;
    g_tp_received++;

    const uint16_t response_length = uds_process(&g_uds_server, data, length,
                                                 OSIF_GetMilliseconds(), response);
    if (response_length != 0U)
    {
        g_uds_tx_result = tp_send(&g_boot_tp, response, response_length);
    }
}

bool boot_tp_init(void)
{
    status_t status;

    /* 初始化裸机 SysTick 毫秒时基，TP 的超时和 STmin 使用这份时间。 */
    OSIF_TimeDelay(0U);
    boot_metadata_init();
    uds_init(&g_uds_server);

    /* 注册发帧、取时间、完整消息通知三个回调。 */
    tp_init(&g_boot_tp, send_frame, OSIF_GetMilliseconds, request_ready);

    info.msg_id_type = FLEXCAN_MSG_ID_STD;
    info.data_length = 8U;

    status = FLEXCAN_DRV_ConfigRxMb(INST_FLEXCAN_CONFIG_1, RX_MB,
                                   &info, RX_ID);
    if (status != STATUS_SUCCESS)
    {
        return false;
    }

    status = FLEXCAN_DRV_ConfigTxMb(INST_FLEXCAN_CONFIG_1, TX_MB,
                                   &info, TX_ID);
    if (status != STATUS_SUCCESS)
    {
        return false;
    }

    /* Receive 启动接收，后续由 CAN 中断填充 rx。 */
    status = FLEXCAN_DRV_Receive(INST_FLEXCAN_CONFIG_1, RX_MB, &rx);
    armed = (status == STATUS_SUCCESS);

    return armed;
}

/* 主循环调用：把 CAN 接收结果交给 TP，并推动 TP 发送和超时处理。 */
void boot_tp_poll(void)
{
    status_t status;

    if (armed)
    {
        status = FLEXCAN_DRV_GetTransferStatus(INST_FLEXCAN_CONFIG_1, RX_MB);

        if (status == STATUS_SUCCESS)
        {
            /* 先复制本帧，再启动下一次接收，避免 rx 被下一帧覆盖。 */
            flexcan_msgbuff_t frame = rx;

            status = FLEXCAN_DRV_Receive(INST_FLEXCAN_CONFIG_1, RX_MB, &rx);
            armed = (status == STATUS_SUCCESS);

            if (frame.msgId == RX_ID && frame.dataLen <= 8U)
            {
                tp_on_can(&g_boot_tp, frame.data, (uint8_t)frame.dataLen);
            }
        }
        else if (status != STATUS_BUSY)
        {
            /* 接收失败时先中止传输，下面尝试重新启动接收。 */
            (void)FLEXCAN_DRV_AbortTransfer(INST_FLEXCAN_CONFIG_1, RX_MB);
            armed = false;
        }
    }

    if (!armed)
    {
        status = FLEXCAN_DRV_Receive(INST_FLEXCAN_CONFIG_1, RX_MB, &rx);
        armed = (status == STATUS_SUCCESS);
    }

    /* 没有新 CAN 帧也要检查超时、发送到期的 CF。 */
    tp_poll(&g_boot_tp);
    uds_poll(&g_uds_server, OSIF_GetMilliseconds());
}
