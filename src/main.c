#include "main.h"
#include "interrupt_manager.h"
#include "osif.h"
#include "boot_tp.h"
#include "boot_layout.h"
#include "boot_display.h"
#include "speed_adc.h"

volatile status_t g_board_status = STATUS_SUCCESS;
volatile boot_jump_state_t g_boot_jump_state = BOOT_JUMP_IDLE;

/* GCC/ARM 调用约定：第一个参数在 r0（App 栈顶），第二个在 r1（入口）。
 * naked 禁止编译器生成入栈/出栈代码。切换 MSP 后只能用寄存器，
 * 不能再执行普通 C 函数的局部变量访问或 return。 */
static void __attribute__((naked, noreturn, noinline, noclone)) boot_enter_app(
    uint32_t app_msp __attribute__((unused)),
    uint32_t app_reset __attribute__((unused)))
{
    __asm volatile (
        "movs r2, #0       \n"
        "msr control, r2   \n" /* 特权 Thread 模式，使用 MSP。 */
        "isb               \n"
        "msr basepri, r2   \n" /* 清除优先级屏蔽，PRIMASK 仍保持关中断。 */
        "msr faultmask, r2 \n"
        "msr msp, r0       \n" /* 从这里开始使用 App 栈，后面没有任何栈访问。 */
        "adr r2, 1f        \n"
        "orr r2, r2, #1    \n"
        "mov lr, r2        \n" /* 若入口意外返回，在下面原地停止。 */
        "bx r1             \n" /* 保留入口最低位 1，以 Thumb 状态跳转。 */
        ".align 2          \n"
        "1: b 1b           \n"
    );
}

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

    /* ADC 独立采样，即使 OLED 掉线也不会停止 CAN 诊断。 */
    boot_display_init();
    speed_adc_init(OSIF_GetMilliseconds());
    for (;;)
    {
        if (g_board_status == STATUS_SUCCESS)
        {
            /* 处理新 CAN 帧，并推动 TP 多帧发送与超时检查。 */
            boot_tp_poll();
        }
        key();
        led();
        const uint32_t now = OSIF_GetMilliseconds();
        speed_adc_poll(now);
        const bool ready = g_board_status == STATUS_SUCCESS;
        boot_display_poll(now, ready ? g_uds_server.session : 0U,
                          ready && g_uds_server.security_unlocked);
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
    uint32_t exception_number;
    const volatile uint32_t *app_vector =
        (const volatile uint32_t *)APP_A_START;

    /* 1. 不能从中断服务函数直接跳：那样 CPU 仍处于 Handler 模式。
     * 当前 KEY1 在 main 的循环里轮询，符合这里的调用要求。 */
    __asm volatile ("mrs %0, ipsr" : "=r" (exception_number));
    if (exception_number != 0U)
    {
        g_boot_jump_state = BOOT_JUMP_INVALID_CONTEXT;
        return;
    }

    if (!app_a_check())
    {
        g_boot_jump_state = BOOT_JUMP_INVALID_APP;
        return; /* 检查失败，继续留在 Boot。 */
    }

    /* 在停止 Boot 的运行环境前，先读好两个交接参数。 */
    const uint32_t app_msp = app_vector[0];
    const uint32_t app_reset = app_vector[1];

    /* 2. 关闭 CAN 控制器。此时还保留 SysTick 时基，便于驱动收尾。
     * 当前按键跳转用于本地验证，不涉及正在进行的 UDS 下载。 */
    if (FLEXCAN_DRV_Deinit(INST_FLEXCAN_CONFIG_1) != STATUS_SUCCESS)
    {
        g_board_status = STATUS_ERROR;
        g_boot_jump_state = BOOT_JUMP_CAN_DEINIT_FAILED;
        return;
    }

    speed_adc_deinit();
    boot_display_deinit();

    /* 3. 关全局中断，再停止 Boot 的 LED 定时器和 OSIF 毫秒时基。
     * 否则 App 尚未初始化时，旧中断可能进入旧回调或打断 RAM 初始化。 */
    DISABLE_INTERRUPTS();
    LPIT_DRV_StopTimerChannels(INST_LPIT_CONFIG_1, 1UL << 0U);
    LPIT_DRV_DisableTimerChannelInterrupt(INST_LPIT_CONFIG_1, 1UL << 0U);
    LPIT_DRV_ClearInterruptFlagTimerChannels(INST_LPIT_CONFIG_1, 1UL << 0U);
    LPIT_DRV_Deinit(INST_LPIT_CONFIG_1);
    S32_SysTick->CSR = 0U;
    S32_SysTick->RVR = 0U;
    S32_SysTick->CVR = 0U;

    /* 4. 禁用全部外部中断，并清除已经挂起的请求。
     * App 会重新启用自己需要的中断；这里不改 App 的外设配置。 */
    for (uint32_t bank = 0U; bank < S32_NVIC_ICER_COUNT; bank++)
    {
        S32_NVIC->ICER[bank] = 0xFFFFFFFFUL;
        S32_NVIC->ICPR[bank] = 0xFFFFFFFFUL;
    }
    S32_SCB->ICSR = S32_SCB_ICSR_PENDSTCLR_MASK | S32_SCB_ICSR_PENDSVCLR_MASK;

    /* 5. 先指向 App 的 Flash 向量表，再交接栈和入口。
     * App 的 init_data_bss 随后会复制自己的向量表到 RAM 并更新 VTOR。
     * App Reset_Handler 最后会 cpsie i 开中断，所以这里保持中断关闭。 */
    S32_SCB->VTOR = APP_A_START;
    g_boot_jump_state = BOOT_JUMP_HANDOFF;
    __asm volatile ("dsb\nisb" : : : "memory");
    boot_enter_app(app_msp, app_reset);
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
    /* CAN0 使用板载 8 MHz 晶振，系统仍用 FIRC。
     * 8 MHz / (0 + 1) / 16 TQ = 500 kbit/s，采样点 87.5%。 */
    if ((SCG->SOSCCSR & SCG_SOSCCSR_SOSCVLD_MASK) == 0U)
    {
        g_board_status = STATUS_ERROR;
        return;
    }
    g_board_status = FLEXCAN_DRV_Init(INST_FLEXCAN_CONFIG_1, &flexcanState0, &flexcanInitConfig0);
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
    /* KEY1 上拉：松开为 1，按下为 0。
     * 初始按“松开”处理，避免刚上电就被误认为产生了松开沿。 */
    static bool key_candidate = true;
    static bool key_stable = true;
    static uint32_t key_changed_at = 0U;
    const bool key_now =
        (PINS_DRV_ReadPins(KEY1_PORT) & (1UL << KEY1_PIN)) != 0U;
    const uint32_t now = OSIF_GetMilliseconds();

    if (key_now != key_candidate)
    {
        key_candidate = key_now;
        key_changed_at = now;
    }

    /* 电平连续稳定 20 ms 后才认作一次变化，过滤机械按键抖动。 */
    if ((key_candidate != key_stable) &&
        ((uint32_t)(now - key_changed_at) >= 20U))
    {
        key_stable = key_candidate;
        if (key_stable)
        {
            /* 按下再松开后尝试跳转。检查不通过时留在 Boot。
             * 黄灯后续的周期闪烁由 APPA 的 LPIT 中断负责。 */
            PINS_DRV_TogglePins(LED_RED_PORT, 1UL << LED_RED_PIN);
            boot_jump_app();
        }
    }
}
