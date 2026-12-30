#ifndef APP_TEST_SDK_H
#define APP_TEST_SDK_H
#include <stdint.h>
#include "status.h"
#define INST_FLEXCAN_CONFIG_1 0U
#define FLEXCAN_NORMAL_MODE 0U
#define FLEXCAN_CLK_SOURCE_OSC 0U
#define FLEXCAN_CLK_SOURCE_PERIPH 1U
#define SCG_SOSCCSR_SOSCVLD_MASK (1UL << 24)
typedef struct { uint32_t SOSCCSR; } SCG_Type;
extern SCG_Type fake_scg;
#define SCG (&fake_scg)
#define FLEXCAN_MSG_ID_STD 0U
#define PORT_MUX_ALT5 5U
typedef struct { unsigned unused; } PORT_Type;
extern PORT_Type fake_porte;
#define PORTE (&fake_porte)
typedef struct {
    uint32_t flexcanMode, pe_clock;
    struct { uint32_t preDivider; } bitrate;
} flexcan_user_config_t;
typedef struct { unsigned unused; } flexcan_state_t;
typedef struct { uint32_t msg_id_type, data_length; } flexcan_data_info_t;
typedef struct { uint32_t msgId, dataLen; uint8_t data[8]; } flexcan_msgbuff_t;
extern flexcan_user_config_t flexcanInitConfig0;
extern flexcan_state_t flexcanState0;
void PINS_DRV_SetMuxModeSel(PORT_Type *base, uint32_t pin, uint32_t mux);
status_t FLEXCAN_DRV_Init(uint32_t instance, flexcan_state_t *state, const flexcan_user_config_t *config);
status_t FLEXCAN_DRV_ConfigRxMb(uint32_t instance, uint32_t mb, const flexcan_data_info_t *info, uint32_t id);
status_t FLEXCAN_DRV_ConfigTxMb(uint32_t instance, uint32_t mb, const flexcan_data_info_t *info, uint32_t id);
status_t FLEXCAN_DRV_SendBlocking(uint32_t instance, uint32_t mb, const flexcan_data_info_t *info, uint32_t id, const uint8_t *data, uint32_t timeout);
status_t FLEXCAN_DRV_Receive(uint32_t instance, uint32_t mb, flexcan_msgbuff_t *frame);
status_t FLEXCAN_DRV_GetTransferStatus(uint32_t instance, uint32_t mb);
status_t FLEXCAN_DRV_AbortTransfer(uint32_t instance, uint32_t mb);
#endif
