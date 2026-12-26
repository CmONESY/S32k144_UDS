#include "boot_flash_test.h"

#include <assert.h>

/* 默认入口必须完全不触发擦写：用会立即失败的替身捕获误调用。 */
boot_flash_result_t boot_flash_erase_sector(uint32_t address)
{
    (void)address;
    assert(0 && "disabled test must not erase Flash");
    return BOOT_FLASH_COMMAND_ERROR;
}

boot_flash_result_t boot_flash_program_phrase(uint32_t address,
    const uint8_t data[BOOT_FLASH_PHRASE_SIZE])
{
    (void)address;
    (void)data;
    assert(0 && "disabled test must not program Flash");
    return BOOT_FLASH_COMMAND_ERROR;
}

int main(void)
{
    boot_flash_test_run_once();
    boot_flash_test_run_once();
    boot_flash_test_inspect();
    boot_flash_test_erase_pattern_once();
    assert(g_flash_test_status == BOOT_FLASH_TEST_DISABLED);
    return 0;
}
