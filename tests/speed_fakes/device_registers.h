#pragma once
#include <stdint.h>

/* 仅模拟本测试用到的寄存器，校准、转换完成标志由用例手动置位。 */
typedef struct {
    uint32_t SC1[1], R[1], CFG1, CFG2, SC2, SC3;
    uint32_t CLPS, CLP3, CLP2, CLP1, CLP0, CLPX, CLP9;
} test_adc_t;
typedef struct { uint32_t PCCn[60]; } test_pcc_t;
typedef struct { uint32_t PCR[32]; } test_port_t;
extern test_adc_t test_adc;
extern test_pcc_t test_pcc;
extern test_port_t test_port;
#define ADC0 (&test_adc)
#define PCC (&test_pcc)
#define PORTA (&test_port)
#define PCC_ADC0_INDEX 59
#define PCC_PCCn_CGC_MASK (1UL << 30)
#define PORT_PCR_MUX(x) ((x) << 8)
#define ADC_CFG1_MODE(x) ((x) << 2)
#define ADC_CFG2_SMPLTS(x) (x)
#define ADC_SC1_ADCH(x) (x)
#define ADC_SC1_ADCH_MASK 31U
#define ADC_SC1_COCO_MASK 128U
#define ADC_SC3_AVGE_MASK 4U
#define ADC_SC3_AVGS(x) (x)
#define ADC_SC3_CAL_MASK 128U
