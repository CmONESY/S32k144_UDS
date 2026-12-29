#include "boot_display.h"
#include "oled_text.h"
#include "speed_adc.h"
#include "sdk_project_config.h"
#include "osif.h"

/* 正常构建显示真实状态。仅拍照固件用 -DBOOT_PHOTO_DEMO=1 启用 KEY2。 */
#ifndef BOOT_PHOTO_DEMO
#define BOOT_PHOTO_DEMO 0
#endif

/* 仅在 Boot 中使用。SSD1306 128x64，地址由 S32DS 主机配置指定 (0x3C)。 */
static lpi2c_master_state_t iic_state;
volatile status_t g_iic_status = STATUS_ERROR;
volatile status_t g_oled_status = STATUS_ERROR;
volatile uint32_t g_oled_frames;

static const uint8_t init_cmd[] = {
    0x00, 0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
    0x8D, 0x14, 0x20, 0x02, /* 电荷泵开启，页寻址 */
    0xA1, 0xC8, 0xDA, 0x12, 0x81, 0x7F, 0xD9, 0xF1,
    0xDB, 0x40, 0xA4, 0xA6
};
static const uint8_t show_cmd[] = {0x00, 0xAF};
static const uint8_t off_cmd[] = {0x00, 0xAE};

/* 中断异步发送期间，缓冲区必须一直有效。 */
static uint8_t cursor[] = {0x00, 0xB0, 0x00, 0x10};
static uint8_t line[129] = {0x40};
#if BOOT_PHOTO_DEMO
/* 只替换 OLED 文本。四屏都运行在 Boot，不能把预设画面当作 UDS 应答。 */
static const char *const scenes[][4] = {
    { "BOOT DEMO",  "DEFAULT", "LOCKED",   "82 KM/H"  },
    { "BOOT DEMO",  "PROGRAM", "UNLOCKED", "54 KM/H"  },
    { "APP A DEMO", "DEFAULT", "LOCKED",   "54 KM/H"  },
    { "APP A DEMO", "DEFAULT", "LOCKED",   "120 KM/H" }
};
static const char *const *rows;
static unsigned scene;
static bool key2_candidate, key2_stable;
static uint32_t key2_changed_at;

/* KEY2 接 PTC13，按下为低电平。只在稳定按下时换页，长按不连翻。 */
static bool key2_pressed(void)
{
    return (PINS_DRV_ReadPins(KEY2_PORT) & (1UL << KEY2_PIN)) == 0U;
}

static void key2_poll(uint32_t now)
{
    const bool pressed = key2_pressed();
    if (pressed != key2_candidate) {
        key2_candidate = pressed;
        key2_changed_at = now;
    }
    if (key2_candidate != key2_stable && now - key2_changed_at >= 20U) {
        key2_stable = key2_candidate;
        if (key2_stable) {
            scene = (scene + 1U) % (sizeof(scenes) / sizeof(scenes[0]));
        }
    }
}
#else
static char speed_text[11];
static const char *rows[4];
#endif
static uint8_t page;
static uint32_t last_ms;
static bool sending;
static bool first_frame;
typedef enum { POWER_UP, SET_PAGE, SEND_PAGE, SHOW, FINISHED, IDLE, RETRY } display_step_t;
static display_step_t step;

static void lpi2c_init(void)
{
    g_iic_status = LPI2C_DRV_MasterInit(INST_LPI2C0, &lpi2c0_MasterConfig0, &iic_state);
}

void boot_display_init(void)
{
    OSIF_TimeDelay(0U); /* CAN 初始化失败时仍建立毫秒时基。 */
    lpi2c_init();
    step = POWER_UP;
    last_ms = OSIF_GetMilliseconds();
#if BOOT_PHOTO_DEMO
    scene = 0U;
    /* 即使上电时按住了 KEY2，也从第一屏开始。 */
    key2_candidate = key2_pressed();
    key2_stable = key2_candidate;
    key2_changed_at = last_ms;
#endif
}

