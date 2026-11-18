#include "boot_tp.h"
#include "main.h"
#include "osif.h"
#include <string.h>
#define RX_ID 0x7e0U
#define TX_ID 0x7e8U
#define RX_MB 1U
#define TX_MB 2U
tp_t g_boot_tp;
volatile uint32_t g_tp_received;
uint8_t g_uds_request[TP_CAPACITY];
volatile uint16_t g_uds_request_length;
static flexcan_msgbuff_t rx;
static flexcan_data_info_t info;
static bool armed;
static bool send_frame(const uint8_t f[8])
{
    return FLEXCAN_DRV_SendBlocking(INST_FLEXCAN_CONFIG_1, TX_MB, &info,
                                    TX_ID, f, 10U) == STATUS_SUCCESS;
}
static void request_ready(const uint8_t *data, uint16_t length)
{
    memcpy(g_uds_request, data, length);
    g_uds_request_length = length;
    ++g_tp_received;
    /* UDS dispatcher hook: request is complete here. No services/flash writes yet. */
}
bool boot_tp_init(void)
{
    OSIF_TimeDelay(0);
    tp_init(&g_boot_tp, send_frame, OSIF_GetMilliseconds, request_ready);
    info.msg_id_type = FLEXCAN_MSG_ID_STD; info.data_length = 8U;
    if (FLEXCAN_DRV_ConfigRxMb(INST_FLEXCAN_CONFIG_1, RX_MB, &info, RX_ID) != STATUS_SUCCESS ||
        FLEXCAN_DRV_ConfigTxMb(INST_FLEXCAN_CONFIG_1, TX_MB, &info, TX_ID) != STATUS_SUCCESS) return false;
    armed = FLEXCAN_DRV_Receive(INST_FLEXCAN_CONFIG_1, RX_MB, &rx) == STATUS_SUCCESS;
    return armed;
}
void boot_tp_poll(void)
{
    if (armed) {
        status_t s = FLEXCAN_DRV_GetTransferStatus(INST_FLEXCAN_CONFIG_1, RX_MB);
        if (s == STATUS_SUCCESS) {
            flexcan_msgbuff_t frame = rx;
            armed = FLEXCAN_DRV_Receive(INST_FLEXCAN_CONFIG_1, RX_MB, &rx) == STATUS_SUCCESS;
            if (frame.msgId == RX_ID && frame.dataLen <= 8U)
                tp_on_can(&g_boot_tp, frame.data, (uint8_t)frame.dataLen);
        } else if (s != STATUS_BUSY) {
            (void)FLEXCAN_DRV_AbortTransfer(INST_FLEXCAN_CONFIG_1, RX_MB);
            armed = false;
        }
    }
    if (!armed) armed = FLEXCAN_DRV_Receive(INST_FLEXCAN_CONFIG_1, RX_MB, &rx) == STATUS_SUCCESS;
    tp_poll(&g_boot_tp);
}
