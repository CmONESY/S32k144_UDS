#include "boot_flash_test.h"
#include "flash_sim.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t pattern[8] = {0x12,0x34,0x56,0x78,0x9A,0xBC,0xDE,0xF0};

static void check_fault(flash_sim_fault_t fault, boot_flash_test_status_t status, uint8_t raw)
{
    g_flash_sim_fault = fault;
    flash_sim_run();
    assert(g_flash_test_status == status && !g_flash_test_flags.busy);
    assert(!g_flash_test_flags.verify_ok);
    assert(g_flash_test_flags.erase.sampled);
    if (status == BOOT_FLASH_TEST_ERASE_FAILED || status == BOOT_FLASH_TEST_ERASE_VERIFY_FAILED)
    {
        assert(!g_flash_test_flags.program.sampled && g_flash_test_flags.erase.raw == raw);
    }
    else
    {
        assert(g_flash_test_flags.erase.raw == 0x80 && g_flash_test_flags.blank_ok);
        assert(g_flash_test_flags.program.sampled && g_flash_test_flags.program.raw == raw);
    }
}

int main(void)
{
    flash_sim_run();
    if (g_flash_test_status != BOOT_FLASH_TEST_OK)
    {
        fprintf(stderr, "RAM test expected OK(8), got %d\n", (int)g_flash_test_status);
        return 1;
    }
    assert(g_flash_test_flags.simulated && !g_flash_test_flags.busy);
    assert(g_flash_test_flags.erase_ok && g_flash_test_flags.blank_ok);
    assert(g_flash_test_flags.program_ok && g_flash_test_flags.verify_ok);
    assert(g_flash_test_flags.verified_bytes == 4096 && g_flash_test_failure_address == 0U);
    assert(g_flash_test_flags.erase.ccif && g_flash_test_flags.program.ccif);
    assert(!g_flash_test_flags.program.mgstat0 && !g_flash_test_flags.program.accerr);
    for (unsigned i=0; i<8; i++) assert(g_flash_test_readback[i] == pattern[i]);
    for (unsigned i=8; i<4096; i++) assert(g_flash_sim_sector[i] == 0xFF);
    printf("RAM only: OK, FSTAT %02X/%02X, verified %lu bytes, data: ",
           g_flash_test_flags.erase.raw, g_flash_test_flags.program.raw,
           (unsigned long)g_flash_test_flags.verified_bytes);
    for (unsigned i=0; i<8; i++) printf("%02X ", g_flash_test_readback[i]);
    puts("");

    assert(boot_flash_erase_sector(0x8000) == BOOT_FLASH_RANGE);
    assert(boot_flash_erase_sector(0x7F000) == BOOT_FLASH_RANGE);
    assert(boot_flash_program_phrase(0x7E001, pattern) == BOOT_FLASH_RANGE);
    assert(boot_flash_program_phrase(0x7E000, NULL) == BOOT_FLASH_RANGE);
    assert(boot_flash_program_phrase(0x7E000, pattern) == BOOT_FLASH_COMMAND_ERROR);
    boot_flash_test_inspect();
    assert(g_flash_test_status == BOOT_FLASH_TEST_RETAINED && !g_flash_test_flags.program.sampled);
    boot_flash_test_erase_pattern_once();
    assert(g_flash_test_status == BOOT_FLASH_TEST_ERASED && g_flash_test_flags.blank_ok);
    for (unsigned i=0; i<4096; i++) assert(g_flash_sim_sector[i] == 0xFF);
    assert(boot_flash_program_phrase(0x7EFF8, pattern) == BOOT_FLASH_OK);
    assert(boot_flash_program_phrase(0x7F000, pattern) == BOOT_FLASH_RANGE);
    for (unsigned i=0; i<8; i++) assert(g_flash_sim_sector[4088+i] == pattern[i]);

    check_fault(FLASH_SIM_BUSY, BOOT_FLASH_TEST_ERASE_FAILED, 0x00);
    assert(!g_flash_test_flags.erase.ccif && g_flash_test_driver_result == BOOT_FLASH_BUSY);
    check_fault(FLASH_SIM_PROTECTED, BOOT_FLASH_TEST_ERASE_FAILED, 0x90);
    assert(g_flash_test_flags.erase.fpviol);
    check_fault(FLASH_SIM_ACCESS_ERROR, BOOT_FLASH_TEST_PROGRAM_FAILED, 0xA0);
    assert(g_flash_test_flags.program.accerr);
    check_fault(FLASH_SIM_READ_COLLISION, BOOT_FLASH_TEST_PROGRAM_FAILED, 0xC0);
    assert(g_flash_test_flags.program.rdcolerr);
    check_fault(FLASH_SIM_COMMAND_FAILED, BOOT_FLASH_TEST_PROGRAM_FAILED, 0x81);
    assert(g_flash_test_flags.program.mgstat0);
    check_fault(FLASH_SIM_ERASE_MISMATCH, BOOT_FLASH_TEST_ERASE_VERIFY_FAILED, 0x80);
    assert(g_flash_test_failure_address == 0x7EFFF && g_flash_test_flags.expected == 0xFF);
    check_fault(FLASH_SIM_PROGRAM_MISMATCH, BOOT_FLASH_TEST_VERIFY_FAILED, 0x80);
    assert(g_flash_test_failure_address == 0x7E003 && g_flash_test_flags.expected == 0x78);
    assert(g_flash_test_flags.verified_bytes == 3 && g_flash_test_flags.actual == 0);
    g_flash_sim_fault = FLASH_SIM_UNKNOWN_DATA;
    flash_sim_run();
    assert(g_flash_test_status == BOOT_FLASH_TEST_NOT_BLANK && g_flash_sim_sector[100] == 0);
    assert(g_flash_test_failure_address == 0x7E064 && g_flash_test_flags.expected == 0xFF);
    assert(g_flash_test_flags.actual == 0);
    assert(!g_flash_test_flags.erase.sampled);
    g_flash_sim_fault = FLASH_SIM_APP_B;
    flash_sim_run();
    assert(g_flash_test_status == BOOT_FLASH_TEST_APP_B_PRESENT && !g_flash_test_flags.erase.sampled);
    assert(g_flash_test_failure_address == 0x44000 && g_flash_test_flags.expected == 0xFF);
    g_flash_sim_fault = FLASH_SIM_NORMAL;
    flash_sim_run();
    assert(g_flash_test_flags.verify_ok && g_flash_test_failure_address == 0U);
    puts("Passed: range, alignment, repeat, cleanup, fault injection and recovery");
    return 0;
}
