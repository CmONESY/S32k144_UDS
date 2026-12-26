#include "boot_flash.h"
#include "boot_layout.h"

#if defined(BOOT_FLASH_SIMULATION) && BOOT_FLASH_SIMULATION
#error "The simulator must never link the real FTFC driver."
#endif

#include "device_registers.h"

#include <stdbool.h>
#include <stddef.h>

#define FTFC_ERASE_SECTOR_COMMAND 0x09U
#define FTFC_PROGRAM_PHRASE_COMMAND 0x07U
#define FTFC_CLEARABLE_ERRORS (FTFC_FSTAT_ACCERR_MASK | FTFC_FSTAT_FPVIOL_MASK | \
                               FTFC_FSTAT_RDCOLERR_MASK)

volatile uint8_t g_boot_flash_fstat;

/* 启动文件在复位时把 .code_ram 的内容复制到片上 SRAM。 */
__attribute__((section(".code_ram"), noinline, used))
static uint8_t flash_launch_from_sram(void)
{
    /* 从写 CCIF 到命令完成不能读取同一 PFlash 块，包括不能调用 Flash 函数。 */
    FTFC->FSTAT = FTFC_FSTAT_CCIF_MASK;

    uint8_t status;
    do
    {
        status = FTFC->FSTAT;
    } while ((status & FTFC_FSTAT_CCIF_MASK) == 0U);

    return status;
}

static bool app_address_valid(uint32_t address, uint32_t alignment)
{
    return address >= APP_A_START && address <= PFLASH_END - alignment &&
           (address & (alignment - 1U)) == 0U;
}

static boot_flash_result_t flash_command(uint32_t address, uint8_t command,
                                          const uint8_t *data)
{
    uint32_t saved_primask;
    __asm volatile ("mrs %0, primask\n\tcpsid i" : "=r" (saved_primask) :: "memory");

    g_boot_flash_fstat = FTFC->FSTAT;
    if ((g_boot_flash_fstat & FTFC_FSTAT_CCIF_MASK) == 0U)
    {
        __asm volatile ("msr primask, %0" :: "r" (saved_primask) : "memory");
        return BOOT_FLASH_BUSY;
    }

    FTFC->FSTAT = FTFC_CLEARABLE_ERRORS;
    /* FCCOB0～3 在 SDK 寄存器字节数组中按 3、2、1、0 排列。 */
    FTFC->FCCOB[3] = command;
    FTFC->FCCOB[2] = (uint8_t)(address >> 16);
    FTFC->FCCOB[1] = (uint8_t)(address >> 8);
    FTFC->FCCOB[0] = (uint8_t)address;

    if (data != NULL)
    {
        for (unsigned i = 0U; i < BOOT_FLASH_PHRASE_SIZE; i++)
        {
            FTFC->FCCOB[4U + i] = data[i];
        }
    }

    const uint8_t result = flash_launch_from_sram();
    g_boot_flash_fstat = result;

    /* 清掉旧的 PFlash 缓存内容，后续读回才会看到刚写入的数据。 */
    if ((LMEM->PCCCR & LMEM_PCCCR_ENCACHE_MASK) != 0U)
    {
        LMEM->PCCCR |= LMEM_PCCCR_INVW0_MASK | LMEM_PCCCR_INVW1_MASK |
                       LMEM_PCCCR_GO_MASK;
        while ((LMEM->PCCCR & LMEM_PCCCR_GO_MASK) != 0U)
        {
        }
    }
    __asm volatile ("dsb\n\tisb" ::: "memory");
    __asm volatile ("msr primask, %0" :: "r" (saved_primask) : "memory");

    if ((result & (FTFC_CLEARABLE_ERRORS | FTFC_FSTAT_MGSTAT0_MASK)) != 0U)
    {
        return BOOT_FLASH_COMMAND_ERROR;
    }

    return BOOT_FLASH_OK;
}

boot_flash_result_t boot_flash_erase_sector(uint32_t address)
{
    if (!app_address_valid(address, BOOT_FLASH_SECTOR_SIZE))
    {
        return BOOT_FLASH_RANGE;
    }

    return flash_command(address, FTFC_ERASE_SECTOR_COMMAND, NULL);
}

boot_flash_result_t boot_flash_program_phrase(uint32_t address,
                                              const uint8_t data[BOOT_FLASH_PHRASE_SIZE])
{
    if (data == NULL || !app_address_valid(address, BOOT_FLASH_PHRASE_SIZE))
    {
        return BOOT_FLASH_RANGE;
    }

    /* 保存待写内容，方便命令结束后验证，不依赖调用者缓冲区的位置。 */
    uint8_t expected[BOOT_FLASH_PHRASE_SIZE];
    for (unsigned i = 0U; i < BOOT_FLASH_PHRASE_SIZE; i++)
    {
        expected[i] = data[i];
    }

    const boot_flash_result_t result = flash_command(address, FTFC_PROGRAM_PHRASE_COMMAND,
                                                      expected);
    if (result != BOOT_FLASH_OK)
    {
        return result;
    }

    const volatile uint8_t *programmed = (const volatile uint8_t *)(uintptr_t)address;
    for (unsigned i = 0U; i < BOOT_FLASH_PHRASE_SIZE; i++)
    {
        if (programmed[i] != expected[i])
        {
            return BOOT_FLASH_VERIFY_ERROR;
        }
    }

    return BOOT_FLASH_OK;
}
