/* 绗竴璇撅細瑁告満 CAN 鍐呴儴鍥炵幆銆傚厛杩愯锛屽啀鍦ㄨ皟璇曞櫒涓瀵熷叏灞�鍙橀噺銆� */
#include "main.h"
#include "interrupt_manager.h"

volatile status_t g_board_status = STATUS_SUCCESS;
#include "osif.h"

flexcan_msgbuff_t g_can_rx;

void can_send(void)
{
	flexcan_data_info_t can_str={0};
		can_str.data_length=8U;
		can_str.msg_id_type=FLEXCAN_MSG_ID_STD;
		const uint8_t can_data[8]={0x02,0x31,0x53,0x60,0x88,0xff,0xff,0xff};
		FLEXCAN_DRV_ConfigTxMb(INST_FLEXCAN_CONFIG_1,2U,&can_str,0x123U);
	FLEXCAN_DRV_SendBlocking(INST_FLEXCAN_CONFIG_1, 2U, &can_str, 0x123U, can_data, 100U);
}
int main(void)
{
    clock_init();
    lpit_init();
    can0_init();
    FLEXCAN_DRV_Receive(INST_FLEXCAN_CONFIG_1, 1U, &g_can_rx);
    can_send();
    for (;;)
    {
        key();
    }
}
void can0_init(void)
{
	FLEXCAN_DRV_Init(INST_FLEXCAN_CONFIG_1, &flexcanState0, &flexcanInitConfig0);
	flexcan_data_info_t rx_info = {0};
	rx_info.msg_id_type = FLEXCAN_MSG_ID_STD;
	rx_info.data_length = 8U;
	FLEXCAN_DRV_ConfigRxMb(INST_FLEXCAN_CONFIG_1, 1U, &rx_info, 0x123);
}

void lpit0(void)
{
	LPIT_DRV_ClearInterruptFlagTimerChannels(INST_LPIT_CONFIG_1, 1<<0);
	PINS_DRV_TogglePins(LED_GREEN_PORT,1<<LED_GREEN_PIN);
	PINS_DRV_TogglePins(LED_YELLOW_PORT,1<<LED_YELLOW_PIN);
}
void lpit_init(void)
{
	LPIT_DRV_Init(INST_LPIT_CONFIG_1, &lpit1_InitConfig);
	INT_SYS_InstallHandler(LPIT0_Ch0_IRQn, lpit0, NULL);
	LPIT_DRV_InitChannel(INST_LPIT_CONFIG_1, 0, &lpit1_ChnConfig0);
	LPIT_DRV_StartTimerChannels(INST_LPIT_CONFIG_1, 1<<0);
}
void clock_init(void)
{
	CLOCK_SYS_Init(g_clockManConfigsArr, CLOCK_MANAGER_CONFIG_CNT, g_clockManCallbacksArr, CLOCK_MANAGER_CALLBACK_CNT);
	CLOCK_SYS_UpdateConfiguration(0U, CLOCK_MANAGER_POLICY_AGREEMENT);
	PINS_DRV_Init(NUM_OF_CONFIGURED_PINS0, g_pin_mux_InitConfigArr0);
}

void key(void)
{
    static bool key_last=0;
    static bool key_now=0;
    if((PINS_DRV_ReadPins(KEY1_PORT))&(1<<KEY1_PIN)) key_now=1;
    else key_now=0;
    if(key_now && !key_last)
    {
    	PINS_DRV_TogglePins(LED_RED_PORT, 1<<LED_RED_PIN);
    }
    key_last=key_now;
}
