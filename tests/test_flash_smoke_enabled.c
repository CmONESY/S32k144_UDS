/* 在电脑RAM中模拟Flash地址，检查未知数据保护、读回与一次触发逻辑。
 * 这里使用的擦写替身只修改当前进程的内存，不访问开发板。 */
#define _GNU_SOURCE
#include "boot_flash_test.h"
#include "boot_layout.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

static const char *scenario;
static unsigned erase_calls;
static unsigned program_calls;
volatile uint8_t g_boot_flash_fstat = 0x80U;
static const uint8_t pattern[8] = {0x12,0x34,0x56,0x78,0x9A,0xBC,0xDE,0xF0};

boot_flash_result_t boot_flash_erase_sector(uint32_t address)
{
    assert(address == BOOT_FLASH_SMOKE_SECTOR);
    erase_calls++;
    if (!strcmp(scenario, "erase-error")) return BOOT_FLASH_COMMAND_ERROR;
    memset((void *)(uintptr_t)address, 0xFF, BOOT_FLASH_SECTOR_SIZE);
    if (!strcmp(scenario, "erase-readback-error"))
        *(uint8_t *)(uintptr_t)(address + BOOT_FLASH_SECTOR_SIZE - 1U) = 0;
    return BOOT_FLASH_OK;
}

boot_flash_result_t boot_flash_program_phrase(uint32_t address, const uint8_t data[8])
{
    assert(address == BOOT_FLASH_SMOKE_SECTOR);
    program_calls++;
    if (!strcmp(scenario, "program-error")) return BOOT_FLASH_COMMAND_ERROR;
    memcpy((void *)(uintptr_t)address, data, 8);
    if (!strcmp(scenario, "program-readback-error")) *(uint8_t *)(uintptr_t)address = 0;
    if (!strcmp(scenario, "program-tail-error")) *(uint8_t *)(uintptr_t)(address + 4095U) = 0;
    if (!strcmp(scenario, "driver-verify-error"))
    {
        *(uint8_t *)(uintptr_t)(address + 3U) = 0;
        return BOOT_FLASH_VERIFY_ERROR;
    }
    return BOOT_FLASH_OK;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    scenario = argv[1];
    void *const wanted = (void *)(uintptr_t)0x40000U;
#ifdef _WIN32
    void *memory = VirtualAlloc(wanted, 0x40000U, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (memory != wanted)
    {
        MEMORY_BASIC_INFORMATION info;
        fprintf(stderr, "VirtualAlloc failed: result=%p error=%lu\n", memory, (unsigned long)GetLastError());
        if (VirtualQuery(wanted, &info, sizeof(info)))
            fprintf(stderr, "Region base=%p size=%lu state=%lu\n", info.BaseAddress,
                    (unsigned long)info.RegionSize, (unsigned long)info.State);
    }
#else
    void *memory = mmap(wanted, 0x40000U, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
#endif
    assert(memory == wanted);
    memset(memory, 0xFF, 0x40000U);
    uint8_t *sector = (uint8_t *)(uintptr_t)BOOT_FLASH_SMOKE_SECTOR;
    uint8_t *tail = (uint8_t *)(uintptr_t)0x7F000U;
    *tail = 0xA5; /* 别的扇区有数据也不能被修改。 */
    if (!strcmp(scenario, "unknown-data")) sector[0x123] = 0;
    if (!strcmp(scenario, "retained")) memcpy(sector, pattern, 8);
    if (!strcmp(scenario, "app-b-present")) *(uint8_t *)(uintptr_t)APP_B_START = 0;

    boot_flash_test_inspect();
    assert(erase_calls == 0 && program_calls == 0); /* 启动检查是只读。 */
    if (!strcmp(scenario, "unknown-data"))
    {
        boot_flash_test_run_once();
        boot_flash_test_erase_pattern_once();
        assert(g_flash_test_status == BOOT_FLASH_TEST_NOT_BLANK);
        assert(g_flash_test_failure_address == BOOT_FLASH_SMOKE_SECTOR + 0x123U);
        assert(erase_calls == 0 && program_calls == 0);
    }
    else if (!strcmp(scenario, "app-b-present"))
    {
        boot_flash_test_run_once();
        boot_flash_test_erase_pattern_once();
        assert(g_flash_test_status == BOOT_FLASH_TEST_APP_B_PRESENT);
        assert(erase_calls == 0 && program_calls == 0);
    }
    else if (!strcmp(scenario, "retained"))
    {
        assert(g_flash_test_status == BOOT_FLASH_TEST_RETAINED);
        boot_flash_test_run_once();
        assert(g_flash_test_status == BOOT_FLASH_TEST_RETAINED);
        assert(erase_calls == 0 && program_calls == 0);
        boot_flash_test_erase_pattern_once();
        assert(g_flash_test_status == BOOT_FLASH_TEST_ERASED);
        assert(erase_calls == 1 && program_calls == 0);
    }
    else
    {
        assert(g_flash_test_status == BOOT_FLASH_TEST_READY);
        boot_flash_test_run_once();
        if (!strcmp(scenario, "erase-error"))
            assert(g_flash_test_status == BOOT_FLASH_TEST_ERASE_FAILED && program_calls == 0);
        else if (!strcmp(scenario, "erase-readback-error"))
            assert(g_flash_test_status == BOOT_FLASH_TEST_ERASE_VERIFY_FAILED && program_calls == 0);
        else if (!strcmp(scenario, "program-error"))
            assert(g_flash_test_status == BOOT_FLASH_TEST_PROGRAM_FAILED);
        else if (!strcmp(scenario, "program-readback-error"))
            assert(g_flash_test_status == BOOT_FLASH_TEST_VERIFY_FAILED);
        else if (!strcmp(scenario, "program-tail-error") || !strcmp(scenario, "driver-verify-error"))
        {
            const uint32_t failed = !strcmp(scenario, "program-tail-error") ? 0x7EFFFU : 0x7E003U;
            if (g_flash_test_status != BOOT_FLASH_TEST_VERIFY_FAILED || g_flash_test_failure_address != failed)
            {
                fprintf(stderr, "Expected verify error at %lx, got status %u at %lx\n",
                    (unsigned long)failed, (unsigned)g_flash_test_status, (unsigned long)g_flash_test_failure_address);
                return 1;
            }
        }
        else
        {
            assert(!strcmp(scenario, "normal"));
            assert(g_flash_test_status == BOOT_FLASH_TEST_OK);
            assert(!memcmp(sector, pattern, 8));
            boot_flash_test_run_once();
            assert(erase_calls == 1 && program_calls == 1);
            boot_flash_test_erase_pattern_once();
            assert(g_flash_test_status == BOOT_FLASH_TEST_ERASED);
            boot_flash_test_erase_pattern_once();
            assert(erase_calls == 2 && program_calls == 1);
            for (unsigned i=0; i<BOOT_FLASH_SECTOR_SIZE; i++) assert(sector[i] == 0xFF);
        }
    }
    assert(*tail == 0xA5);
    printf("Passed: %s\n", scenario);
#ifdef _WIN32
    VirtualFree(memory, 0, MEM_RELEASE);
#else
    munmap(memory, 0x40000U);
#endif
    return 0;
}
