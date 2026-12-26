/* 独立 RAM 验证入口，不属于 Boot 的正常 main。
 * 硬件测试启动只读检查。FlashSim 启动时自动在 RAM 数组中演示一轮。
 * KEY1每次有效按下时翻转黄灯，独立显示按键是否被识别。
 * 不启动 CAN、LPIT，不读写 EEE；复位后恢复原来的 Flash Boot。 */
#include "sdk_project_config.h"
#include "osif.h"
#include "boot_flash_test.h"

#if BOOT_FLASH_SIMULATION
#include "flash_sim.h"

/* FlashSim_Segger 自动在这里停下。Variables 可直接展开 flags 和 readback。
 * 这个观察点只在模拟镜像中存在，不属于正常 Boot 或硬件测试。 */
typedef struct { uint8_t bytes[BOOT_FLASH_PHRASE_SIZE]; } sim_readback_t;

__attribute__((noinline, noclone, optimize("O0")))
static void flash_sim_result(boot_flash_test_status_t status, flash_test_flags_t flags,
                             sim_readback_t readback)
{
    (void)status;
    (void)flags;
    (void)readback;
    __asm volatile ("nop"); /* 保留可供断点停下的指令。 */
}

static void run_simulation(void)
{
    flash_sim_run();
    sim_readback_t result;
    for (uint32_t i = 0U; i < BOOT_FLASH_PHRASE_SIZE; i++)
    {
        result.bytes[i] = g_flash_test_readback[i];
    }
    flash_sim_result(g_flash_test_status, g_flash_test_flags, result);
}
#endif

typedef enum
{
    FLASH_RAM_NO_REQUEST = 0,
    FLASH_RAM_RUN_ONCE = 1,
    FLASH_RAM_ERASE_TEST_PATTERN = 2,
    FLASH_RAM_READ_ONLY = 3
} flash_ram_request_t;

volatile flash_ram_request_t g_flash_ram_request = FLASH_RAM_NO_REQUEST;
volatile status_t g_flash_ram_init_status = STATUS_ERROR;
volatile bool g_flash_ram_ready = false;
/* 每个消抖后的按下沿加1；Flash拒绝重复测试时也照常计数。 */
volatile uint32_t g_flash_ram_key_press_count = 0U;
/* 在Expressions中可以直接看到本镜像的编译预置，避免用错地址。 */
const volatile uint32_t g_flash_ram_test_address = BOOT_FLASH_TEST_ADDRESS;
const volatile bool g_flash_ram_test_enabled = BOOT_FLASH_TEST_ENABLE != 0;

static void poll_test_key(void)
{
    static bool candidate = true;
    static bool stable = true;
    static uint32_t changed_at;
    const bool now_high = (PINS_DRV_ReadPins(KEY1_PORT) & (1UL << KEY1_PIN)) != 0U;
    const uint32_t now = OSIF_GetMilliseconds();
    if (now_high != candidate)
    {
        candidate = now_high;
        changed_at = now;
    }
    if (candidate != stable && (uint32_t)(now - changed_at) >= 20U)
    {
        stable = candidate;
        if (!stable)
        {
            /* KEY1上拉，稳定低电平表示按下。
             * 每次按下翻转黄灯PTD0，灯的变化只表示按键识别成功。
             * 即使测试扇区已有数据，这里也会有可见反馈。 */
            PINS_DRV_TogglePins(LED_YELLOW_PORT, 1UL << LED_YELLOW_PIN);
            g_flash_ram_key_press_count++;
        }
        else
        {
            /* 松开后沿用原来的首次擦写请求，保护检查仍在测试函数中。 */
            g_flash_ram_request = FLASH_RAM_RUN_ONCE;
        }
    }
}

int main(void)
{
    (void)g_flash_ram_test_address;
    (void)g_flash_ram_test_enabled;
    g_flash_ram_init_status = CLOCK_SYS_Init(g_clockManConfigsArr,
        CLOCK_MANAGER_CONFIG_CNT, g_clockManCallbacksArr, CLOCK_MANAGER_CALLBACK_CNT);
    if (g_flash_ram_init_status == STATUS_SUCCESS)
    {
        g_flash_ram_init_status = CLOCK_SYS_UpdateConfiguration(0U, CLOCK_MANAGER_POLICY_AGREEMENT);
    }
    if (g_flash_ram_init_status != STATUS_SUCCESS)
    {
        for (;;)
        {
            /* 保留错误状态供调试器观察，初始化失败不执行测试。 */
        }
    }

    g_flash_ram_init_status = PINS_DRV_Init(NUM_OF_CONFIGURED_PINS0, g_pin_mux_InitConfigArr0);
    if (g_flash_ram_init_status != STATUS_SUCCESS)
    {
        for (;;) { /* 引脚初始化失败，保留状态，不进入测试。 */ }
    }
    OSIF_TimeDelay(0U);
#if BOOT_FLASH_SIMULATION
    g_flash_ram_ready = true;
    run_simulation();
#else
    boot_flash_test_inspect(); /* 真实扇区启动只读。 */
    g_flash_ram_ready = true;
#endif
    for (;;)
    {
        poll_test_key();
        /* 1=首次擦写；2=只擦已知测试图案；3=只读检查。
         * 请求会被清回0，结果保存在g_flash_test_status/readback中。 */
        if (g_flash_ram_request == FLASH_RAM_RUN_ONCE)
        {
            g_flash_ram_request = FLASH_RAM_NO_REQUEST;
#if BOOT_FLASH_SIMULATION
            run_simulation();
#else
            boot_flash_test_run_once();
#endif
        }
        else if (g_flash_ram_request == FLASH_RAM_ERASE_TEST_PATTERN)
        {
            g_flash_ram_request = FLASH_RAM_NO_REQUEST;
            boot_flash_test_erase_pattern_once();
        }
        else if (g_flash_ram_request == FLASH_RAM_READ_ONLY)
        {
            g_flash_ram_request = FLASH_RAM_NO_REQUEST;
            boot_flash_test_inspect();
        }
    }
}
