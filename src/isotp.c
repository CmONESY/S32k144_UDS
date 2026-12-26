#include "isotp.h"

#include <string.h>

/* 本机接收多帧消息时，每收 8 个 CF 发一次 FC，要求 CF 间隔至少 5 ms。 */
#define RX_BS 8U
#define RX_STMIN 5U

#define TP_TX_IDLE 0U
#define TP_TX_WAIT_FC 1U
#define TP_TX_SEND_CF 2U

/* result 可以是成功，也可以是超时、序号错误等接收结果。 */
static void finish_receive(tp_t *tp, tp_result_t result)
{
    tp->rx_active = false;
    tp->rx_result = result;
}

/* 发送结束后回到空闲，允许上层再次调用 tp_send()。 */
static void finish_send(tp_t *tp, tp_result_t result)
{
    tp->tx_state = TP_TX_IDLE;
    tp->tx_result = result;
}

/* FC 由接收方发送：30=允许继续，31=等待，32=接收容量不足。 */
static bool send_flow_control(tp_t *tp, uint8_t flow_status)
{
    uint8_t frame[8] = {0};

    frame[0] = (uint8_t)(0x30U | flow_status);
    if(flow_status == TP_TX_IDLE)
    {
        frame[1] = RX_BS;
        frame[2] = RX_STMIN;
    }

    if (!tp->send(frame))
    {
        finish_receive(tp, TP_IO);
        return false;
    }

    return true;
}

/* 保存三个外部接口：发 CAN 帧、读取时间、交付完整消息。 */
void tp_init(tp_t *tp, tp_can_send_t send, tp_clock_t now,
             tp_receive_t received)
{
    memset(tp, 0, sizeof(*tp));
    tp->send = send;
    tp->now = now;
    tp->received = received;
}

/* 上层传入完整消息，这里根据长度选择发送 SF 或 FF。 */
tp_result_t tp_send(tp_t *tp, const uint8_t *data, uint16_t length)
{
    uint8_t frame[8] = {0};

    if (tp->tx_state != TP_TX_IDLE)
    {
        return TP_BUSY;
    }

    if (data == NULL || length == 0U || length > TP_CAPACITY)
    {
        return TP_LENGTH;
    }

    tp->tx_result = TP_BUSY;

    /* SF：1 字节帧头 + 最多 7 字节消息，其余字节填 0。 */
    if (length <= 7U)
    {
        frame[0] = (uint8_t)length;
        memcpy(&frame[1], data, length);

        if (tp->send(frame))
        {
            finish_send(tp, TP_OK);
        }
        else
        {
            finish_send(tp, TP_IO);
        }

        return tp->tx_result;
    }

    /* 多帧发送跨越多次主循环，因此复制消息到 TP 自己的缓冲区。 */
    memcpy(tp->tx, data, length);
    tp->tx_len = length;
    tp->tx_pos = 6U;
    tp->tx_sn = 1U;
    tp->waits = 0U;

    /* FF：类型 1 + 12 位总长度 + 前 6 字节消息。 */
    frame[0] = (uint8_t)(0x10U | (length >> 8));
    frame[1] = (uint8_t)length;
    memcpy(&frame[2], data, 6U);

    if (!tp->send(frame))
    {
        finish_send(tp, TP_IO);
        return TP_IO;
    }

    /* FF 发完先等对方 FC，后续 CF 由 tp_poll() 逐帧发送。 */
    tp->tx_state = TP_TX_WAIT_FC;
    tp->tx_time = tp->now();

    /* 多帧 TP_OK 表示已启动，最终结果看 tx_state 和 tx_result。 */
    return TP_OK;
}

/* 主循环反复调用：检查超时，并在允许时发送一个 CF。 */
void tp_poll(tp_t *tp)
{
    uint32_t current_time = tp->now();
    uint8_t frame[8] = {0};
    uint8_t payload_length;
    uint16_t remaining;

    if (tp->rx_active &&
        (uint32_t)(current_time - tp->rx_time) >= TP_TIMEOUT_MS)
    {
        finish_receive(tp, TP_TIMEOUT);
    }

    if (tp->tx_state == TP_TX_WAIT_FC &&
        (uint32_t)(current_time - tp->tx_time) >= TP_TIMEOUT_MS)
    {
        finish_send(tp, TP_TIMEOUT);
    }

    if (tp->tx_state != TP_TX_SEND_CF)
    {
        return;
    }

    /* gap 来自对方 FC 中的 STmin，时间没到就留给下一轮主循环。 */
    if ((uint32_t)(current_time - tp->tx_time) < tp->gap)
    {
        return;
    }

    remaining = tp->tx_len - tp->tx_pos;
    payload_length = 7U;
    if (remaining < 7U)
    {
        payload_length = (uint8_t)remaining;
    }

    /* CF：类型 2 + 4 位序号，后面最多带 7 字节。 */
    frame[0] = (uint8_t)(0x20U | tp->tx_sn);
    memcpy(&frame[1], &tp->tx[tp->tx_pos], payload_length);

    if (!tp->send(frame))
    {
        finish_send(tp, TP_IO);
        return;
    }

    tp->tx_pos += payload_length;
    tp->tx_sn = (tp->tx_sn + 1U) & 0x0FU;
    tp->tx_time = tp->now();

    if (tp->tx_pos == tp->tx_len)
    {
        finish_send(tp, TP_OK);
    }
    else if (tp->bs != 0U)
    {
        /* BS=0 允许发完剩余 CF，否则每发够一批就重新等 FC。 */
        tp->tx_count++;
        if (tp->tx_count == tp->bs)
        {
            tp->tx_state = TP_TX_WAIT_FC;
            tp->waits = 0U;
        }
    }
}

