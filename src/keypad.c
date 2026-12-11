#include "keypad.h"

#include <stdatomic.h>

#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/task.h"

static const gpio_num_t rows[] = {4, 5, 6, 7};
static const gpio_num_t cols[] = {8, 9, 10};
static atomic_uint held_keys;

uint32_t keypad_state(void)
{
    return atomic_load_explicit(&held_keys, memory_order_relaxed);
}

static void scan_keys(bool *pressed)
{
    for (size_t row = 0; row < 4; row++) {
        gpio_set_level(rows[row], 0);
        esp_rom_delay_us(40);
        for (size_t col = 0; col < 3; col++) {
            pressed[row * 3 + col] = gpio_get_level(cols[col]) == 0;
        }
        gpio_set_level(rows[row], 1);
    }
}

static void keypad_task(void *context)
{
    QueueHandle_t events = context;
    bool last_sample[KEY_COUNT] = {0};
    bool stable[KEY_COUNT] = {0};
    TickType_t repeat_at[KEY_COUNT] = {0};
    TickType_t last_scan = xTaskGetTickCount();

    for (;;) {
        bool pressed[KEY_COUNT];
        scan_keys(pressed);
        TickType_t now = xTaskGetTickCount();
        uint32_t held = 0;
        for (gba_key_t key = KEY_UP; key < KEY_COUNT; key++) {
            if (key == KEY_UNUSED) {
                continue;
            }
            bool send = false;
            if (pressed[key] != last_sample[key]) {
                last_sample[key] = pressed[key];
            } else if (pressed[key] != stable[key]) {
                stable[key] = pressed[key];
                send = stable[key];
                repeat_at[key] = now + pdMS_TO_TICKS(350);
            } else if (stable[key] && (key == KEY_UP || key == KEY_DOWN) &&
                       (int32_t)(now - repeat_at[key]) >= 0) {
                send = true;
                repeat_at[key] = now + pdMS_TO_TICKS(120);
            }
            if (send) {
                xQueueSend(events, &key, 0);
            }
            if (stable[key]) {
                held |= 1U << key;
            }
        }
        atomic_store_explicit(&held_keys, held, memory_order_relaxed);
        xTaskDelayUntil(&last_scan, pdMS_TO_TICKS(10));
    }
}

esp_err_t keypad_start(QueueHandle_t events)
{
    const gpio_config_t row_config = {
        .pin_bit_mask = (1ULL << 4) | (1ULL << 5) | (1ULL << 6) | (1ULL << 7),
        .mode = GPIO_MODE_OUTPUT_OD,
    };
    const gpio_config_t col_config = {
        .pin_bit_mask = (1ULL << 8) | (1ULL << 9) | (1ULL << 10),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    for (size_t row = 0; row < 4; row++) {
        gpio_set_level(rows[row], 1);
    }
    esp_err_t err = gpio_config(&row_config);
    if (err == ESP_OK) {
        err = gpio_config(&col_config);
    }
    if (err != ESP_OK) {
        return err;
    }
    return xTaskCreate(keypad_task, "keypad", 2048, events, 4, NULL) == pdPASS
        ? ESP_OK : ESP_ERR_NO_MEM;
}
