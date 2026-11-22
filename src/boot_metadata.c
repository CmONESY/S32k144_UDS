#include "boot_metadata.h"
#include "boot_layout.h"

#include "device_registers.h"
#include "osif.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define EEE_BACKUP_ALL_0 0x04U
#define EEE_BACKUP_ALL_1 0x08U
#define EEE_RECORD_STRIDE 0x40U
#define EEE_READY_TIMEOUT_MS 1000U
#define EEE_COMMIT_MARKER 0x45454531U
#define EEE_ERROR_FLAGS (FTFC_FSTAT_ACCERR_MASK | FTFC_FSTAT_FPVIOL_MASK | \
                         FTFC_FSTAT_RDCOLERR_MASK)

/* FlexRAM 中的两份记录相距 64 字节，FTFC 在 E-Flash 管理底层记录。 */
typedef struct
{
    uint32_t sequence;
    boot_metadata_t metadata;
    uint32_t crc;
    uint32_t commit;
} eee_record_t;

boot_metadata_t g_boot_metadata;
volatile boot_metadata_status_t g_boot_metadata_status = BOOT_METADATA_UNAVAILABLE;

static uint32_t record_sequence;
static int active_record = -1;

static bool eee_partition_configured(void)
{
    const uint32_t depart = (SIM->FCFG1 & SIM_FCFG1_DEPART_MASK) >>
                            SIM_FCFG1_DEPART_SHIFT;

    return depart == EEE_BACKUP_ALL_0 || depart == EEE_BACKUP_ALL_1;
}

static bool eee_wait_ready(void)
{
    const uint32_t start_ms = OSIF_GetMilliseconds();

    while ((FTFC->FCNFG & FTFC_FCNFG_EEERDY_MASK) == 0U ||
           (FTFC->FSTAT & FTFC_FSTAT_CCIF_MASK) == 0U)
    {
        if ((uint32_t)(OSIF_GetMilliseconds() - start_ms) >= EEE_READY_TIMEOUT_MS)
        {
            return false;
        }
    }

    return true;
}

static volatile uint32_t *record_words(unsigned index)
{
    return (volatile uint32_t *)(uintptr_t)(FEATURE_FLS_FLEX_RAM_START_ADDRESS +
                                           index * EEE_RECORD_STRIDE);
}

static uint32_t record_crc(const eee_record_t *record)
{
    const uint8_t *bytes = (const uint8_t *)record;
    uint32_t crc = UINT32_C(0xFFFFFFFF);

    for (size_t i = 0U; i < offsetof(eee_record_t, crc); i++)
    {
        crc ^= bytes[i];
        for (unsigned bit = 0U; bit < 8U; bit++)
        {
            const uint32_t low_bit = crc & 1U;
            crc >>= 1U;
            if (low_bit != 0U)
            {
                crc ^= UINT32_C(0xEDB88320);
            }
        }
    }

    return ~crc;
}

static bool slot_valid(const boot_metadata_t *metadata, uint32_t slot)
{
    switch (slot)
    {
        case BOOT_SLOT_NONE:
            return true;
        case BOOT_SLOT_A:
            return metadata->app_a_length > 0U;
        case BOOT_SLOT_B:
            return metadata->app_b_length > 0U;
        default:
            return false;
    }
}

static bool metadata_valid(const boot_metadata_t *metadata)
{
    return metadata->app_a_length <= APP_SLOT_SIZE &&
           metadata->app_b_length <= APP_SLOT_SIZE &&
           slot_valid(metadata, metadata->active_slot) &&
           slot_valid(metadata, metadata->pending_slot) &&
           (metadata->pending_slot == BOOT_SLOT_NONE ||
            metadata->pending_slot != metadata->active_slot);
}

