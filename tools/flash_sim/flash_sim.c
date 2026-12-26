/* 仅用于电脑或开发板 SRAM 模拟。这个文件替代 boot_flash.c，
 * 逻辑地址只参与范围检查和计算数组下标，绝不转换为物理指针。 */
#include "flash_sim.h"

#include <stddef.h>

#if !BOOT_FLASH_SIMULATION || BOOT_FLASH_TEST_ENABLE
#error "Compile this driver only in the isolated SRAM simulator."
#endif

volatile flash_sim_fault_t g_flash_sim_fault;
volatile uint8_t g_flash_sim_sector[BOOT_FLASH_SECTOR_SIZE];
volatile uint8_t g_flash_sim_vector[0x400U];
volatile uint32_t g_flash_sim_runs;
volatile uint8_t g_boot_flash_fstat;

static boot_flash_result_t reject_command(uint8_t status)
{
    g_boot_flash_fstat = status;
    return BOOT_FLASH_COMMAND_ERROR;
}

boot_flash_result_t boot_flash_erase_sector(uint32_t address)
{
    if (address != BOOT_FLASH_SMOKE_SECTOR) return BOOT_FLASH_RANGE;
    g_boot_flash_fstat = 0U;  /* CCIF=0，命令忙 */
    if (g_flash_sim_fault == FLASH_SIM_BUSY) return BOOT_FLASH_BUSY;
    if (g_flash_sim_fault == FLASH_SIM_PROTECTED) return reject_command(0x90U);

    for (uint32_t i = 0U; i < BOOT_FLASH_SECTOR_SIZE; i++)
    {
        g_flash_sim_sector[i] = 0xFFU;
    }
    if (g_flash_sim_fault == FLASH_SIM_ERASE_MISMATCH)
    {
        g_flash_sim_sector[BOOT_FLASH_SECTOR_SIZE - 1U] = 0U;
    }
    g_boot_flash_fstat = 0x80U;
    return BOOT_FLASH_OK;
}

boot_flash_result_t boot_flash_program_phrase(uint32_t address,
                                              const uint8_t data[BOOT_FLASH_PHRASE_SIZE])
{
    if (data == NULL || address < BOOT_FLASH_SMOKE_SECTOR ||
        address > BOOT_FLASH_SMOKE_SECTOR + BOOT_FLASH_SECTOR_SIZE - BOOT_FLASH_PHRASE_SIZE ||
        (address % BOOT_FLASH_PHRASE_SIZE) != 0U)
    {
        return BOOT_FLASH_RANGE;
    }
    const uint32_t offset = address - BOOT_FLASH_SMOKE_SECTOR;
    g_boot_flash_fstat = 0U;
    if (g_flash_sim_fault == FLASH_SIM_ACCESS_ERROR) return reject_command(0xA0U);
    if (g_flash_sim_fault == FLASH_SIM_READ_COLLISION) return reject_command(0xC0U);
    if (g_flash_sim_fault == FLASH_SIM_COMMAND_FAILED) return reject_command(0x81U);

    /* 整个 Phrase 为空才允许编程，避免写到一半才发现目标非空。 */
    for (uint32_t i = 0U; i < BOOT_FLASH_PHRASE_SIZE; i++)
    {
        if (g_flash_sim_sector[offset + i] != 0xFFU) return reject_command(0x81U);
    }
    for (uint32_t i = 0U; i < BOOT_FLASH_PHRASE_SIZE; i++)
    {
        g_flash_sim_sector[offset + i] = data[i];
    }
    if (g_flash_sim_fault == FLASH_SIM_PROGRAM_MISMATCH) g_flash_sim_sector[offset + 3U] = 0U;
    g_boot_flash_fstat = 0x80U;
    return BOOT_FLASH_OK;
}

void flash_sim_run(void)
{
    /* 每轮模拟一个新扇区。硬件测试从不执行这里的初始化。 */
    flash_sim_rearm();
    g_boot_flash_fstat = 0x80U;
    for (uint32_t i = 0U; i < sizeof(g_flash_sim_sector); i++) g_flash_sim_sector[i] = 0xFFU;
    for (uint32_t i = 0U; i < sizeof(g_flash_sim_vector); i++) g_flash_sim_vector[i] = 0xFFU;
    if (g_flash_sim_fault == FLASH_SIM_UNKNOWN_DATA) g_flash_sim_sector[100U] = 0U;
    if (g_flash_sim_fault == FLASH_SIM_APP_B) g_flash_sim_vector[0] = 0U;

    boot_flash_test_run_once();
    g_flash_sim_runs++;
}
