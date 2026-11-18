#ifndef ISOTP_H
#define ISOTP_H
#include <stdint.h>
#include <stdbool.h>
#define TP_CAPACITY 4095U
#define TP_TIMEOUT_MS 1000U
/* All calls from main loop. send must return only after CAN TX confirmation.
 * now() is a monotonic millisecond clock. Call poll at least every millisecond.
 * Received data remains valid until the next receive. No dynamic allocation. */
typedef enum { TP_OK, TP_BUSY, TP_LENGTH, TP_TIMEOUT, TP_SEQUENCE,
               TP_OVERFLOW, TP_WAIT_LIMIT, TP_IO, TP_INVALID } tp_result_t;
typedef bool (*tp_can_send_t)(const uint8_t frame[8]);
typedef uint32_t (*tp_clock_t)(void);
typedef void (*tp_receive_t)(const uint8_t *data, uint16_t length);
typedef struct {
    tp_can_send_t send;
    tp_clock_t now;
    tp_receive_t received;
    uint8_t rx[TP_CAPACITY], tx[TP_CAPACITY];
    uint16_t rx_len, rx_pos, tx_len, tx_pos;
    uint32_t rx_time, tx_time, gap;
    uint8_t rx_sn, tx_sn, rx_count, tx_count, bs, waits, tx_state;
    bool rx_active;
    tp_result_t rx_result, tx_result;
} tp_t;
void tp_init(tp_t *tp, tp_can_send_t send, tp_clock_t now, tp_receive_t received);
tp_result_t tp_send(tp_t *tp, const uint8_t *data, uint16_t length);
void tp_on_can(tp_t *tp, const uint8_t *frame, uint8_t dlc);
void tp_poll(tp_t *tp);
#endif
