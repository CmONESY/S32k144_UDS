#include "uds.h"
#include "isotp.h"

#include <assert.h>
#include <string.h>

static uds_server_t server;
static tp_t tp;
static uint32_t now_ms;
static uint8_t sent[8];
static unsigned frame_count;

static bool send_frame(const uint8_t frame[8])
{
    memcpy(sent, frame, sizeof sent);
    frame_count++;
    return true;
}

static uint32_t clock_ms(void)
{
    return now_ms;
}

static void request_ready(const uint8_t *request, uint16_t length)
{
    uint8_t response[UDS_RESPONSE_CAPACITY];
    const uint16_t size = uds_process(&server, request, length, now_ms, response);
    if (size != 0U)
    {
        assert(tp_send(&tp, response, size) == TP_OK);
    }
}

static void expect_frame(const uint8_t request[8], const uint8_t expected[8])
{
    const unsigned count_before = frame_count;
    tp_on_can(&tp, request, 8U);
    assert(frame_count == count_before + 1U);
    assert(memcmp(sent, expected, sizeof sent) == 0);
}

int main(void)
{
    const uint8_t program[8] = {2U, 0x10U, 0x02U};
    const uint8_t program_ok[8] = {6U, 0x50U, 0x02U, 0U, 0x32U, 0x01U, 0xF4U};
    const uint8_t request_seed[8] = {2U, 0x27U, 0x01U};
    uint8_t submit_key[8] = {6U, 0x27U, 0x02U};

    uds_init(&server);
    tp_init(&tp, send_frame, clock_ms, request_ready);
    expect_frame(request_seed, (const uint8_t[8]){3U, 0x7FU, 0x27U, 0x7FU});
    expect_frame(program, program_ok);
    assert(server.session == 2U);
    expect_frame(submit_key, (const uint8_t[8]){3U, 0x7FU, 0x27U, 0x24U});

    tp_on_can(&tp, request_seed, 8U);
    assert(sent[0] == 6U && sent[1] == 0x67U && sent[2] == 0x01U);
    assert(server.seed_pending);

    const uint8_t xor_bytes[4] = {0xA5U, 0xC3U, 0x5AU, 0x7EU};
    for (unsigned i = 0U; i < 4U; i++)
    {
        submit_key[3U + i] = sent[3U + i] ^ xor_bytes[i];
    }

    expect_frame(submit_key, (const uint8_t[8]){2U, 0x67U, 0x02U});
    assert(server.security_unlocked);
    expect_frame(request_seed, (const uint8_t[8]){6U, 0x67U, 0x01U});

    now_ms = 5000U;
    uds_poll(&server, now_ms);
    /* S3 已改为 60 秒：原来的 5 秒时刻不应退出编程会话。 */
    assert(server.session == 2U && server.security_unlocked);
    now_ms = 59999U;
    uds_poll(&server, now_ms);
    assert(server.session == 2U && server.security_unlocked);
    now_ms = 60000U;
    uds_poll(&server, now_ms);
    assert(server.session == 1U && !server.security_unlocked);
    assert(!server.seed_pending && server.seed == 0U);

    /* 新请求刷新 S3：从最新一次请求算起，满 60 秒才超时。 */
    expect_frame(program, program_ok);
    now_ms += 59000U;
    tp_on_can(&tp, request_seed, 8U);
    assert(server.seed_pending && server.session == 2U);
    now_ms += 59999U;
    uds_poll(&server, now_ms);
    assert(server.seed_pending && server.session == 2U);
    now_ms++;
    uds_poll(&server, now_ms);
    assert(server.session == 1U && !server.seed_pending);

    /* 无符号毫秒计数回绕后，仍按经过的 60 秒判断。 */
    now_ms = UINT32_MAX - 30000U;
    expect_frame(program, program_ok);
    now_ms += 59999U;
    uds_poll(&server, now_ms);
    assert(server.session == 2U);
    now_ms++;
    uds_poll(&server, now_ms);
    assert(server.session == 1U);
    expect_frame(program, program_ok);

    /* 故意改变正确 Key 的首字节，连续三次应触发等待。 */
    for (unsigned attempt = 1U; attempt <= 3U; attempt++)
    {
        tp_on_can(&tp, request_seed, 8U);
        for (unsigned i = 0U; i < 4U; i++)
        {
            submit_key[3U + i] = sent[3U + i] ^ xor_bytes[i];
        }
        submit_key[3] ^= 1U;
        const uint8_t expected[8] = {3U, 0x7FU, 0x27U,
                                     attempt == 3U ? 0x36U : 0x35U};
        expect_frame(submit_key, expected);
    }
    expect_frame(request_seed, (const uint8_t[8]){3U, 0x7FU, 0x27U, 0x37U});

    now_ms += 10000U;
    expect_frame(program, program_ok);
    tp_on_can(&tp, request_seed, 8U);
    assert(sent[1] == 0x67U && server.seed_pending);

    const unsigned count_before = frame_count;
    tp_on_can(&tp, (const uint8_t[8]){2U, 0x10U, 0x81U}, 8U);
    assert(frame_count == count_before);
    assert(server.session == 1U && !server.seed_pending);
    return 0;
}
