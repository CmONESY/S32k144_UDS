#ifndef BOOT_TP_H
#define BOOT_TP_H
#include "isotp.h"
extern tp_t g_boot_tp;
extern volatile uint32_t g_tp_received;
/* Latest request retained for debugger; UDS dispatcher consumes in callback. */
extern uint8_t g_uds_request[TP_CAPACITY];
extern volatile uint16_t g_uds_request_length;
bool boot_tp_init(void);
void boot_tp_poll(void);
#endif
