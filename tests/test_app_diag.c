/* 电脑上模拟CAN驱动，验证App适配层实际连接TP和UDS；不访问板卡。 */
#include "app_diag.h"
#include "sdk_project_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

PORT_Type fake_porte;
SCG_Type fake_scg = {SCG_SOSCCSR_SOSCVLD_MASK};
flexcan_user_config_t flexcanInitConfig0 = {99U, FLEXCAN_CLK_SOURCE_PERIPH, {5U}};
static unsigned init_calls;
flexcan_state_t flexcanState0;
static flexcan_msgbuff_t *rx_buffer;
static status_t transfer = STATUS_BUSY;
static uint32_t now_ms;
static unsigned mux_count, sends, aborts;
static uint8_t sent[32][8];
static bool fail_init;

void OSIF_TimeDelay(uint32_t delay) { assert(delay == 0U); }
uint32_t OSIF_GetMilliseconds(void) { return now_ms; }
void PINS_DRV_SetMuxModeSel(PORT_Type *base, uint32_t pin, uint32_t mux)
{
    assert(base == PORTE && mux == PORT_MUX_ALT5);
    assert(pin == 4U + mux_count);
    mux_count++;
}
status_t FLEXCAN_DRV_Init(uint32_t instance, flexcan_state_t *state,
                         const flexcan_user_config_t *config)
{
    assert(instance == 0U && state == &flexcanState0);
    assert(config->flexcanMode == FLEXCAN_NORMAL_MODE);
    ++init_calls;
    assert(config->pe_clock == FLEXCAN_CLK_SOURCE_OSC);
    assert(config->bitrate.preDivider == 0U);
    return fail_init ? STATUS_ERROR : STATUS_SUCCESS;
}
status_t FLEXCAN_DRV_ConfigRxMb(uint32_t instance, uint32_t mb,
    const flexcan_data_info_t *info, uint32_t id)
{
    assert(instance == 0U && mb == 1U && id == 0x7E0U);
    assert(info->data_length == 8U && info->msg_id_type == FLEXCAN_MSG_ID_STD);
    return STATUS_SUCCESS;
}
status_t FLEXCAN_DRV_ConfigTxMb(uint32_t instance, uint32_t mb,
    const flexcan_data_info_t *info, uint32_t id)
{
    assert(instance == 0U && mb == 2U && id == 0x7E8U);
    assert(info->data_length == 8U);
    return STATUS_SUCCESS;
}
status_t FLEXCAN_DRV_SendBlocking(uint32_t instance, uint32_t mb,
    const flexcan_data_info_t *info, uint32_t id, const uint8_t *data, uint32_t timeout)
{
    assert(instance == 0U && mb == 2U && id == 0x7E8U && timeout == 10U);
    assert(info->data_length == 8U && sends < 32U);
    memcpy(sent[sends++], data, 8U);
    return STATUS_SUCCESS;
}
status_t FLEXCAN_DRV_Receive(uint32_t instance, uint32_t mb, flexcan_msgbuff_t *frame)
{
    assert(instance == 0U && mb == 1U);
    rx_buffer = frame;
    transfer = STATUS_BUSY;
    return STATUS_SUCCESS;
}
status_t FLEXCAN_DRV_GetTransferStatus(uint32_t instance, uint32_t mb)
{
    assert(instance == 0U && mb == 1U);
    return transfer;
}
status_t FLEXCAN_DRV_AbortTransfer(uint32_t instance, uint32_t mb)
{
    assert(instance == 0U && mb == 1U);
    aborts++;
    return STATUS_SUCCESS;
}
static void inject(const uint8_t data[8], const uint8_t expected[8])
{
    const unsigned before = sends;
    assert(rx_buffer != NULL);
    rx_buffer->msgId = 0x7E0U;
    rx_buffer->dataLen = 8U;
    memcpy(rx_buffer->data, data, 8U);
    transfer = STATUS_SUCCESS;
    app_diag_poll();
    assert(sends == before + (expected != NULL));
    if (expected) assert(memcmp(sent[before], expected, 8U) == 0);
}
int main(int argc, char **argv)
{
    fail_init = argc == 2 && !strcmp(argv[1], "init-error");
    const bool no_sosc = argc == 2 && !strcmp(argv[1], "no-sosc");
    if (no_sosc) fake_scg.SOSCCSR = 1U; /* 已使能，尚未稳定 */
    const bool ready = app_diag_init();
    assert(mux_count == 2U);
    assert(init_calls == (no_sosc ? 0U : 1U));
    if (fail_init || no_sosc)
    {
        assert(!ready && !g_app_diag_ready && g_app_diag_status == STATUS_ERROR);
        app_diag_poll();
        assert(sends == 0U && g_app_tp_received == 0U);
        puts(no_sosc ? "Passed: no CAN init without valid SOSC" :
                       "Passed: app CAN initialization failure");
        return 0;
    }
    assert(ready && g_app_diag_ready && g_app_diag_status == STATUS_SUCCESS);
    inject((uint8_t[8]){2,0x27,1}, (uint8_t[8]){3,0x7F,0x27,0x7F});
    inject((uint8_t[8]){2,0x10,2}, (uint8_t[8]){6,0x50,2,0,0x32,1,0xF4});
    assert(g_app_uds_server.session == 2U);
    assert(g_app_uds_request_length == 2U && g_app_uds_request[0] == 0x10U);

    /* TesterPresent保持60秒会话；80抑制成功响应，错误格式仍应答。 */
    now_ms = 59000U;
    inject((uint8_t[8]){2,0x3E,0}, (uint8_t[8]){2,0x7E,0});
    now_ms = 118999U;
    app_diag_poll();
    assert(g_app_uds_server.session == 2U);
    now_ms = 119000U;
    app_diag_poll();
    assert(g_app_uds_server.session == 1U);
    inject((uint8_t[8]){2,0x3E,0x80}, NULL);
    inject((uint8_t[8]){2,0x3E,1}, (uint8_t[8]){3,0x7F,0x3E,0x12});
    inject((uint8_t[8]){1,0x3E}, (uint8_t[8]){3,0x7F,0x3E,0x13});
    inject((uint8_t[8]){1,0x34}, (uint8_t[8]){3,0x7F,0x34,0x11});

    /* FF/CF必须先经TP组包，再由UDS按完整消息长度返回13。 */
    unsigned before = sends;
    const uint32_t received_before = g_app_tp_received;
    rx_buffer->msgId = 0x7E0U;
    rx_buffer->dataLen = 8U;
    memcpy(rx_buffer->data, (uint8_t[8]){0x10,8,0x10,2,0,0,0,0}, 8U);
    transfer = STATUS_SUCCESS;
    app_diag_poll();
    assert(sends == before + 1U && sent[before][0] == 0x30U);
    inject((uint8_t[8]){0x21,0,0}, (uint8_t[8]){3,0x7F,0x10,0x13});
    assert(g_app_tp_received == received_before + 1U && g_app_uds_request_length == 8U);

    transfer = STATUS_ERROR;
    app_diag_poll();
    assert(aborts == 1U);
    inject((uint8_t[8]){2,0x3E,0}, (uint8_t[8]){2,0x7E,0});
    puts("Passed: app CAN/TP/UDS routing, TesterPresent, S3 and RX recovery");
    return 0;
}
