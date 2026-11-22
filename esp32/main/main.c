/*
 * ESP-IDF 5.5.x / 经典 ESP32，阅读入口。
 * 对照当前 S32K144 src/main.c：
 *   clock_init()/PINS_DRV_Init -> ESP-IDF 启动阶段 + gpio_config()
 *   lpit0()                  -> 本例 led_task() 的任务延时（并非硬件定时器中断）
 *   key()                    -> button_task()，增加软件消抖
 *   for (;;)                 -> 三个由 FreeRTOS 调度的任务
 */
#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "esp_chip_info.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#define LED_GPIO    ((gpio_num_t)CONFIG_DEMO_LED_GPIO)
#define BUTTON_GPIO ((gpio_num_t)CONFIG_DEMO_BUTTON_GPIO)
#define BUTTON_SCAN_MS 10
#define DEBOUNCE_SAMPLES 3
#ifdef CONFIG_DEMO_LED_ACTIVE_LOW
#define LED_ACTIVE_LOW 1
#else
#define LED_ACTIVE_LOW 0
#endif

static const char *TAG = "compare_demo";
/* 通过队列传递按键事件，避免两个任务直接读写同一个周期变量。 */
static QueueHandle_t s_button_events;

static void board_init(void)
{
    /* Kconfig 的数值范围不等于芯片有效管脚范围，额外校验。 */
    ESP_ERROR_CHECK(GPIO_IS_VALID_OUTPUT_GPIO(LED_GPIO) ? ESP_OK : ESP_ERR_INVALID_ARG);
    ESP_ERROR_CHECK(GPIO_IS_VALID_GPIO(BUTTON_GPIO) ? ESP_OK : ESP_ERR_INVALID_ARG);
    ESP_ERROR_CHECK((LED_GPIO != BUTTON_GPIO) ? ESP_OK : ESP_ERR_INVALID_ARG);
    const gpio_config_t led = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&led));
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, LED_ACTIVE_LOW ? 1 : 0));

    const gpio_config_t button = {
        .pin_bit_mask = 1ULL << BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button));
}

static void led_task(void *arg)
{
    (void)arg;
    bool led_on = false;
    uint32_t period_ms = CONFIG_DEMO_BLINK_MS;
    uint32_t press_count = 0;
    bool button_event;
    for (;;) {
        if (xQueueReceive(s_button_events, &button_event, pdMS_TO_TICKS(period_ms)) == pdTRUE) {
            ++press_count;
            period_ms = (period_ms == 200) ? 500 : 200;
            ESP_LOGI(TAG, "button #%" PRIu32 ": LED toggle interval = %" PRIu32 " ms",
                     press_count, period_ms);
        }
        led_on = !led_on;
        ESP_ERROR_CHECK(gpio_set_level(LED_GPIO,
            LED_ACTIVE_LOW ? !led_on : led_on));
    }
}

static void button_task(void *arg)
{
    (void)arg;
    int stable_level = 1;
    int last_sample = 1;
    unsigned same_samples = 0;
    TickType_t last_wake = xTaskGetTickCount();
    for (;;) {
        int sample = gpio_get_level(BUTTON_GPIO);
        same_samples = (sample == last_sample) ? same_samples + 1 : 1;
        last_sample = sample;
        if (same_samples >= DEBOUNCE_SAMPLES) {
            same_samples = DEBOUNCE_SAMPLES;
            if (sample != stable_level) {
                stable_level = sample;
                if (sample == 0) {
                    const bool pressed = true;
                    if (xQueueSend(s_button_events, &pressed, 0) != pdTRUE) {
                        ESP_LOGW(TAG, "button event queue full");
                    }
                }
            }
        }
        /* 让出 CPU，其他任务仍可执行。不要用空循环实现延时。 */
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(BUTTON_SCAN_MS));
    }
}

static void status_task(void *arg)
{
    (void)arg;
    for (;;) {
        ESP_LOGI(TAG, "alive: tick=%" PRIu32 ", free heap=%" PRIu32 " bytes",
                 (uint32_t)xTaskGetTickCount(), esp_get_free_heap_size());
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

void app_main(void)
{
    /* 不需要自己写复位入口/SystemInit；框架启动后在任务上下文调用这里。 */
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    ESP_LOGI(TAG, "ESP-IDF %s, cores=%d, revision=%d", esp_get_idf_version(), chip.cores, chip.revision);
    ESP_LOGI(TAG, "LED=GPIO%d, button=GPIO%d", LED_GPIO, BUTTON_GPIO);
    board_init();
    s_button_events = xQueueCreate(8, sizeof(bool));
    ESP_ERROR_CHECK(s_button_events != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    /* ESP-IDF 中这里的栈大小单位是字节，注意与原生 FreeRTOS 某些移植的差别。 */
    ESP_ERROR_CHECK(xTaskCreate(led_task, "led", 3072, NULL, 5, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(button_task, "button", 3072, NULL, 5, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(status_task, "status", 3072, NULL, 3, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    /* app_main 可以返回；创建的三个任务继续运行。 */
}
