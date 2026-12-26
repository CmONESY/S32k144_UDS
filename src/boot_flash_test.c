#include "boot_flash_test.h"
#include "boot_layout.h"

#include <stdbool.h>

#if BOOT_FLASH_SIMULATION
#include "flash_sim.h"
#endif

volatile flash_test_flags_t g_flash_test_flags;

#if BOOT_FLASH_TEST_ENABLE
#if !BOOT_FLASH_TEST_SECTOR_CONFIRMED
#error "Confirm the reserved test sector before enabling Flash tests."
#endif
#if BOOT_FLASH_TEST_ADDRESS != BOOT_FLASH_SMOKE_SECTOR
#error "Only the dedicated 0x7E000 smoke sector is allowed."
#endif
#endif

#if BOOT_FLASH_TEST_ENABLE || BOOT_FLASH_SIMULATION
#if (BOOT_FLASH_TEST_ADDRESS <= APP_B_START) || \
    (BOOT_FLASH_TEST_ADDRESS > (PFLASH_END - BOOT_FLASH_SECTOR_SIZE)) || \
    ((BOOT_FLASH_TEST_ADDRESS % BOOT_FLASH_SECTOR_SIZE) != 0U)
#error "Flash test must use one aligned App B sector, outside Boot and App A."
#endif

/* 非对称图案可发现字节顺序错误；余下4096-8字节必须保持FF。 */
static const uint8_t test_pattern[BOOT_FLASH_PHRASE_SIZE] =
    {0x12U, 0x34U, 0x56U, 0x78U, 0x9AU, 0xBCU, 0xDEU, 0xF0U};
static bool write_attempted;
static bool erase_attempted;

static const volatile uint8_t *test_sector(void)
{
#if BOOT_FLASH_SIMULATION
    return g_flash_sim_sector;
#else
    return (const volatile uint8_t *)(uintptr_t)BOOT_FLASH_TEST_ADDRESS;
#endif
}

/* S32K144 FTFC_FSTAT，位 7 / 6 / 5 / 4 / 0。只解码快照，不写寄存器。 */
static flash_fstat_t decode_fstat(uint8_t raw)
{
    flash_fstat_t flags = {
        .sampled = true, .raw = raw,
        .ccif = (raw & 0x80U) != 0U, .rdcolerr = (raw & 0x40U) != 0U,
        .accerr = (raw & 0x20U) != 0U, .fpviol = (raw & 0x10U) != 0U,
        .mgstat0 = (raw & 0x01U) != 0U
    };
    return flags;
}

static void read_first_phrase(void)
{
    const volatile uint8_t *sector = test_sector();
    for (uint32_t i = 0U; i < BOOT_FLASH_PHRASE_SIZE; i++)
    {
        g_flash_test_readback[i] = sector[i];
    }
}

/* 擦除后全区应为 FF。写入后仅前 8 字节允许改变。 */
static bool verify_sector(bool programmed)
{
    const volatile uint8_t *sector = test_sector();
    g_flash_test_flags.verified_bytes = 0U;
    for (uint32_t i = 0U; i < BOOT_FLASH_SECTOR_SIZE; i++)
    {
        const uint8_t expected = programmed && i < BOOT_FLASH_PHRASE_SIZE ? test_pattern[i] : 0xFFU;
        const uint8_t actual = sector[i];
        if (actual != expected)
        {
            g_flash_test_flags.verified_bytes = i;
            g_flash_test_flags.expected = expected;
            g_flash_test_flags.actual = actual;
            g_flash_test_failure_address = BOOT_FLASH_TEST_ADDRESS + i;
            return false;
        }
    }
    g_flash_test_flags.verified_bytes = BOOT_FLASH_SECTOR_SIZE;
    return true;
}

static bool erase_and_verify(void)
{
    g_flash_test_flags.busy = true;
    g_flash_test_status = BOOT_FLASH_TEST_ERASING;
    g_flash_test_driver_result = boot_flash_erase_sector(BOOT_FLASH_TEST_ADDRESS);
    g_flash_test_flags.erase = decode_fstat(g_boot_flash_fstat);
    if (g_flash_test_driver_result != BOOT_FLASH_OK)
    {
        g_flash_test_failure_address = BOOT_FLASH_TEST_ADDRESS;
        g_flash_test_status = BOOT_FLASH_TEST_ERASE_FAILED;
        g_flash_test_flags.busy = false;
        return false;
    }
    g_flash_test_flags.erase_ok = true;
    read_first_phrase();
    if (!verify_sector(false))
    {
        g_flash_test_status = BOOT_FLASH_TEST_ERASE_VERIFY_FAILED;
        g_flash_test_flags.busy = false;
        return false;
    }
    g_flash_test_flags.blank_ok = true;
    return true;
}
#endif

volatile boot_flash_test_status_t g_flash_test_status = BOOT_FLASH_TEST_DISABLED;
volatile boot_flash_result_t g_flash_test_driver_result = BOOT_FLASH_OK;
volatile uint32_t g_flash_test_failure_address;
volatile uint8_t g_flash_test_readback[BOOT_FLASH_PHRASE_SIZE];

