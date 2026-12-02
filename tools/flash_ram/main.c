/* 独立 RAM 验证入口，不属于 Boot 的正常 main。
 * 只在确认调试器进行 RAM 加载后使用；默认构建不包含已启用的擦写测试。
 * 本文件不启动 CAN、LPIT，也不读取或写入 EEE。 */
#include "sdk_project_config.h"
#include "osif.h"
#include "boot_flash_test.h"

typedef enum
{
    FLASH_RAM_NO_REQUEST = 0,
    FLASH_RAM_RUN_ONCE = 1
} flash_ram_request_t;

volatile flash_ram_request_t g_flash_ram_request = FLASH_RAM_NO_REQUEST;
volatile status_t g_flash_ram_init_status = STATUS_ERROR;
volatile bool g_flash_ram_ready = false;

int main(void)
{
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

    OSIF_TimeDelay(0U);
    g_flash_ram_ready = true;
    for (;;)
    {
        /* 人工将 request 写成 1 才调用一次入口，启动时绝不自动擦写。
         * 默认 ENABLE=0，即使手动触发也只得到 DISABLED 状态。 */
        if (g_flash_ram_request == FLASH_RAM_RUN_ONCE)
        {
            g_flash_ram_request = FLASH_RAM_NO_REQUEST;
            boot_flash_test_run_once();
        }
    }
}
