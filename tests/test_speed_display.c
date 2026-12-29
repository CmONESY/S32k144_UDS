#include "sdk_project_config.h"
#include "device_registers.h"
#include "speed_adc.h"
#include "oled_text.h"
#include "osif.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef TEST_APP_A
#include "app_display.h"
#define display_init app_display_init
#define display_poll app_display_poll
#define display_deinit app_display_deinit
#define TITLE "APP A"
#else
#include "boot_display.h"
#define display_init boot_display_init
#define display_poll boot_display_poll
#define display_deinit boot_display_deinit
#define TITLE "BOOT"
#endif

test_adc_t test_adc;
test_pcc_t test_pcc;
test_port_t test_port;
test_i2c_config_t lpi2c0_MasterConfig0 = {0x3C};
extern volatile status_t g_oled_status;
extern volatile uint32_t g_oled_frames;
static uint32_t now = UINT32_MAX - 50U;
static bool on, stuck, aborted;
static unsigned page;
static uint8_t screen[8][128];

uint32_t OSIF_GetMilliseconds(void) { return now; }
void OSIF_TimeDelay(uint32_t ms) { now += ms; }
status_t LPI2C_DRV_MasterInit(int i, test_i2c_config_t *cfg, int *state)
{
    assert(i == 0 && cfg->slaveAddress == 0x3C && state);
    return STATUS_SUCCESS;
}
status_t LPI2C_DRV_MasterDeinit(int i) { assert(i == 0); return STATUS_SUCCESS; }
status_t LPI2C_DRV_MasterAbortTransferData(int i)
{
    assert(i == 0);
    aborted = true;
    return STATUS_SUCCESS;
}
status_t LPI2C_DRV_MasterGetTransferStatus(int i, void *remaining)
{
    assert(i == 0 && !remaining);
    return stuck ? STATUS_BUSY : STATUS_SUCCESS;
}
status_t LPI2C_DRV_MasterSendData(int i, const uint8_t *p, unsigned n, bool stop)
{
    assert(i == 0 && stop);
    if (p[0] == 0x40) {
        assert(n == 129 && page < 8);
        memcpy(screen[page], p + 1, 128);
    } else {
        assert(p[0] == 0);
        if (n == 4) {
            assert(p[1] >= 0xB0 && p[1] <= 0xB7);
            page = p[1] - 0xB0;
        } else if (p[1] == 0xAF) on = true;
        else assert(p[1] == 0xAE);
    }
    return STATUS_SUCCESS;
}
status_t LPI2C_DRV_MasterSendDataBlocking(int i, const uint8_t *p, unsigned n,
                                         bool stop, unsigned timeout)
{
    assert(i == 0 && n == 2 && p[0] == 0 && p[1] == 0xAE && stop && timeout);
    on = false;
    return STATUS_SUCCESS;
}

static void check_adc(void)
{
    uint32_t t = UINT32_MAX - 5U;
    speed_adc_init(t);
    assert(!g_speed_valid); /* ADC 时钟缺失 */
    PCC->PCCn[PCC_ADC0_INDEX] = PCC_PCCn_CGC_MASK;
    speed_adc_poll(t += 1000U);
    assert(ADC0->SC3 & ADC_SC3_CAL_MASK);
    speed_adc_poll(t += 10U); /* 校准超时 */
    assert(!g_speed_valid);
    ADC0->SC3 = 0U;
    speed_adc_poll(t += 1000U);
    assert(ADC0->SC3 & ADC_SC3_CAL_MASK);
    ADC0->SC3 &= ~ADC_SC3_CAL_MASK;
    speed_adc_poll(t);
    assert(ADC0->CFG1 == 4U && ADC0->SC3 == 6U);
    for (unsigned raw = 0; raw <= 4095U; ++raw) {
        assert(ADC0->SC1[0] == 2U);
        ADC0->R[0] = raw;
        ADC0->SC1[0] |= ADC_SC1_COCO_MASK;
        speed_adc_poll(t + 1U);
        unsigned expected = (unsigned)(raw * 240.0 / 4095.0 + 0.5);
        assert(g_speed_valid && g_adc_raw == raw && g_speed_kmh == expected);
        char actual[11], reference[16];
        oled_format_speed(actual, g_speed_kmh);
        snprintf(reference, sizeof(reference), "%u KM/H", expected);
        assert(strcmp(actual, reference) == 0);
        speed_adc_poll(t += 20U);
    }
    speed_adc_poll(t += 10U); /* 转换超时，旧值不能再用于显示 */
    assert(!g_speed_valid);
    speed_adc_poll(t += 1000U);
    ADC0->SC3 &= ~ADC_SC3_CAL_MASK;
    speed_adc_poll(t);
    ADC0->R[0] = 2048;
    ADC0->SC1[0] |= ADC_SC1_COCO_MASK;
    speed_adc_poll(t + 1U);
    assert(g_speed_valid && g_speed_kmh == 120U);
}

