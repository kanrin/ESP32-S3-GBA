#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"

void app_main(void)
{
    ESP_LOGI("gba", "ESP32-S3 GBA firmware started");
    const uint32_t caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    const size_t heap_total = heap_caps_get_total_size(caps);

    ESP_LOGI("gba", "PSRAM detected: %zu MiB; PSRAM heap: %zu KiB total, %zu KiB free",
             esp_psram_get_size() / (1024 * 1024), heap_total / 1024,
             heap_caps_get_free_size(caps) / 1024);
}
