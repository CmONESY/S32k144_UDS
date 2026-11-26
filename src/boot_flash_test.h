#ifndef BOOT_FLASH_TEST_H
#define BOOT_FLASH_TEST_H

#include "boot_flash.h"

/* 用途未确认前保持禁用，0 是“未选择地址”，不是测试目标。 */
#ifndef BOOT_FLASH_TEST_ENABLE
#define BOOT_FLASH_TEST_ENABLE 0
#endif
#ifndef BOOT_FLASH_TEST_SECTOR_CONFIRMED
#define BOOT_FLASH_TEST_SECTOR_CONFIRMED 0
#endif
#ifndef BOOT_FLASH_TEST_ADDRESS
#define BOOT_FLASH_TEST_ADDRESS 0U
#endif

typedef enum
{
    BOOT_FLASH_TEST_DISABLED = 0,
    BOOT_FLASH_TEST_ERASING,
    BOOT_FLASH_TEST_NOT_BLANK,
    BOOT_FLASH_TEST_ERASE_FAILED,
    BOOT_FLASH_TEST_ERASE_VERIFY_FAILED,
    BOOT_FLASH_TEST_PROGRAMMING,
    BOOT_FLASH_TEST_PROGRAM_FAILED,
    BOOT_FLASH_TEST_VERIFY_FAILED,
    BOOT_FLASH_TEST_OK
} boot_flash_test_status_t;

extern volatile boot_flash_test_status_t g_flash_test_status;
extern volatile boot_flash_result_t g_flash_test_driver_result;
extern volatile uint32_t g_flash_test_failure_address;
extern volatile uint8_t g_flash_test_readback[BOOT_FLASH_PHRASE_SIZE];

/* 仅供确认地址后的人工台架调用；当前 main 不调用，每次启动最多执行一次。 */
void boot_flash_test_run_once(void);

#endif
