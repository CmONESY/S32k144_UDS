#include "boot_flash_test.h"
#include "boot_layout.h"

#include <stdbool.h>

#if BOOT_FLASH_TEST_ENABLE
#if !BOOT_FLASH_TEST_SECTOR_CONFIRMED
#error "Confirm the reserved test sector before enabling Flash tests."
#endif
#if (BOOT_FLASH_TEST_ADDRESS < APP_A_START) || \
    (BOOT_FLASH_TEST_ADDRESS > (PFLASH_END - BOOT_FLASH_SECTOR_SIZE)) || \
    ((BOOT_FLASH_TEST_ADDRESS % BOOT_FLASH_SECTOR_SIZE) != 0U)
#error "Flash test address must be one aligned App sector, outside Boot."
#endif
#endif

volatile boot_flash_test_status_t g_flash_test_status = BOOT_FLASH_TEST_DISABLED;
volatile boot_flash_result_t g_flash_test_driver_result = BOOT_FLASH_OK;
volatile uint32_t g_flash_test_failure_address;
volatile uint8_t g_flash_test_readback[BOOT_FLASH_PHRASE_SIZE];

void boot_flash_test_run_once(void)
{
#if BOOT_FLASH_TEST_ENABLE
    static bool attempted;
    /* 使用非对称字节，读回时也能发现数据顺序错误。 */
    const uint8_t pattern[BOOT_FLASH_PHRASE_SIZE] =
        {0x12U, 0x34U, 0x56U, 0x78U, 0x9AU, 0xBCU, 0xDEU, 0xF0U};
    const volatile uint8_t *sector =
        (const volatile uint8_t *)(uintptr_t)BOOT_FLASH_TEST_ADDRESS;

    if (attempted)
    {
        return;
    }
    attempted = true;

    /* 第一道检查：发现任何非 FF 字节就退出，绝不先擦后检查。
     * 全 FF 只证明内容为空，不能替代人工确认扇区用途。 */
    for (uint32_t i = 0U; i < BOOT_FLASH_SECTOR_SIZE; i++)
    {
        if (sector[i] != 0xFFU)
        {
            g_flash_test_failure_address = BOOT_FLASH_TEST_ADDRESS + i;
            g_flash_test_status = BOOT_FLASH_TEST_NOT_BLANK;
            return;
        }
    }

    /* 只擦除确认的这一个 4 KiB 扇区；不修改 EEE 或分区配置。 */
    g_flash_test_status = BOOT_FLASH_TEST_ERASING;
    g_flash_test_driver_result = boot_flash_erase_sector(BOOT_FLASH_TEST_ADDRESS);
    if (g_flash_test_driver_result != BOOT_FLASH_OK)
    {
        g_flash_test_status = BOOT_FLASH_TEST_ERASE_FAILED;
        return;
    }
    for (uint32_t i = 0U; i < BOOT_FLASH_SECTOR_SIZE; i++)
    {
        if (sector[i] != 0xFFU)
        {
            g_flash_test_failure_address = BOOT_FLASH_TEST_ADDRESS + i;
            g_flash_test_status = BOOT_FLASH_TEST_ERASE_VERIFY_FAILED;
            return;
        }
    }

    /* 只编程扇区起点的一个 8 字节 Phrase，同一启动不重复写。 */
    g_flash_test_status = BOOT_FLASH_TEST_PROGRAMMING;
    g_flash_test_driver_result = boot_flash_program_phrase(
        BOOT_FLASH_TEST_ADDRESS, pattern);
    if (g_flash_test_driver_result != BOOT_FLASH_OK)
    {
        g_flash_test_status = BOOT_FLASH_TEST_PROGRAM_FAILED;
        return;
    }
    for (uint32_t i = 0U; i < BOOT_FLASH_PHRASE_SIZE; i++)
    {
        g_flash_test_readback[i] = sector[i];
        if (g_flash_test_readback[i] != pattern[i])
        {
            g_flash_test_failure_address = BOOT_FLASH_TEST_ADDRESS + i;
            g_flash_test_status = BOOT_FLASH_TEST_VERIFY_FAILED;
            return;
        }
    }
    g_flash_test_status = BOOT_FLASH_TEST_OK;
#else
    /* 默认构建即使误调用这里，也不会读取目标地址或发出擦写命令。 */
    g_flash_test_status = BOOT_FLASH_TEST_DISABLED;
#endif
}
