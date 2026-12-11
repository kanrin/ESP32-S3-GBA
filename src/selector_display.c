#include "selector_display.h"

#include <stdatomic.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "font8x8.h"

enum { WIDTH = 480, STRIP_HEIGHT = 8, PIXEL_SIZE = 3, SCALE = 2, TEXT_X = 8 };
enum { MAX_GAME_WIDTH = 240, MAX_GAME_HEIGHT = 160 };
static esp_lcd_panel_io_handle_t panel;
static SemaphoreHandle_t transfer_done;
static uint8_t *pixels;
static SemaphoreHandle_t frame_slot;
static TaskHandle_t frame_task;
static uint16_t *game_frame;
static int frame_width;
static int frame_height;
static atomic_bool transfer_failed;
static const char *TAG = "ili9488";
static void display_game_task(void *context);

static bool color_sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event,
                       void *context)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(context, &woken);
    return woken == pdTRUE;
}

esp_err_t selector_display_init(void)
{
    esp_err_t ret;
    bool bus_ready = false;
    transfer_done = xSemaphoreCreateBinary();
    pixels = heap_caps_malloc(WIDTH * STRIP_HEIGHT * PIXEL_SIZE, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    frame_slot = xSemaphoreCreateBinary();
    game_frame = heap_caps_malloc(MAX_GAME_WIDTH * MAX_GAME_HEIGHT * sizeof(*game_frame), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!transfer_done || !pixels || !frame_slot || !game_frame) {
        ret = ESP_ERR_NO_MEM;
        goto fail;
    }

    const spi_bus_config_t bus = {
        .sclk_io_num = 18, .mosi_io_num = 17, .miso_io_num = -1,
        .quadwp_io_num = -1, .quadhd_io_num = -1,
        .max_transfer_sz = WIDTH * STRIP_HEIGHT * PIXEL_SIZE,
    };
    ESP_GOTO_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), fail, TAG, "SPI2 init");
    bus_ready = true;
    const esp_lcd_panel_io_spi_config_t io = {
        .dc_gpio_num = 15, .cs_gpio_num = 16, .pclk_hz = CONFIG_GBA_TFT_CLOCK_MHZ * 1000000,
        .lcd_cmd_bits = 8, .lcd_param_bits = 8, .trans_queue_depth = 1,
        .on_color_trans_done = color_sent, .user_ctx = transfer_done,
    };
    ESP_GOTO_ON_ERROR(esp_lcd_new_panel_io_spi(SPI2_HOST, &io, &panel), fail, TAG, "LCD IO init");

    const gpio_num_t reset = GPIO_NUM_21;
    ESP_GOTO_ON_ERROR(gpio_set_level(reset, 0), fail, TAG, "LCD reset low");
    ESP_GOTO_ON_ERROR(gpio_set_direction(reset, GPIO_MODE_OUTPUT), fail, TAG, "LCD reset GPIO");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_GOTO_ON_ERROR(gpio_set_level(reset, 1), fail, TAG, "LCD reset high");
    vTaskDelay(pdMS_TO_TICKS(120));

    static const struct {
        uint8_t command;
        uint8_t length;
        uint8_t data[15];
    } setup[] = {
        {0xE0, 15, {0x00, 0x03, 0x09, 0x08, 0x16, 0x0a, 0x3f, 0x78, 0x4c, 0x09, 0x0a, 0x08, 0x16, 0x1a, 0x0f}},
        {0xE1, 15, {0x00, 0x16, 0x19, 0x03, 0x0f, 0x05, 0x32, 0x45, 0x46, 0x04, 0x0e, 0x0d, 0x35, 0x37, 0x0f}},
        {0xC0, 2, {0x17, 0x15}},        // Power control
        {0xC1, 1, {0x41}},
        {0xC5, 3, {0x00, 0x12, 0x80}},
        {0x3A, 1, {0x66}},              // RGB666 on SPI
        {0xB0, 1, {0x00}},
        {0xB1, 1, {0xA0}},
        {0xB4, 1, {0x02}},
        {0xB6, 3, {0x02, 0x02, 0x3B}},
        {0xB7, 1, {0xC6}},
        {0xF7, 4, {0xA9, 0x51, 0x2C, 0x82}},
    };
    for (size_t i = 0; i < sizeof(setup) / sizeof(setup[0]); i++) {
        ESP_GOTO_ON_ERROR(esp_lcd_panel_io_tx_param(panel, setup[i].command, setup[i].data, setup[i].length),
                          fail, TAG, "LCD setup command 0x%02x", setup[i].command);
    }
    uint8_t madctl = 0x20;
