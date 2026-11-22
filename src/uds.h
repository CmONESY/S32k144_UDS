#ifndef UDS_H
#define UDS_H

#include <stdbool.h>
#include <stdint.h>

#define UDS_RESPONSE_CAPACITY 6U

typedef struct
{
    uint8_t session;
    bool security_unlocked;
    bool seed_pending;
    bool delay_active;
    uint8_t failed_attempts;
    uint32_t seed;
    uint32_t seed_sequence;
    uint32_t delay_started_ms;
    uint32_t last_request_ms;
} uds_server_t;

void uds_init(uds_server_t *server);
void uds_poll(uds_server_t *server, uint32_t now_ms);

/* 输入和输出都是完整 UDS 消息，长度为 0 表示这次不发送响应。 */
uint16_t uds_process(uds_server_t *server, const uint8_t *request,
                     uint16_t length, uint32_t now_ms,
                     uint8_t response[UDS_RESPONSE_CAPACITY]);

#endif
