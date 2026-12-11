#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define DISPLAY_HEIGHT 320
#define DISPLAY_TEXT_COLUMNS 29

esp_err_t selector_display_init(void);
bool selector_display_available(void);
void selector_display_band(int y, int height, uint32_t bg, uint32_t fg, const char *text);
bool selector_display_offer_frame(const uint16_t *frame, size_t pitch, int width, int height);
bool selector_display_frame_ready(void);
void selector_display_wait_frame(void);