#ifdef CONFIG_GBA_TFT_BGR
    madctl |= 0x08;
#endif
#ifdef CONFIG_GBA_TFT_ROTATE_180
    madctl |= 0xc0;
#endif
#ifdef CONFIG_GBA_TFT_INVERT
    const int inversion = 0x21;
#else
    const int inversion = 0x20;
#endif
    ESP_GOTO_ON_ERROR(esp_lcd_panel_io_tx_param(panel, 0x36, &madctl, 1), fail, TAG, "LCD orientation");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_io_tx_param(panel, inversion, NULL, 0), fail, TAG, "LCD inversion");
    ESP_GOTO_ON_ERROR(esp_lcd_panel_io_tx_param(panel, 0x11, NULL, 0), fail, TAG, "LCD sleep out");
    vTaskDelay(pdMS_TO_TICKS(120));
    ESP_GOTO_ON_ERROR(esp_lcd_panel_io_tx_param(panel, 0x29, NULL, 0), fail, TAG, "LCD display on");
    vTaskDelay(pdMS_TO_TICKS(30));
    xSemaphoreGive(frame_slot);
    if (xTaskCreatePinnedToCore(display_game_task, "gba_display", 3072, NULL, 3,
                                &frame_task, 1) == pdPASS) {
        ESP_LOGI(TAG, "SPI2 ready at %d MHz, requested ILI9488 RGB666 landscape", CONFIG_GBA_TFT_CLOCK_MHZ);
        return ESP_OK;
    }
    ret = ESP_ERR_NO_MEM;
fail:
    if (panel) {
        esp_lcd_panel_io_del(panel);
        panel = NULL;
    }
    if (bus_ready) {
        spi_bus_free(SPI2_HOST);
    }
    if (transfer_done) {
        vSemaphoreDelete(transfer_done);
    }
    if (frame_slot) {
        vSemaphoreDelete(frame_slot);
    }
    heap_caps_free(pixels);
    heap_caps_free(game_frame);
    return ret;
}

bool selector_display_available(void)
{
    return panel && !atomic_load(&transfer_failed);
}

static bool send_strip(int x, int y, int width, int height)
{
    const int bottom = y + height - 1;
    const int right = x + width - 1;
    const uint8_t columns[] = {x >> 8, x & 0xff, right >> 8, right & 0xff};
    const uint8_t rows[] = {y >> 8, y & 0xff, bottom >> 8, bottom & 0xff};
    esp_err_t err = esp_lcd_panel_io_tx_param(panel, 0x2A, columns, sizeof(columns));
    if (err == ESP_OK) {
        err = esp_lcd_panel_io_tx_param(panel, 0x2B, rows, sizeof(rows));
    }
    if (err == ESP_OK) {
        err = esp_lcd_panel_io_tx_color(panel, 0x2C, pixels, width * height * PIXEL_SIZE);
    }
    if (err == ESP_OK && xSemaphoreTake(transfer_done, pdMS_TO_TICKS(500)) == pdTRUE) {
        return true;
    }
    // The timed-out DMA may still own pixels. Stop submitting or modifying the buffer.
    atomic_store(&transfer_failed, true);
    ESP_LOGE(TAG, "LCD transfer stopped: %s", esp_err_to_name(err == ESP_OK ? ESP_ERR_TIMEOUT : err));
    return false;
}

