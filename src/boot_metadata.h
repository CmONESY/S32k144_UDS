#ifndef BOOT_METADATA_H
#define BOOT_METADATA_H

#include <stdint.h>

typedef enum
{
    BOOT_SLOT_NONE = 0,
    BOOT_SLOT_A = 1,
    BOOT_SLOT_B = 2
} boot_slot_t;

typedef struct
{
    uint32_t active_slot;
    uint32_t pending_slot;
    uint32_t app_a_length;
    uint32_t app_a_crc32;
    uint32_t app_b_length;
    uint32_t app_b_crc32;
} boot_metadata_t;

typedef enum
{
    BOOT_METADATA_OK,
    BOOT_METADATA_NO_RECORD,
    BOOT_METADATA_UNAVAILABLE,
    BOOT_METADATA_INVALID,
    BOOT_METADATA_IO_ERROR
} boot_metadata_status_t;

extern boot_metadata_t g_boot_metadata;
extern volatile boot_metadata_status_t g_boot_metadata_status;

/* 在 OSIF 毫秒时基初始化后调用，从 FlexRAM 装载最近的记录。 */
void boot_metadata_init(void);

/* 供后续升级流程调用。只在主循环中使用，且不能与 PFlash 命令并发。 */
boot_metadata_status_t boot_metadata_save(const boot_metadata_t *metadata);

#endif
