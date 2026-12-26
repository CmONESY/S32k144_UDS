#ifndef BOOT_FLASH_H
#define BOOT_FLASH_H

#include <stdint.h>

#define BOOT_FLASH_SECTOR_SIZE 4096U
#define BOOT_FLASH_PHRASE_SIZE 8U

typedef enum
{
    BOOT_FLASH_OK,
    BOOT_FLASH_RANGE,
    BOOT_FLASH_BUSY,
    BOOT_FLASH_COMMAND_ERROR,
    BOOT_FLASH_VERIFY_ERROR
} boot_flash_result_t;

/* 保留最近一次命令结束时的原始 FSTAT，方便上板排查 ACCERR 等标志。 */
extern volatile uint8_t g_boot_flash_fstat;

/* 低层操作仅允许 App A/B 地址。上层必须确认目标是可更新的槽位。 */
boot_flash_result_t boot_flash_erase_sector(uint32_t address);

/* 调用者应先擦除扇区，并确保同一个 Phrase 只编程一次。 */
boot_flash_result_t boot_flash_program_phrase(uint32_t address,
                                              const uint8_t data[BOOT_FLASH_PHRASE_SIZE]);

#endif
