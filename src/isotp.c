#include "isotp.h"
#include <string.h>
#define RX_BS 8U
#define RX_STMIN 5U
static void rx_fail(tp_t *t, tp_result_t e) { t->rx_active = false; t->rx_result = e; }
static void tx_fail(tp_t *t, tp_result_t e) { t->tx_state = 0; t->tx_result = e; }
static bool fc(tp_t *t, uint8_t status)
{
    uint8_t f[8] = {0x30, RX_BS, RX_STMIN, 0,0,0,0,0};
    f[0] |= status;
    if (!t->send(f)) { rx_fail(t, TP_IO); return false; }
    return true;
}
void tp_init(tp_t *t, tp_can_send_t send, tp_clock_t now, tp_receive_t received)
{
    memset(t, 0, sizeof(*t)); t->send = send; t->now = now; t->received = received;
}
tp_result_t tp_send(tp_t *t, const uint8_t *data, uint16_t len)
{
    uint8_t f[8] = {0};
    if (t->tx_state) return TP_BUSY;
    if (!data || !len || len > TP_CAPACITY) return TP_LENGTH;
    t->tx_result = TP_BUSY;
    if (len <= 7) {
        f[0] = (uint8_t)len; memcpy(f+1, data, len);
        tx_fail(t, t->send(f) ? TP_OK : TP_IO); return t->tx_result;
    }
    memcpy(t->tx, data, len); t->tx_len = len; t->tx_pos = 6;
    t->tx_sn = 1; t->waits = 0;
    f[0] = (uint8_t)(0x10 | (len >> 8)); f[1] = (uint8_t)len;
    memcpy(f+2, data, 6);
    if (!t->send(f)) { tx_fail(t, TP_IO); return TP_IO; }
    t->tx_state = 1; t->tx_time = t->now(); return TP_OK;
}
void tp_poll(tp_t *t)
{
    uint32_t now = t->now();
    uint8_t f[8] = {0}, n;
    if (t->rx_active && (uint32_t)(now-t->rx_time) >= TP_TIMEOUT_MS) rx_fail(t, TP_TIMEOUT);
    if (t->tx_state == 1 && (uint32_t)(now-t->tx_time) >= TP_TIMEOUT_MS) tx_fail(t, TP_TIMEOUT);
    if (t->tx_state != 2 || (uint32_t)(now-t->tx_time) < t->gap) return;
    n = (uint8_t)((t->tx_len-t->tx_pos > 7) ? 7 : t->tx_len-t->tx_pos);
    f[0] = (uint8_t)(0x20 | t->tx_sn); memcpy(f+1, t->tx+t->tx_pos, n);
    if (!t->send(f)) { tx_fail(t, TP_IO); return; }
    t->tx_pos += n; t->tx_sn = (t->tx_sn+1) & 15; t->tx_time = t->now();
    if (t->tx_pos == t->tx_len) tx_fail(t, TP_OK);
    else if (t->bs && ++t->tx_count == t->bs) { t->tx_state = 1; t->waits = 0; }
}
void tp_on_can(tp_t *t, const uint8_t *f, uint8_t dlc)
{
    uint8_t kind, n, status;
    uint16_t len;
    if (!f || !dlc || dlc > 8) return;
    tp_poll(t); kind = f[0] >> 4;
    if (kind == 3) {
        if (t->tx_state != 1) return;
        if (dlc < 3) { tx_fail(t, TP_INVALID); return; }
        status = f[0] & 15;
        if (status == 2) { tx_fail(t, TP_OVERFLOW); return; }
        if (status == 1) {
            if (++t->waits > 3) tx_fail(t, TP_WAIT_LIMIT);
            else t->tx_time = t->now();
            return;
        }
        if (status != 0) { tx_fail(t, TP_INVALID); return; }
        /* Round sub-ms STmin up to 1 ms; reserved values conservatively use 127 ms. */
        t->gap = f[2] <= 0x7f ? f[2] : ((f[2]>=0xf1 && f[2]<=0xf9) ? 1U : 127U);
        t->bs = f[1]; t->tx_count = 0; t->tx_state = 2; t->tx_time = t->now(); return;
    }
    if (kind == 0) {
        n = f[0] & 15;
        if (!n || n > 7 || dlc < n+1) { rx_fail(t, TP_INVALID); return; }
        memcpy(t->rx, f+1, n); t->rx_len = n; rx_fail(t, TP_OK);
        if (t->received) t->received(t->rx, n);
    } else if (kind == 1) {
        if (dlc != 8) { rx_fail(t, TP_INVALID); return; }
        len = (uint16_t)(((f[0]&15)<<8) | f[1]);
        if (len <= 7) { rx_fail(t, TP_INVALID); return; }
        if (len > TP_CAPACITY) { (void)fc(t, 2); rx_fail(t, TP_OVERFLOW); return; }
        t->rx_len = len; t->rx_pos = 6; memcpy(t->rx, f+2, 6);
        t->rx_sn = 1; t->rx_count = 0; t->rx_active = true; t->rx_result = TP_BUSY;
        if (fc(t, 0)) t->rx_time = t->now();
    } else if (kind == 2 && t->rx_active) {
        if ((f[0]&15) != t->rx_sn) { rx_fail(t, TP_SEQUENCE); return; }
        n = (uint8_t)((t->rx_len-t->rx_pos > 7) ? 7 : t->rx_len-t->rx_pos);
        if (dlc < n+1) { rx_fail(t, TP_INVALID); return; }
        memcpy(t->rx+t->rx_pos, f+1, n); t->rx_pos += n;
        t->rx_sn = (t->rx_sn+1)&15; t->rx_time = t->now();
        if (t->rx_pos == t->rx_len) {
            rx_fail(t, TP_OK); if (t->received) t->received(t->rx, t->rx_len);
        } else if (++t->rx_count == RX_BS) { t->rx_count = 0; if (fc(t, 0)) t->rx_time = t->now(); }
    }
}
