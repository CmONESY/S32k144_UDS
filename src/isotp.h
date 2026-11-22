#ifndef ISOTP_H
#define ISOTP_H

#include <stdint.h>
#include <stdbool.h>

/* 本实现使用经典 CAN、普通寻址和 12 位 FF 长度字段。 */
#define TP_CAPACITY 4095U
#define TP_TIMEOUT_MS 1000U

typedef enum
{
    TP_OK,          /* 成功；多帧 tp_send() 返回此值时表示已启动发送。 */
    TP_BUSY,        /* 传输正在进行。 */
    TP_LENGTH,      /* 上层提交的消息长度不合法。 */
    TP_TIMEOUT,     /* 等待后续 CF 或 FC 超时。 */
    TP_SEQUENCE,    /* CF 序号不符合预期。 */
    TP_OVERFLOW,    /* 接收容量不足。 */
    TP_WAIT_LIMIT,  /* 对方发送了过多次 WAIT 流控。 */
    TP_IO,          /* CAN 发送失败。 */
    TP_INVALID     /* 收到的 TP 帧格式不合法。 */
} tp_result_t;

/* 三种回调函数的类型，由 boot_tp.c 提供具体实现。 */
/* send 必须等 CAN 发送确认后才返回，成功返回 true。 */
typedef bool (*tp_can_send_t)(const uint8_t frame[8]);

/* now 返回单调递增的毫秒计数，用于帧间隔和超时。 */
typedef uint32_t (*tp_clock_t)(void);

/* received 仅在消息收齐后调用，data 已去掉 TP 帧头和填充。 */
typedef void (*tp_receive_t)(const uint8_t *data, uint16_t length);

/* 一条 TP 通信链路的状态，发送和接收各自保存进度。 */
typedef struct
{
    tp_can_send_t send;    /* 发送一帧 CAN 的接口。 */
    tp_clock_t now;        /* 读取毫秒时间的接口。 */
    tp_receive_t received; /* 完整消息接收回调。 */

    uint8_t rx[TP_CAPACITY]; /* 拼接后的接收消息。 */
    uint8_t tx[TP_CAPACITY]; /* 等待分帧发送的消息副本。 */

    uint16_t rx_len;       /* 本次消息的接收总长度。 */
    uint16_t rx_pos;       /* 多帧接收已经拼接的字节数。 */
    uint16_t tx_len;       /* 本次多帧消息的发送总长度。 */
    uint16_t tx_pos;       /* 多帧发送已经发出的字节数。 */

    uint32_t rx_time;      /* 最近一次接收进度或接收方 FC 发出的时间。 */
    uint32_t tx_time;      /* 发送进度或等待 FC 的计时起点。 */
    uint32_t gap;          /* 对方要求的 CF 最小间隔，单位 ms。 */

    uint8_t rx_sn;         /* 期望收到的下一个 CF 序号。 */
    uint8_t tx_sn;         /* 下一次发送 CF 使用的序号。 */
    uint8_t rx_count;      /* 当前接收批次已经收到的 CF 数。 */
    uint8_t tx_count;      /* 当前发送批次已经发出的 CF 数。 */
    uint8_t bs;            /* 对方 FC 的块大小，0 表示不分批。 */
    uint8_t waits;         /* 当前等待期间收到 WAIT 流控的次数。 */
    uint8_t tx_state;      /* 0=空闲，1=等待 FC，2=允许发送 CF。 */

    bool rx_active;        /* 是否正在等待多帧消息的后续 CF。 */
    tp_result_t rx_result; /* 最近一次接收的状态或结果。 */
    tp_result_t tx_result; /* 最近一次发送的状态或结果。 */
} tp_t;

/* 所有接口在主循环上下文中调用，避免并发修改同一个 tp_t。 */
void tp_init(tp_t *tp, tp_can_send_t send, tp_clock_t now,
             tp_receive_t received);

/* 上层提交完整消息，不需要自己添加 SF/FF/CF 帧头。 */
tp_result_t tp_send(tp_t *tp, const uint8_t *data, uint16_t length);

/* 下层每收到一帧 CAN 数据就调用一次。 */
void tp_on_can(tp_t *tp, const uint8_t *frame, uint8_t dlc);

/* 主循环持续调用，目标调用间隔不大于 1 ms，阻塞会影响发送时序。 */
void tp_poll(tp_t *tp);

/* 接收回调的 data 指向 rx 缓冲区，后续接收会覆盖，需要保留就复制。 */
#endif