static void tick(unsigned ms, uint8_t session, bool unlocked)
{
    while (ms--) display_poll(now++, session, unlocked);
}
static void check_rows(const char *title, const char *session, const char *access, const char *speed)
{
    const char *rows[] = { title, session, access, speed };
    assert(on && g_oled_status == STATUS_SUCCESS);
    for (unsigned i = 0; i < 8; ++i) {
        uint8_t expected[128];
        oled_render_page(expected, rows[i / 2U], i);
        assert(memcmp(screen[i], expected, 128) == 0);
    }
}

#if BOOT_PHOTO_DEMO
static bool pressed;

uint32_t PINS_DRV_ReadPins(int port)
{
    assert(port == KEY2_PORT);
    return pressed ? 0U : 1UL << KEY2_PIN;
}

static void hold_key(bool down, unsigned ms)
{
    pressed = down;
    tick(ms, 0U, false);   /* 模拟没有可用的 CAN 会话。 */
}

int main(void)
{
    check_adc();
    g_speed_valid = false;
    pressed = true;         /* 上电时已按住，不应翻页。 */
    display_init();
    hold_key(true, 250);
    hold_key(false, 50);
    hold_key(true, 18);
    hold_key(false, 150);
    check_rows("BOOT DEMO", "DEFAULT", "LOCKED", "82 KM/H");

    hold_key(true, 1800);   /* 长按仅翻一屏。 */
    hold_key(false, 8);
    hold_key(true, 30);
    hold_key(false, 150);
    check_rows("BOOT DEMO", "PROGRAM", "UNLOCKED", "54 KM/H");
    tick(61000, 1, false);  /* 超过 S3，预设画面不随真实状态改变。 */
    check_rows("BOOT DEMO", "PROGRAM", "UNLOCKED", "54 KM/H");

    hold_key(true, 30);
    hold_key(false, 200);
    check_rows("APP A DEMO", "DEFAULT", "LOCKED", "54 KM/H");
    hold_key(true, 30);
    hold_key(false, 200);
    check_rows("APP A DEMO", "DEFAULT", "LOCKED", "120 KM/H");
    hold_key(true, 30);
    hold_key(false, 200);
    check_rows("BOOT DEMO", "DEFAULT", "LOCKED", "82 KM/H");
    speed_adc_deinit();
    display_deinit();
    assert(!on);
    puts("KEY2 PASS: 4 OLED scenes, debounce, held key, 61s hold, wrap to first scene");
    return 0;
}
#else
static void check_screen(const char *session, const char *access, const char *speed)
{
    check_rows(TITLE, session, access, speed);
}

int main(int argc, char **argv)
{
    check_adc();
    display_init();
    tick(125, 1, false);
    assert(g_oled_frames == 1);
    check_screen("DEFAULT", "LOCKED", "120 KM/H");
    uint8_t example[8][128];
    memcpy(example, screen, sizeof(example));
    tick(200, 2, true);
    check_screen("PROGRAM", "UNLOCKED", "120 KM/H");
#ifndef TEST_APP_A
    /* 两张独立的电脑端样例，Boot 取解锁后画面，App A 取初始画面。 */
    memcpy(example, screen, sizeof(example));
#endif
    if (argc == 2) {
        FILE *out = fopen(argv[1], "wb");
        assert(out && fwrite(example, 1, sizeof(example), out) == sizeof(example));
        fclose(out);
    }
    g_speed_kmh = 0U;
    tick(200, 1, false);
    check_screen("DEFAULT", "LOCKED", "0 KM/H");
    g_speed_kmh = 240U;
    tick(200, 1, false);
    check_screen("DEFAULT", "LOCKED", "240 KM/H");
    g_speed_valid = false;
    tick(200, 0, false);
    check_screen("CAN ERROR", "LOCKED", "--- KM/H");
    stuck = true;
    tick(200, 1, false);
    assert(aborted && g_oled_status == STATUS_TIMEOUT);
    stuck = false;
    tick(1350, 1, false);
    check_screen("DEFAULT", "LOCKED", "--- KM/H");
    speed_adc_deinit();
    display_deinit();
    assert(!on && ADC0->SC1[0] == 31U);
    puts(TITLE " PASS: 4096 codes, formatted speeds, ADC and I2C timeouts/recovery, OLED pages, wrap, shutdown");
    return 0;
}
#endif
