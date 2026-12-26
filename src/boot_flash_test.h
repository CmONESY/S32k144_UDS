#ifndef BOOT_FLASH_TEST_H
#define BOOT_FLASH_TEST_H

#include "boot_flash.h"
#include <stdbool.h>

/* 用途未确认前保持禁用，0 是“未选择地址”，不是测试目标。 */
#ifndef BOOT_FLASH_TEST_ENABLE
#define BOOT_FLASH_TEST_ENABLE 0
#endif
#ifndef BOOT_FLASH_SIMULATION
#define BOOT_FLASH_SIMULATION 0
#endif
#ifndef BOOT_FLASH_TEST_SECTOR_CONFIRMED
#define BOOT_FLASH_TEST_SECTOR_CONFIRMED 0
#endif
#ifndef BOOT_FLASH_TEST_ADDRESS
#define BOOT_FLASH_TEST_ADDRESS 0U
#endif

/* 独立RAM台架镜像临时使用的扇区，主工程仍默认禁用。
 * 避开整个Boot、App A和有旧数据的0x7F000扇区。启用App B前撤销测试用途。 */
#define BOOT_FLASH_SMOKE_SECTOR 0x0007E000U

/* 模拟版的 0x7E000 只用于显示逻辑地址。实际访问的是 SRAM 数组。 */
#if BOOT_FLASH_SIMULATION
#if BOOT_FLASH_TEST_ENABLE || BOOT_FLASH_TEST_SECTOR_CONFIRMED || BOOT_FLASH_TEST_ADDRESS
#error "Do not mix RAM simulation and physical Flash test settings."
#endif
#undef BOOT_FLASH_TEST_ADDRESS
#define BOOT_FLASH_TEST_ADDRESS BOOT_FLASH_SMOKE_SECTOR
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
    BOOT_FLASH_TEST_OK,
    BOOT_FLASH_TEST_READY,
    BOOT_FLASH_TEST_RETAINED,
    BOOT_FLASH_TEST_APP_B_PRESENT,
    BOOT_FLASH_TEST_ERASED
} boot_flash_test_status_t;

/* 两个命令分别保存 FSTAT，后一次编程不会覆盖前一次擦除的结果。 */
typedef struct
{
    bool sampled;       /* false 表示本次没有执行到这个命令。 */
    uint8_t raw;
    bool ccif;          /* 1=命令已结束，0=控制器忙 */
    bool rdcolerr;      /* 读冲突 */
    bool accerr;        /* 访问错误 */
    bool fpviol;        /* 保护违规 */
    bool mgstat0;       /* 命令执行失败 */
} flash_fstat_t;

typedef struct
{
    bool simulated;
    bool busy;
    bool erase_ok;
    bool blank_ok;
    bool program_ok;
    bool verify_ok;
    uint32_t verified_bytes;
    uint8_t expected;   /* 校验失败时首个不匹配的字节 */
    uint8_t actual;
    flash_fstat_t erase;
    flash_fstat_t program;
} flash_test_flags_t;

extern volatile flash_test_flags_t g_flash_test_flags;

extern volatile boot_flash_test_status_t g_flash_test_status;
extern volatile boot_flash_result_t g_flash_test_driver_result;
extern volatile uint32_t g_flash_test_failure_address;
extern volatile uint8_t g_flash_test_readback[BOOT_FLASH_PHRASE_SIZE];

/* 只读检查：READY=空白，RETAINED=完整保留本测试图案，其余状态拒绝擦写。 */
void boot_flash_test_inspect(void);

/* 首次测试：仅空白扇区可进入，每次启动最多执行一次。正常Boot main不调用。 */
void boot_flash_test_run_once(void);

/* 可选第二步：只擦除“前8字节等于测试图案，余下全部FF”的扇区。 */
void boot_flash_test_erase_pattern_once(void);

#endif
