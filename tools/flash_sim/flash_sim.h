#ifndef FLASH_SIM_H
#define FLASH_SIM_H

#include "boot_flash_test.h"

typedef enum
{
    FLASH_SIM_NORMAL = 0,
    FLASH_SIM_BUSY,
    FLASH_SIM_PROTECTED,
    FLASH_SIM_ACCESS_ERROR,
    FLASH_SIM_READ_COLLISION,
    FLASH_SIM_COMMAND_FAILED,
    FLASH_SIM_ERASE_MISMATCH,
    FLASH_SIM_PROGRAM_MISMATCH,
    FLASH_SIM_UNKNOWN_DATA,
    FLASH_SIM_APP_B
} flash_sim_fault_t;

extern volatile flash_sim_fault_t g_flash_sim_fault;
extern volatile uint8_t g_flash_sim_sector[BOOT_FLASH_SECTOR_SIZE];
extern volatile uint8_t g_flash_sim_vector[0x400U];
extern volatile uint32_t g_flash_sim_runs;

void flash_sim_rearm(void);
void flash_sim_run(void);

#endif
