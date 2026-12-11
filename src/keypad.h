#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef enum {
    KEY_UP, KEY_DOWN, KEY_LEFT,
    KEY_RIGHT, KEY_A, KEY_B,
    KEY_L, KEY_R, KEY_UNUSED,
    KEY_START, KEY_SELECT, KEY_MENU,
    KEY_COUNT,
} gba_key_t;

esp_err_t keypad_start(QueueHandle_t events);
uint32_t keypad_state(void);