void boot_flash_test_inspect(void)
{
#if BOOT_FLASH_TEST_ENABLE || BOOT_FLASH_SIMULATION
    g_flash_test_flags = (flash_test_flags_t){ .simulated = BOOT_FLASH_SIMULATION != 0 };
    g_flash_test_failure_address = 0U;
    g_flash_test_driver_result = BOOT_FLASH_OK;

    /* App B若已有向量表，则拒绝使用其中任何区域做测试。
     * FF仅说明当前内容为空，扇区测试用途由独立构建预置确定。 */
#if BOOT_FLASH_SIMULATION
    const volatile uint8_t *app_b = g_flash_sim_vector;
#else
    const volatile uint8_t *app_b = (const volatile uint8_t *)(uintptr_t)APP_B_START;
#endif
    for (uint32_t i = 0U; i < 0x400U; i++)
    {
        if (app_b[i] != 0xFFU)
        {
            g_flash_test_failure_address = APP_B_START + i;
            g_flash_test_flags.expected = 0xFFU;
            g_flash_test_flags.actual = app_b[i];
            for (uint32_t j = 0U; j < BOOT_FLASH_PHRASE_SIZE; j++) g_flash_test_readback[j] = 0U;
            g_flash_test_status = BOOT_FLASH_TEST_APP_B_PRESENT;
            return;
        }
    }

    read_first_phrase();
    const volatile uint8_t *sector = test_sector();
    bool blank = true;
    bool known_pattern = true;
    for (uint32_t i = 0U; i < BOOT_FLASH_SECTOR_SIZE; i++)
    {
        const uint8_t value = sector[i];
        const uint8_t expected = i < BOOT_FLASH_PHRASE_SIZE ? test_pattern[i] : 0xFFU;
        if (value != 0xFFU)
        {
            if (blank) g_flash_test_failure_address = BOOT_FLASH_TEST_ADDRESS + i;
            blank = false;
        }
        if (value != expected) known_pattern = false;
    }
    if (blank)
    {
        g_flash_test_status = BOOT_FLASH_TEST_READY;
    }
    else if (known_pattern)
    {
        g_flash_test_failure_address = 0U;
        g_flash_test_status = BOOT_FLASH_TEST_RETAINED;
    }
    else
    {
        g_flash_test_flags.expected = 0xFFU;
        g_flash_test_flags.actual = sector[g_flash_test_failure_address - BOOT_FLASH_TEST_ADDRESS];
        g_flash_test_status = BOOT_FLASH_TEST_NOT_BLANK;
    }
#else
    g_flash_test_status = BOOT_FLASH_TEST_DISABLED;
#endif
}

void boot_flash_test_run_once(void)
{
#if BOOT_FLASH_TEST_ENABLE || BOOT_FLASH_SIMULATION
    if (write_attempted) return;
    write_attempted = true;

    /* 操作前重新检查；非空时返回，绝不先擦除再判断。 */
    boot_flash_test_inspect();
    if (g_flash_test_status != BOOT_FLASH_TEST_READY) return;
    if (!erase_and_verify()) return;

    g_flash_test_status = BOOT_FLASH_TEST_PROGRAMMING;
    g_flash_test_driver_result = boot_flash_program_phrase(BOOT_FLASH_TEST_ADDRESS,
                                                          test_pattern);
    g_flash_test_flags.program = decode_fstat(g_boot_flash_fstat);
    g_flash_test_flags.verified_bytes = 0U;
    if (g_flash_test_driver_result != BOOT_FLASH_OK &&
        g_flash_test_driver_result != BOOT_FLASH_VERIFY_ERROR)
    {
        g_flash_test_failure_address = BOOT_FLASH_TEST_ADDRESS;
        g_flash_test_status = BOOT_FLASH_TEST_PROGRAM_FAILED;
        g_flash_test_flags.busy = false;
        return;
    }
    /* 底层报告读回失败仍再扫描一次，定位具体字节，不把它归类为命令错误。 */
    g_flash_test_flags.program_ok = g_flash_test_driver_result == BOOT_FLASH_OK;
    read_first_phrase();
    if (!verify_sector(true) || !g_flash_test_flags.program_ok)
    {
        if (g_flash_test_failure_address == 0U) g_flash_test_failure_address = BOOT_FLASH_TEST_ADDRESS;
        g_flash_test_status = BOOT_FLASH_TEST_VERIFY_FAILED;
        g_flash_test_flags.busy = false;
        return;
    }
    g_flash_test_flags.verify_ok = true;
    g_flash_test_status = BOOT_FLASH_TEST_OK;
    g_flash_test_flags.busy = false;
#else
    g_flash_test_status = BOOT_FLASH_TEST_DISABLED;
#endif
}

void boot_flash_test_erase_pattern_once(void)
{
#if BOOT_FLASH_TEST_ENABLE || BOOT_FLASH_SIMULATION
    if (erase_attempted) return;
    erase_attempted = true;
    boot_flash_test_inspect();
    if (g_flash_test_status != BOOT_FLASH_TEST_RETAINED) return;

    /* 只清理本测试的完整图案，不能用它擦除其他非空内容。 */
    if (!erase_and_verify()) return;
    g_flash_test_status = BOOT_FLASH_TEST_ERASED;
    g_flash_test_flags.busy = false;
#else
    g_flash_test_status = BOOT_FLASH_TEST_DISABLED;
#endif
}

#if BOOT_FLASH_SIMULATION
/* 仅 RAM 模拟允许重新开始一轮。硬件测试的一次性限制不变。 */
void flash_sim_rearm(void)
{
    write_attempted = false;
    erase_attempted = false;
}
#endif