/*
 * CAN 驱动收到一帧后调用这里，frame 是数据区，dlc 是实际字节数。
 * CAN ID 由 boot_tp.c 检查。
 * 学习顺序：先看 SF 分支，再看 FF、CF，最后看 FC 如何控制发送。
 */
void tp_on_can(tp_t *tp, const uint8_t *frame, uint8_t dlc)
{
    uint8_t frame_type;
    uint8_t payload_length;
    uint8_t flow_status;
    uint16_t message_length;
    uint16_t remaining;

    if (frame == NULL || dlc == 0U || dlc > 8U)
    {
        return;
    }

    tp_poll(tp);

    /* 第一个字节的高 4 位：0=SF、1=FF、2=CF、3=FC。 */
    frame_type = frame[0] >> 4;

    /* FC：对方在控制本机的多帧发送，仅在本机等待 FC 时处理。 */
    if (frame_type == 3U)
    {
        if (tp->tx_state != TP_TX_WAIT_FC)
        {
            return;
        }

        if (dlc < 3U)
        {
            finish_send(tp, TP_INVALID);
            return;
        }

        flow_status = frame[0] & 0x0FU;

        if (flow_status == 2U)
        {
            finish_send(tp, TP_OVERFLOW);
            return;
        }

        if (flow_status == 1U)
        {
            /* WAIT：继续等 FC，本实现最多接受 3 次等待通知。 */
            tp->waits++;
            if (tp->waits > 3U)
            {
                finish_send(tp, TP_WAIT_LIMIT);
            }
            else
            {
                tp->tx_time = tp->now();
            }

            return;
        }

        if (flow_status != 0U)
        {
            finish_send(tp, TP_INVALID);
            return;
        }

        /* CTS：允许继续。0x00~0x7F 的 STmin 直接表示毫秒。 */
        if (frame[2] <= 0x7FU)
        {
            tp->gap = frame[2];
        }
        else if (frame[2] >= 0xF1U && frame[2] <= 0xF9U)
        {
            /* 0xF1~0xF9 表示 100~900 微秒，本实现向上取整为 1 ms。 */
            tp->gap = 1U;
        }
        else
        {
            /* 保留编码沿用本实现的处理策略，按 127 ms 等待。 */
            tp->gap = 127U;
        }

        tp->bs = frame[1];
        tp->tx_count = 0U;
        tp->tx_state = TP_TX_SEND_CF;
        tp->tx_time = tp->now();
        return;
    }

    /* SF：例如 02 3E 00，低 4 位为长度 2，交给上层的是 3E 00。 */
    if (frame_type == 0U)
    {
        payload_length = frame[0] & 0x0FU;

        if (payload_length == 0U || payload_length > 7U ||
            dlc < payload_length + 1U)
        {
            finish_receive(tp, TP_INVALID);
            return;
        }

        memcpy(tp->rx, &frame[1], payload_length);
        tp->rx_len = payload_length;
        finish_receive(tp, TP_OK);

        if (tp->received != NULL)
        {
            tp->received(tp->rx, payload_length);
        }
    }
    else if (frame_type == 1U)
    {
        /* FF：例如 10 0A，低 4 位和下个字节组成总长度 10。 */
        if (dlc != 8U)
        {
            finish_receive(tp, TP_INVALID);
            return;
        }

        message_length = (uint16_t)(((frame[0] & 0x0FU) << 8) | frame[1]);

        if (message_length <= 7U)
        {
            finish_receive(tp, TP_INVALID);
            return;
        }

        if (message_length > TP_CAPACITY)
        {
            (void)send_flow_control(tp, 2U);
            finish_receive(tp, TP_OVERFLOW);
            return;
        }

        /* FF 带来前 6 字节，保存进度，等待序号为 1 的 CF。 */
        tp->rx_len = message_length;
        tp->rx_pos = 6U;
        memcpy(tp->rx, &frame[2], 6U);
        tp->rx_sn = 1U;
        tp->rx_count = 0U;
        tp->rx_active = true;
        tp->rx_result = TP_BUSY;

        if (send_flow_control(tp, 0U))
        {
            tp->rx_time = tp->now();
        }
    }
    else if (frame_type == 2U && tp->rx_active)
    {
        /* CF 序号从 1 递增，在 15 后回到 0。 */
        if ((frame[0] & 0x0FU) != tp->rx_sn)
        {
            finish_receive(tp, TP_SEQUENCE);
            return;
        }

        remaining = tp->rx_len - tp->rx_pos;
        payload_length = 7U;
        if (remaining < 7U)
        {
            payload_length = (uint8_t)remaining;
        }

        if (dlc < payload_length + 1U)
        {
            finish_receive(tp, TP_INVALID);
            return;
        }

        /* 最后一帧只复制剩余有效字节，忽略填充。 */
        memcpy(&tp->rx[tp->rx_pos], &frame[1], payload_length);
        tp->rx_pos += payload_length;
        tp->rx_sn = (tp->rx_sn + 1U) & 0x0FU;
        tp->rx_time = tp->now();

        if (tp->rx_pos == tp->rx_len)
        {
            /* 整条消息收齐，到这里才交给上层处理。 */
            finish_receive(tp, TP_OK);
            if (tp->received != NULL)
            {
                tp->received(tp->rx, tp->rx_len);
            }
        }
        else
        {
            tp->rx_count++;
            if (tp->rx_count == RX_BS)
            {
                tp->rx_count = 0U;
                if (send_flow_control(tp, 0U))
                {
                    tp->rx_time = tp->now();
                }
            }
        }
    }
}