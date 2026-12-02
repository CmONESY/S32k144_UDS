#include "main.h"
#include "interrupt_manager.h"
#include "osif.h"
#include "boot_tp.h"

volatile status_t g_board_status = STATUS_SUCCESS;
typedef enum {
	LED_UNKNOW,
	LED_DEFAULT,
	LED_PROGRAME
}led_state;
volatile led_state led_state_now=LED_DEFAULT;
int main(void)
{
    clock_init();
    lpit_init();
    can0_init();
    if (g_board_status == STATUS_SUCCESS)
    {
        /* CAN 控制器就绪后，再配置 TP 使用的邮箱和回调。 */
        if (boot_tp_init())
        {
            g_board_status = STATUS_SUCCESS;
        }
        else
        {
            g_board_status = STATUS_ERROR;
        }
    }

    for (;;)
    {
        if (g_board_status == STATUS_SUCCESS)
        {
            /* 处理新 CAN 帧，并推动 TP 多帧发送与超时检查。 */
            boot_tp_poll();
        }
        key();
        led();
    }
}
void boot_jump_app(void)
{
	uint32_t * add_app = 0x00008000;
	uint32_t msp_app = add_app[0];
	uint32_t reset_handler_app = add_app[1];
	if()
}
void led(void)
{
	unsigned char session_now = g_uds_server.session;
	switch(session_now)
	{
	case 0x01:
	led_state_now=LED_DEFAULT;
	break;

	case 0x02:
	led_state_now=LED_PROGRAME;
	break;

	default:
	led_state_now=LED_UNKNOW;
	break;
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
	if(led_state_now==LED_DEFAULT)
	PINS_DRV_TogglePins(LED_GREEN_PORT,1<<LED_GREEN_PIN);
	if(led_state_now==LED_PROGRAME)
	PINS_DRV_TogglePins(LED_RED_PORT,1<<LED_RED_PIN);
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
