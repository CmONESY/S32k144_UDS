#include "ambient.h"
#include "sdk_project_config.h"

/* 与 SSD1306 共用 PTA2/3。只访问列出的环境传感器地址，不扫描整个总线。
 * 如果总线上有其它同地址器件，请按实物删去不需要的地址。 */
#define AHT20_ADDR 0x38U
static const uint8_t addresses[] = { AHT20_ADDR, 0x44U, 0x45U };
static const uint8_t aht_measure[] = {0xAC, 0x33, 0x00};
static const uint8_t sht_measure[] = {0x24, 0x00}; /* SHT3x 单次测量，无时钟拉伸 */

volatile int16_t g_temp_tenths;
volatile bool g_temp_valid;
volatile uint8_t g_sensor_address;
volatile status_t g_sensor_status = STATUS_ERROR;

static uint8_t crc8(const uint8_t *data, unsigned size)
{
    uint8_t crc = 0xFFU;
    for (unsigned i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x80U) ? (crc << 1) ^ 0x31U : (unsigned)crc << 1;
        }
    }
    return crc;
}

static bool decode(uint8_t addr, const uint8_t *data, int16_t *result)
{
    uint32_t raw;
    if (addr == AHT20_ADDR) {
        /* bit7 忙，bit3 校准有效。温度在后 20 位，末字节是 CRC。 */
        if ((data[0] & 0x88U) != 0x08U || crc8(data, 6) != data[6]) return false;
        raw = ((uint32_t)(data[3] & 15U) << 16) | ((uint32_t)data[4] << 8) | data[5];
        *result = (int32_t)((raw * 2000U + 524288U) >> 20) - 500;
        return *result >= -400 && *result <= 850;
    }
    /* SHT30/31/35 的温度和湿度分别有一个 CRC。 */
    if (crc8(data, 2) != data[2] || crc8(data + 3, 2) != data[5]) return false;
    raw = ((uint32_t)data[0] << 8) | data[1];
    *result = (int32_t)((raw * 1750U + 32767U) / 65535U) - 450;
    return *result >= -400 && *result <= 1250;
}

/* 在两次屏幕刷新之间安排一次短收发，转换等待期间立即返回给 CAN 主循环。 */
bool ambient_poll(uint32_t now)
{
    enum { START, CALIBRATE, READ } ;
    static uint8_t phase, index;
    static uint32_t started;
    static bool tried_calibration;
    static uint8_t data[7];
    const uint8_t addr = addresses[index];
    const bool aht = addr == AHT20_ADDR;
    status_t status;
    int16_t value;

    if (phase == READ && now - started < (aht ? 95U : 20U)) return true;
    if (phase == CALIBRATE && now - started < 15U) return true;
    LPI2C_DRV_MasterSetSlaveAddr(INST_LPI2C0, addr, false);
    if (phase == READ) {
        status = LPI2C_DRV_MasterReceiveDataBlocking(INST_LPI2C0, data, aht ? 7U : 6U, true, 5U);
        phase = START;
        if (status == STATUS_SUCCESS) {
            if (decode(addr, data, &value)) {
                g_temp_tenths = value;
                g_temp_valid = true;
                g_sensor_address = addr;
                tried_calibration = false;
            } else if (aht && !tried_calibration && (data[0] & 0x88U) == 0U &&
                       crc8(data, 6) == data[6]) {
                static const uint8_t calibrate[] = {0xBE, 0x08, 0x00};
                tried_calibration = true;
                status = LPI2C_DRV_MasterSendDataBlocking(INST_LPI2C0, calibrate, 3U, true, 5U);
                if (status == STATUS_SUCCESS) phase = CALIBRATE;
            } else {
                status = STATUS_ERROR;
            }
        }
    } else {
        status = LPI2C_DRV_MasterSendDataBlocking(INST_LPI2C0,
                 aht ? aht_measure : sht_measure, aht ? 3U : 2U, true, 5U);
        phase = READ;
    }
    /* 即使设备未应答，也必须切回屏幕地址。 */
    LPI2C_DRV_MasterSetSlaveAddr(INST_LPI2C0, lpi2c0_MasterConfig0.slaveAddress, false);
    started = now;
    g_sensor_status = status;
    if (status != STATUS_SUCCESS) {
        g_temp_valid = false;
        g_sensor_address = 0U;
        phase = START;
        tried_calibration = false;
        index = (index + 1U) % sizeof(addresses);
    }
    return phase != START;
}