static void begin_frame(uint8_t session, bool unlocked)
{
#if BOOT_PHOTO_DEMO
    (void)session;
    (void)unlocked;
    /* 每次开始刷整屏时才切换指针，避免八页跨两张画面。 */
    rows = scenes[scene];
#else
    rows[0] = "BOOT";
    rows[1] = session == 2U ? "PROGRAM" : session == 1U ? "DEFAULT" : "CAN ERROR";
    rows[2] = unlocked ? "UNLOCKED" : "LOCKED";
    /* 每屏取一次快照，防止上下两页的数字来自不同采样时刻。 */
    oled_format_speed(speed_text, g_speed_kmh);
    rows[3] = g_speed_valid ? speed_text : "--- KM/H";
#endif
    page = 0U;
    step = SET_PAGE;
}

static void retry_later(status_t error, uint32_t now)
{
    g_oled_status = error;
    step = RETRY;
    last_ms = now;
    sending = false;
}

/* 每次只提交一笔传输，等中断完成后再推进。不能在主循环中阻塞刷新整屏。 */
void boot_display_poll(uint32_t now, uint8_t session, bool unlocked)
{
    status_t status;
#if BOOT_PHOTO_DEMO
    /* 发送中和两屏之间也要扫描，避免漏掉短按。 */
    key2_poll(now);
#endif
    if (sending) {
        status = LPI2C_DRV_MasterGetTransferStatus(INST_LPI2C0, NULL);
        if (status == STATUS_BUSY) {
            if (now - last_ms < 40U) return;
            (void)LPI2C_DRV_MasterAbortTransferData(INST_LPI2C0);
            status = STATUS_TIMEOUT;
        }
        if (status != STATUS_SUCCESS) {
            retry_later(status, now);
            return;
        }
        sending = false;
    }

    switch (step) {
    case RETRY:
        if (now - last_ms < 1000U) return;
        if (g_iic_status == STATUS_SUCCESS) (void)LPI2C_DRV_MasterDeinit(INST_LPI2C0);
        lpi2c_init();
        step = POWER_UP;
        last_ms = now;
        return;
    case POWER_UP:
        if (now - last_ms < 100U) return;
        if (g_iic_status != STATUS_SUCCESS) {
            retry_later(g_iic_status, now);
            return;
        }
        first_frame = true;
        begin_frame(session, unlocked);
        status = LPI2C_DRV_MasterSendData(INST_LPI2C0, init_cmd, sizeof(init_cmd), true);
        break;
    case SET_PAGE:
        cursor[1] = 0xB0U | page;
        status = LPI2C_DRV_MasterSendData(INST_LPI2C0, cursor, sizeof(cursor), true);
        step = SEND_PAGE;
        break;
    case SEND_PAGE:
        oled_render_page(&line[1], rows[page / 2U], page);
        status = LPI2C_DRV_MasterSendData(INST_LPI2C0, line, sizeof(line), true);
        ++page;
        step = page < 8U ? SET_PAGE : (first_frame ? SHOW : FINISHED);
        break;
    case SHOW:
        /* 先覆盖上电时的随机显存，再点亮屏幕。 */
        status = LPI2C_DRV_MasterSendData(INST_LPI2C0, show_cmd, sizeof(show_cmd), true);
        first_frame = false;
        step = FINISHED;
        break;
    case FINISHED:
        g_oled_status = STATUS_SUCCESS;
        ++g_oled_frames;
        last_ms = now;
        step = IDLE;
        return;
    case IDLE:
        /* 100 kHz 下传完一屏约需 100 ms，再等 80 ms，方便观察旋钮变化。 */
        if (now - last_ms >= 80U) begin_frame(session, unlocked);
        return;
    default:
        return;
    }
    if (status != STATUS_SUCCESS) {
        retry_later(status, now);
        return;
    }
    sending = true;
    last_ms = now;
}

void boot_display_deinit(void)
{
    if (g_iic_status != STATUS_SUCCESS) return;
    if (sending) (void)LPI2C_DRV_MasterAbortTransferData(INST_LPI2C0);
    /* 跳转前熄屏，避免 App A 运行时仍显示 Boot 的旧状态。 */
    (void)LPI2C_DRV_MasterSendDataBlocking(INST_LPI2C0, off_cmd, sizeof(off_cmd), true, 5U);
    (void)LPI2C_DRV_MasterDeinit(INST_LPI2C0);
}