static bool read_record(unsigned index, eee_record_t *record)
{
    const volatile uint32_t *source = record_words(index);
    uint8_t *bytes = (uint8_t *)record;

    for (size_t offset = 0U; offset < sizeof(*record); offset += sizeof(uint32_t))
    {
        const uint32_t value = source[offset / sizeof(uint32_t)];
        memcpy(&bytes[offset], &value, sizeof(value));
    }

    return record->commit == EEE_COMMIT_MARKER &&
           record->crc == record_crc(record) && metadata_valid(&record->metadata);
}

void boot_metadata_init(void)
{
    eee_record_t first;
    eee_record_t second;

    g_boot_metadata_status = BOOT_METADATA_UNAVAILABLE;
    memset(&g_boot_metadata, 0, sizeof(g_boot_metadata));
    active_record = -1;
    record_sequence = 0U;

    if (!eee_partition_configured() || !eee_wait_ready())
    {
        return;
    }

    const bool first_valid = read_record(0U, &first);
    const bool second_valid = read_record(1U, &second);
    if (!first_valid && !second_valid)
    {
        g_boot_metadata_status = BOOT_METADATA_NO_RECORD;
        return;
    }

    /* 序号允许回绕，两份有效记录的序号距离应远小于 2^31。 */
    const uint32_t distance = second.sequence - first.sequence;
    if (second_valid && (!first_valid ||
        (distance != 0U && distance < UINT32_C(0x80000000))))
    {
        active_record = 1;
        record_sequence = second.sequence;
        g_boot_metadata = second.metadata;
    }
    else
    {
        active_record = 0;
        record_sequence = first.sequence;
        g_boot_metadata = first.metadata;
    }

    g_boot_metadata_status = BOOT_METADATA_OK;
}

static bool eee_write_word(volatile uint32_t *destination, uint32_t value)
{
    if (!eee_wait_ready())
    {
        return false;
    }

    /* FSTAT 错误位写 1 清除。每个对齐的 32 位写触发一次 EEE 更新。 */
    FTFC->FSTAT = EEE_ERROR_FLAGS;
    *destination = value;

    return eee_wait_ready() && (FTFC->FSTAT & EEE_ERROR_FLAGS) == 0U &&
           *destination == value;
}

boot_metadata_status_t boot_metadata_save(const boot_metadata_t *metadata)
{
    if (metadata == NULL || !metadata_valid(metadata))
    {
        return BOOT_METADATA_INVALID;
    }

    if (g_boot_metadata_status == BOOT_METADATA_UNAVAILABLE)
    {
        return BOOT_METADATA_UNAVAILABLE;
    }

    const unsigned index = active_record == 0 ? 1U : 0U;
    volatile uint32_t *destination = record_words(index);
    const size_t commit_offset = offsetof(eee_record_t, commit);
    const size_t commit_index = commit_offset / sizeof(uint32_t);

    eee_record_t record = {0};
    record.sequence = record_sequence + 1U;
    record.metadata = *metadata;
    record.crc = record_crc(&record);

    /* 旧记录保留。先让目标副本无效，再写内容和 CRC，最后写提交标记。 */
    if (!eee_write_word(&destination[commit_index], 0U))
    {
        return BOOT_METADATA_IO_ERROR;
    }

    const uint8_t *bytes = (const uint8_t *)&record;
    for (size_t offset = 0U; offset < commit_offset; offset += sizeof(uint32_t))
    {
        uint32_t value;
        memcpy(&value, &bytes[offset], sizeof(value));
        if (!eee_write_word(&destination[offset / sizeof(uint32_t)], value))
        {
            return BOOT_METADATA_IO_ERROR;
        }
    }

    if (!eee_write_word(&destination[commit_index], EEE_COMMIT_MARKER))
    {
        return BOOT_METADATA_IO_ERROR;
    }

    active_record = (int)index;
    record_sequence = record.sequence;
    g_boot_metadata = record.metadata;
    g_boot_metadata_status = BOOT_METADATA_OK;
    return BOOT_METADATA_OK;
}
