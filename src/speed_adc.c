#include "speed_adc.h"
#include "device_registers.h"

/* JS-S32K144-DEMO-0103：旋钮 ADC1 → SW-BM3 的 ADC0-2 → PTA6 → ADC0_SE2。
 * 两个工程的 clock_config.c 均已开启 PORTA 和 ADC0（SIRCDIV2，8 MHz）。 */
#define KNOB_CHANNEL    2U
#define ADC_FULL_SCALE  4095U
#define SPEED_MAX_KMH   240U
#define SAMPLE_MS       20U
#define TIMEOUT_MS      10U
#define RETRY_MS        1000U

volatile uint16_t g_adc_raw;
volatile uint16_t g_speed_kmh;
volatile bool g_speed_valid;

typedef enum { CALIBRATING, READING, WAIT_SAMPLE, RETRY_ADC } adc_step_t;
static adc_step_t step;
static uint32_t started_ms;

void speed_adc_init(uint32_t now)
{
    g_speed_valid = false;
    started_ms = now;
    step = RETRY_ADC;
    /* 时钟未开时不访问 ADC 寄存器，CAN 和 OLED 仍可正常运行。 */
    if ((PCC->PCCn[PCC_ADC0_INDEX] & PCC_PCCn_CGC_MASK) == 0U) return;
    if ((ADC0->SC3 & ADC_SC3_CAL_MASK) != 0U) return;

    PORTA->PCR[6] = PORT_PCR_MUX(0U);  /* 模拟输入，无内部上拉或下拉。 */
    ADC0->SC1[0] = ADC_SC1_ADCH_MASK; /* 先禁止转换，避免沿用旧通道。 */
    ADC0->CFG1 = ADC_CFG1_MODE(1U);    /* 12 位，外设时钟不分频。 */
    ADC0->CFG2 = ADC_CFG2_SMPLTS(12U);
    ADC0->SC2 = 0U;                   /* 软件触发，VREFH/VREFL 为参考。 */

    /* 与 SDK 的校准流程一致，先清校准系数，再以 32 次平均启动校准。
     * 交给 poll 检查完成标志，避免在这里忙等。 */
    ADC0->CLPS = 0U;
    ADC0->CLP3 = 0U;
    ADC0->CLP2 = 0U;
    ADC0->CLP1 = 0U;
    ADC0->CLP0 = 0U;
    ADC0->CLPX = 0U;
    ADC0->CLP9 = 0U;
    ADC0->SC3 = ADC_SC3_AVGE_MASK | ADC_SC3_AVGS(3U);
    ADC0->SC3 |= ADC_SC3_CAL_MASK;
    step = CALIBRATING;
}

static void start_sample(uint32_t now)
{
    /* 软件触发模式下，写 SC1[0] 就会开始本次采样。 */
    ADC0->SC1[0] = ADC_SC1_ADCH(KNOB_CHANNEL);
    started_ms = now;
    step = READING;
}

void speed_adc_poll(uint32_t now)
{
    const uint32_t elapsed = now - started_ms;
    switch (step)
    {
    case CALIBRATING:
        if ((ADC0->SC3 & ADC_SC3_CAL_MASK) == 0U)
        {
            ADC0->SC3 = ADC_SC3_AVGE_MASK | ADC_SC3_AVGS(2U); /* 16 次硬件平均 */
            start_sample(now);
            return;
        }
        break;
    case READING:
        if ((ADC0->SC1[0] & ADC_SC1_COCO_MASK) != 0U)
        {
            const uint32_t raw = ADC0->R[0]; /* 读结果同时清 COCO。 */
            g_adc_raw = (uint16_t)raw;
            /* 加半个分母再整除，四舍五入到最接近的整数 km/h。 */
            g_speed_kmh = (uint16_t)((raw * SPEED_MAX_KMH + ADC_FULL_SCALE / 2U)
                                     / ADC_FULL_SCALE);
            g_speed_valid = true;
            step = WAIT_SAMPLE;
            return;
        }
        break;
    case WAIT_SAMPLE:
        if (elapsed >= SAMPLE_MS) start_sample(now);
        return;
    case RETRY_ADC:
        if (elapsed >= RETRY_MS) speed_adc_init(now);
        return;
    }

    /* 校准或采样超时，屏幕使用占位符，避免把旧读数当作新车速。 */
    if (elapsed >= TIMEOUT_MS)
    {
        g_speed_valid = false;
        started_ms = now;
        step = RETRY_ADC;
    }
}

void speed_adc_deinit(void)
{
    if ((PCC->PCCn[PCC_ADC0_INDEX] & PCC_PCCn_CGC_MASK) != 0U)
    {
        ADC0->SC1[0] = ADC_SC1_ADCH_MASK;
    }
    g_speed_valid = false;
}