static void display_game_task(void *context)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (int y = 0; y < frame_height; y += STRIP_HEIGHT) {
            int height = frame_height - y < STRIP_HEIGHT ? frame_height - y : STRIP_HEIGHT;
            const uint16_t *source = game_frame + y * frame_width;
            uint8_t *out = pixels;
            for (int i = 0; i < frame_width * height; i++) {
                uint16_t color = *source++;
                *out++ = ((color >> 8) & 0xf8) | ((color >> 13) & 4);
                *out++ = (color >> 3) & 0xfc;
                *out++ = ((color << 3) & 0xf8) | ((color >> 2) & 4);
            }
            if (!send_strip((WIDTH - frame_width) / 2, (DISPLAY_HEIGHT - frame_height) / 2 + y,
                            frame_width, height)) {
                break;
            }
        }
        xSemaphoreGive(frame_slot);
    }
}

bool selector_display_offer_frame(const uint16_t *frame, size_t pitch, int width, int height)
{
    if (width <= 0 || width > MAX_GAME_WIDTH || (width % 4) != 0 || height <= 0 || height > MAX_GAME_HEIGHT ||
        pitch < (size_t)width * sizeof(*frame)) {
        return false;
    }
    if (!selector_display_available() || xSemaphoreTake(frame_slot, 0) != pdTRUE) {
        return false;
    }
    const uint8_t *row = (const uint8_t *)frame;
    frame_width = width;
    frame_height = height;
    for (int y = 0; y < height; y++) {
        memcpy(game_frame + y * width, row, width * sizeof(*frame));
        row += pitch;
    }
    xTaskNotifyGive(frame_task);
    return true;
}

bool selector_display_frame_ready(void)
{
    // Only the emulation task submits frames, and the display task releases the slot.
    return selector_display_available() && uxSemaphoreGetCount(frame_slot) != 0;
}

void selector_display_wait_frame(void)
{
    xSemaphoreTake(frame_slot, portMAX_DELAY);
    xSemaphoreGive(frame_slot);
}

static void pack_color(uint32_t color, uint8_t rgb[PIXEL_SIZE])
{
    rgb[0] = (color >> 16) & 0xfc;
    rgb[1] = (color >> 8) & 0xfc;
    rgb[2] = color & 0xfc;
}

void selector_display_band(int y, int height, uint32_t bg, uint32_t fg, const char *text)
{
    if (!selector_display_available()) {
        return;
    }
    uint8_t background[PIXEL_SIZE];
    uint8_t ink[PIXEL_SIZE];
    pack_color(bg, background);
    pack_color(fg, ink);
    int text_top = (height - 8 * SCALE) / 2;
    for (int offset = 0; offset < height; offset += STRIP_HEIGHT) {
        int lines = height - offset < STRIP_HEIGHT ? height - offset : STRIP_HEIGHT;
        for (int line = 0; line < lines; line++) {
            uint8_t *row = pixels + line * WIDTH * PIXEL_SIZE;
            for (int x = 0; x < WIDTH; x++) {
                memcpy(row + x * PIXEL_SIZE, background, PIXEL_SIZE);
            }
            int glyph_y = offset + line - text_top;
            if (glyph_y < 0 || glyph_y >= 8 * SCALE) {
                continue;
            }
            for (int i = 0; i < DISPLAY_TEXT_COLUMNS && text[i]; i++) {
                unsigned char ch = text[i];
                if (ch < 32 || ch > 126) {
                    ch = '?';
                }
                uint8_t mask = font8x8[ch - 32][glyph_y / SCALE];
                for (int bit = 0; bit < 8; bit++) {
                    if (mask & (1U << bit)) {
                        int x = TEXT_X + (i * 8 + bit) * SCALE;
                        memcpy(row + x * PIXEL_SIZE, ink, PIXEL_SIZE);
                        memcpy(row + (x + 1) * PIXEL_SIZE, ink, PIXEL_SIZE);
                    }
                }
            }
        }
        if (!send_strip(0, y + offset, WIDTH, lines)) {
            return;
        }
    }
}
