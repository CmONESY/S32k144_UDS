#include "main.h"
#include "interrupt_manager.h"
#include "osif.h"
#include "boot_tp.h"
#include "boot_layout.h"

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
bool app_a_check(void)
{
    /* APP_A_START 为 0x00008000，指向 App A 的向量表。
     * const：通过该指针只读；volatile：每次从实际地址读取。 */
    const volatile uint32_t *add_app =
        (const volatile uint32_t *)APP_A_START;

    uint32_t msp_app = add_app[0];           /* 读取 0x8000 中的初始栈顶。 */
    uint32_t reset_handler_app = add_app[1]; /* 读取 0x8004 中的复位入口。 */

    /* 1. MSP 指向 RAM，不是 App 的 Flash 区。
     * 这里按当前 App LD 的 RAM 使用范围检查。
     * 栈向低地址增长，因此栈顶可以等于右端 0x20007000。 */
    if (msp_app <= 0x1FFF8000U || msp_app > 0x20007000U)
    {
        return false;
    }

    /* 2. MSP 必须能被 8 整除，即最低三位为 000。 */
    if ((msp_app & 7U) != 0U)
    {
        return false;
    }

    /* 3. 复位入口最低位必须为 1，表示 Thumb 状态。 */
    if ((reset_handler_app & 1U) == 0U)
    {
        return false;
    }

    /* 临时去掉 Thumb 位，只用于检查实际代码地址。
     * 保留 reset_handler_app 原值，后续跳转仍需 Thumb 位。 */
    uint32_t reset_addr = reset_handler_app & ~1U;

    /* 4. 当前 App A 代码从 0x8400 开始；0x44000 已属于 App B。
     * App 起点的前 0x400 字节留给向量表，不作为代码入口。 */
    if (reset_addr < (APP_A_START + 0x400U) || reset_addr >= APP_B_START)
    {
        return false;
    }

    /* 仅基础地址检查通过，不代表镜像完整或 CRC 已通过。 */
    return true;
}

void boot_jump_app(void)
{
    if (!app_a_check())
    {
        return; /* 检查失败，继续留在 Boot。 */
    }

    /* 下一步再实现外设清理、设置 MSP 和跳转；当前只完成判断。 */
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
    	if(app_a_check())
    		PINS_DRV_TogglePins(LED_YELLOW_PORT,1<<LED_YELLOW_PIN);
    }
    key_last=key_now;
}
