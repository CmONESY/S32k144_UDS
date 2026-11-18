#include "main.h"
#include "interrupt_manager.h"

volatile status_t g_board_status = STATUS_SUCCESS;
#include "osif.h"
#include "boot_tp.h"

int main(void)
{
    clock_init();
    lpit_init();
    can0_init();
    if (g_board_status == STATUS_SUCCESS)
        g_board_status = boot_tp_init() ? STATUS_SUCCESS : STATUS_ERROR;

    for (;;)
    {
        if (g_board_status == STATUS_SUCCESS) boot_tp_poll();
        key();
    }
}
void can0_init(void)
{
    flexcan_user_config_t config = flexcanInitConfig0;
    config.flexcanMode = FLEXCAN_NORMAL_MODE;
    g_board_status = FLEXCAN_DRV_Init(INST_FLEXCAN_CONFIG_1, &flexcanState0, &config);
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
