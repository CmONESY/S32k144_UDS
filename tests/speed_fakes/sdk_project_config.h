#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
typedef enum { STATUS_SUCCESS, STATUS_ERROR, STATUS_BUSY, STATUS_TIMEOUT } status_t;
typedef int lpi2c_master_state_t;
typedef struct { uint8_t slaveAddress; } test_i2c_config_t;
extern test_i2c_config_t lpi2c0_MasterConfig0;
#define INST_LPI2C0 0
#if BOOT_PHOTO_DEMO
#define KEY2_PORT 2
#define KEY2_PIN 13U
uint32_t PINS_DRV_ReadPins(int port);
#endif
status_t LPI2C_DRV_MasterInit(int, test_i2c_config_t *, int *);
status_t LPI2C_DRV_MasterDeinit(int);
status_t LPI2C_DRV_MasterSendData(int, const uint8_t *, unsigned, bool);
status_t LPI2C_DRV_MasterSendDataBlocking(int, const uint8_t *, unsigned, bool, unsigned);
status_t LPI2C_DRV_MasterGetTransferStatus(int, void *);
status_t LPI2C_DRV_MasterAbortTransferData(int);
