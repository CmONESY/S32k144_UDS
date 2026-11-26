#include "uds.h"

#include <string.h>

#define UDS_SID_SESSION_CONTROL 0x10U
#define UDS_SID_SECURITY_ACCESS 0x27U
#define UDS_SESSION_DEFAULT 0x01U
#define UDS_SESSION_PROGRAMMING 0x02U
#define UDS_NRC_SERVICE_UNSUPPORTED 0x11U
#define UDS_NRC_SUBFUNCTION_UNSUPPORTED 0x12U
#define UDS_NRC_LENGTH 0x13U
#define UDS_NRC_SEQUENCE 0x24U
#define UDS_NRC_INVALID_KEY 0x35U
#define UDS_NRC_ATTEMPTS 0x36U
#define UDS_NRC_DELAY 0x37U
#define UDS_NRC_SESSION 0x7FU
/* 手动台架测试预留 60 秒，便于修改报文和计算 Key。 */
#define UDS_S3_MS 60000U
#define UDS_SECURITY_DELAY_MS 10000U
#define UDS_MAX_ATTEMPTS 3U

static uint16_t negative_response(uint8_t sid, uint8_t nrc, uint8_t *response)
{
    response[0] = 0x7FU;
    response[1] = sid;
    response[2] = nrc;
    return 3U;
}

static void change_session(uds_server_t *server, uint8_t session)
{
    server->session = session;
    server->security_unlocked = false;
    server->seed_pending = false;
    server->seed = 0U;
}

void uds_init(uds_server_t *server)
{
    memset(server, 0, sizeof(*server));
    change_session(server, UDS_SESSION_DEFAULT);
}

void uds_poll(uds_server_t *server, uint32_t now_ms)
{
    /* 毫秒计数回绕时，无符号时间差仍然有效。 */
    if (server->session != UDS_SESSION_DEFAULT &&
        (uint32_t)(now_ms - server->last_request_ms) >= UDS_S3_MS)
    {
        change_session(server, UDS_SESSION_DEFAULT);
    }

    if (server->delay_active &&
        (uint32_t)(now_ms - server->delay_started_ms) >= UDS_SECURITY_DELAY_MS)
    {
        server->delay_active = false;
        server->failed_attempts = 0U;
    }
}

static uint16_t session_control(uds_server_t *server, const uint8_t *request,
                                uint16_t length, uint8_t *response)
{
    if (length != 2U)
    {
        return negative_response(UDS_SID_SESSION_CONTROL, UDS_NRC_LENGTH, response);
    }

    const uint8_t session = request[1] & 0x7FU;
    if (session != UDS_SESSION_DEFAULT && session != UDS_SESSION_PROGRAMMING)
    {
        return negative_response(UDS_SID_SESSION_CONTROL,
                                 UDS_NRC_SUBFUNCTION_UNSUPPORTED, response);
    }

    change_session(server, session);

    /* 抑制位只抑制成功响应，格式错误等仍按 NRC 回复。 */
    if ((request[1] & 0x80U) != 0U)
    {
        return 0U;
    }

    response[0] = 0x50U;
    response[1] = session;
    response[2] = 0x00U;
    response[3] = 0x32U; /* P2 = 50 ms。 */
    response[4] = 0x01U;
    response[5] = 0xF4U; /* P2* = 500 × 10 ms。 */
    return 6U;
}

/* 台架示例，只用于验证 27 的交互和状态机。量产需替换 Seed/Key 算法。 */
static uint32_t demo_new_seed(uds_server_t *server, uint32_t now_ms)
{
    server->seed_sequence++;
    uint32_t seed = (now_ms + server->seed_sequence) * UINT32_C(1664525);
    seed += UINT32_C(1013904223);
    return seed == 0U ? 1U : seed;
}

static uint32_t demo_key(uint32_t seed)
{
    return seed ^ UINT32_C(0xA5C35A7E);
}

static uint16_t security_access(uds_server_t *server, const uint8_t *request,
                                uint16_t length, uint32_t now_ms,
                                uint8_t *response)
{
    if (length < 2U)
    {
        return negative_response(UDS_SID_SECURITY_ACCESS, UDS_NRC_LENGTH, response);
    }

    const uint8_t subfunction = request[1];
    if (subfunction != 0x01U && subfunction != 0x02U)
    {
        return negative_response(UDS_SID_SECURITY_ACCESS,
                                 UDS_NRC_SUBFUNCTION_UNSUPPORTED, response);
    }

    const uint16_t expected_length = subfunction == 0x01U ? 2U : 6U;
    if (length != expected_length)
    {
        return negative_response(UDS_SID_SECURITY_ACCESS, UDS_NRC_LENGTH, response);
    }

    if (server->session != UDS_SESSION_PROGRAMMING)
    {
        return negative_response(UDS_SID_SECURITY_ACCESS, UDS_NRC_SESSION, response);
    }

    if (server->delay_active)
    {
        return negative_response(UDS_SID_SECURITY_ACCESS, UDS_NRC_DELAY, response);
    }

    if (subfunction == 0x01U)
    {
        /* 同一次解锁过程允许重发 Seed 请求。已解锁时返回全零 Seed。 */
        if (!server->security_unlocked && !server->seed_pending)
        {
            server->seed = demo_new_seed(server, now_ms);
            server->seed_pending = true;
        }

        const uint32_t seed = server->security_unlocked ? 0U : server->seed;
        response[0] = 0x67U;
        response[1] = 0x01U;
        response[2] = (uint8_t)(seed >> 24);
        response[3] = (uint8_t)(seed >> 16);
        response[4] = (uint8_t)(seed >> 8);
        response[5] = (uint8_t)seed;
        return 6U;
    }

    if (!server->seed_pending)
    {
        return negative_response(UDS_SID_SECURITY_ACCESS, UDS_NRC_SEQUENCE, response);
    }

    const uint32_t key = ((uint32_t)request[2] << 24) |
                         ((uint32_t)request[3] << 16) |
                         ((uint32_t)request[4] << 8) | request[5];

    /* 一次 Key 尝试消耗本次 Seed。错误后客户端应重新请求 Seed。 */
    server->seed_pending = false;
    if (key != demo_key(server->seed))
    {
        server->failed_attempts++;
        if (server->failed_attempts >= UDS_MAX_ATTEMPTS)
        {
            server->delay_active = true;
            server->delay_started_ms = now_ms;
            return negative_response(UDS_SID_SECURITY_ACCESS, UDS_NRC_ATTEMPTS, response);
        }

        return negative_response(UDS_SID_SECURITY_ACCESS, UDS_NRC_INVALID_KEY, response);
    }

    server->security_unlocked = true;
    server->failed_attempts = 0U;
    response[0] = 0x67U;
    response[1] = 0x02U;
    return 2U;
}

uint16_t uds_process(uds_server_t *server, const uint8_t *request,
                     uint16_t length, uint32_t now_ms,
                     uint8_t response[UDS_RESPONSE_CAPACITY])
{
    uds_poll(server, now_ms);

    if (length == 0U)
    {
        return 0U;
    }

    server->last_request_ms = now_ms;
    switch (request[0])
    {
        case UDS_SID_SESSION_CONTROL:
            return session_control(server, request, length, response);

        case UDS_SID_SECURITY_ACCESS:
            return security_access(server, request, length, now_ms, response);

        default:
            return negative_response(request[0], UDS_NRC_SERVICE_UNSUPPORTED, response);
    }
}
