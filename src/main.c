#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "gba_game.h"
#include "gb_game.h"
#include "keypad.h"
#include "libretro.h"
#include "rom_library.h"
#include "sd_storage.h"
#include "selector_display.h"
#include "sdkconfig.h"

enum { ROWS = 8, HEADER_HEIGHT = 40, ROW_HEIGHT = 31, FOOTER_Y = HEADER_HEIGHT + ROWS * ROW_HEIGHT };
enum { PANEL = 0x132d2b, ROW = 0x17191b, ALT_ROW = 0x202325, FOCUS = 0x164e44,
       WHITE = 0xf0f0e8, HINT = 0xeac675 };

typedef enum { VIEW_SCAN, VIEW_LIST, VIEW_CHECK, VIEW_GAME, VIEW_PAUSE, VIEW_INVALID, VIEW_RETRY } view_t;
typedef enum { REQUEST_SCAN = 1, REQUEST_CHECK } request_t;

static rom_library_t *library;
static TaskHandle_t storage_task_handle;
static TaskHandle_t ui_task_handle;
static char selected_name[ROM_NAME_SIZE];
static size_t selected;
static view_t view;
static rom_format_t running_format;
static uint32_t blocked_keys;
static int64_t next_frame_us;
static int64_t stats_start_us;
static unsigned emulated_frames;
static unsigned submitted_frames;
static bool pause_exit_selected;

static void storage_task(void *context)
{
    for (;;) {
        uint32_t request;
        xTaskNotifyWait(0, 0, &request, portMAX_DELAY);
        rom_result_t result = request == REQUEST_SCAN ? rom_scan(library) : rom_check(selected_name);
        xTaskNotify(ui_task_handle, result, eSetValueWithOverwrite);
    }
}

static void title_text(char *output, const char *name, size_t limit)
{
    const size_t name_length = strlen(name);
    const size_t suffix = rom_format(name) == ROM_FORMAT_GB ? 3 : 4;
    const size_t end = name_length > suffix ? name_length - suffix : 0;
    size_t i = 0;
    size_t n = 0;
    while (i < end && n < limit) {
        unsigned char c = name[i++];
        output[n++] = c >= 32 && c < 127 ? c : '?';
        if (c >= 0xc0) {
            while (i < end && ((unsigned char)name[i] & 0xc0) == 0x80) {
                i++;
            }
        }
    }
    if (i < end && limit >= 3) {
        memcpy(output + limit - 3, "...", 3);
    }
    output[n] = '\0';
}

static void draw_row(size_t index)
{
    int row = index % ROWS;
    bool focused = index == selected;
    char line[DISPLAY_TEXT_COLUMNS + 1] = "";
    if (index < library->count) {
        const char *name = library->names[index];
        int prefix = snprintf(line, sizeof(line), "%c%-3s ", focused ? '>' : ' ',
                              rom_format(name) == ROM_FORMAT_GB ? "GB" : "GBA");
        title_text(line + prefix, name, DISPLAY_TEXT_COLUMNS - prefix);
    }
    selector_display_band(HEADER_HEIGHT + row * ROW_HEIGHT, ROW_HEIGHT,
                          focused ? FOCUS : (row % 2 ? ALT_ROW : ROW), WHITE, line);
}

static void draw_footer(const char *text)
{
    selector_display_band(FOOTER_Y, DISPLAY_HEIGHT - FOOTER_Y, PANEL, HINT, text);
}

static void draw_list(size_t previous, bool full)
{
    size_t page = selected / ROWS;
    char line[DISPLAY_TEXT_COLUMNS + 1];
    if (full) {
        snprintf(line, sizeof(line), "GAME LIBRARY      %3u%s ROMS", (unsigned)library->count,
                 library->truncated ? "+" : "");
        selector_display_band(0, HEADER_HEIGHT, PANEL, WHITE, line);
    }
    if (full || previous / ROWS != page) {
        for (size_t row = 0; row < ROWS; row++) {
            draw_row(page * ROWS + row);
        }
    } else {
        draw_row(previous);
        draw_row(selected);
    }
    snprintf(line, sizeof(line), "%u/%u  A:PLAY  MENU:SCAN", (unsigned)(selected + 1),
             (unsigned)library->count);
    draw_footer(line);
}

static void draw_message(const char *heading, const char *detail, const char *footer)
{
    selector_display_band(0, HEADER_HEIGHT, PANEL, WHITE, heading);
    selector_display_band(HEADER_HEIGHT, FOOTER_Y - HEADER_HEIGHT, ROW, WHITE, detail);
    draw_footer(footer);
}

static void scan_library(void)
{
    view = VIEW_SCAN;
    xTaskNotify(storage_task_handle, REQUEST_SCAN, eSetValueWithOverwrite);
    draw_message("GAME LIBRARY", "Scanning microSD...", "");
}

static void finish_scan(rom_result_t result)
{
    if (result == ROM_OK && library->count > 0) {
        selected = 0;
        for (size_t i = 0; i < library->count; i++) {
            if (strcmp(library->names[i], selected_name) == 0) {
                selected = i;
                break;
            }
        }
        strcpy(selected_name, library->names[selected]);
        view = VIEW_LIST;
        draw_list(selected, true);
    } else {
        const char *message = "No GB or GBA ROMs in /roms";
        if (result == ROM_NO_CARD) {
            message = "SD card unavailable";
        } else if (result == ROM_NO_DIRECTORY) {
            message = "Missing /roms folder";
        } else if (result == ROM_IO_ERROR) {
            message = "SD read failed";
        }
        view = VIEW_RETRY;
        draw_message("GAME LIBRARY", message, "A:RETRY  MENU:SCAN");
    }
}

static void present_game_frame(const uint16_t *pixels, size_t pitch)
{
    bool game_boy = running_format == ROM_FORMAT_GB;
    submitted_frames += selector_display_offer_frame(pixels, pitch, game_boy ? GB_WIDTH : 240,
                                                      game_boy ? GB_HEIGHT : 160);
}

static void close_game(void)
{
    if (running_format == ROM_FORMAT_GB) gb_game_close();
    else gba_game_close();
    running_format = ROM_FORMAT_UNKNOWN;
}

static void enter_game(void)
{
    selector_display_band(0, DISPLAY_HEIGHT, 0, 0, "");
    blocked_keys = keypad_state();
    next_frame_us = esp_timer_get_time();
    stats_start_us = next_frame_us;
    emulated_frames = 0;
    submitted_frames = 0;
    view = VIEW_GAME;
}

static void finish_check(rom_result_t result)
{
    if (result == ROM_OK) {
        draw_message("GAME LIBRARY", "Loading game...", "");
        rom_format_t format = rom_format(selected_name);
        bool loaded = format == ROM_FORMAT_GB ? gb_game_start(selected_name, present_game_frame)
                                              : gba_game_start(selected_name, present_game_frame);
        if (loaded) {
            running_format = format;
            enter_game();
        } else {
            view = VIEW_INVALID;
            draw_message("LOAD ERROR", "Unsupported game or bad save", "B:BACK  MENU:SCAN");
        }
    } else if (result == ROM_INVALID) {
        view = VIEW_INVALID;
        draw_message("ROM ERROR", "Invalid or unsupported ROM", "B:BACK  MENU:SCAN");
    } else {
        view = VIEW_RETRY;
        draw_message("ROM ERROR", "Cannot read selected file", "A:RETRY  MENU:SCAN");
    }
}

static void draw_pause(const char *status)
{
    selector_display_band(0, HEADER_HEIGHT, PANEL, WHITE, "GAME PAUSED");
    selector_display_band(HEADER_HEIGHT, ROW_HEIGHT, pause_exit_selected ? ROW : FOCUS, WHITE, "Resume");
    selector_display_band(HEADER_HEIGHT + ROW_HEIGHT, ROW_HEIGHT, pause_exit_selected ? FOCUS : ROW,
                          WHITE, "Save and exit");
    selector_display_band(HEADER_HEIGHT + 2 * ROW_HEIGHT, FOOTER_Y - HEADER_HEIGHT - 2 * ROW_HEIGHT,
                          ROW, HINT, status);
    draw_footer("A:OK  B:RESUME");
}

static void handle_pause(gba_key_t key)
{
    if (key == KEY_UP || key == KEY_DOWN) {
        pause_exit_selected = key == KEY_DOWN;
        draw_pause("");
    } else if (key == KEY_B || key == KEY_MENU || (key == KEY_A && !pause_exit_selected)) {
        enter_game();
    } else if (key == KEY_A) {
        draw_pause("Saving...");
        bool saved = running_format == ROM_FORMAT_GB ? gb_game_save() : gba_game_save();
        if (saved) {
            close_game();
            view = VIEW_LIST;
            draw_list(selected, true);
        } else {
            draw_pause("Save failed. A:Retry");
        }
    }
}

static void run_game_frame(void)
{
    static const unsigned map[KEY_COUNT] = {
        [KEY_A] = RETRO_DEVICE_ID_JOYPAD_A, [KEY_B] = RETRO_DEVICE_ID_JOYPAD_B,
        [KEY_L] = RETRO_DEVICE_ID_JOYPAD_L, [KEY_R] = RETRO_DEVICE_ID_JOYPAD_R,
        [KEY_START] = RETRO_DEVICE_ID_JOYPAD_START, [KEY_SELECT] = RETRO_DEVICE_ID_JOYPAD_SELECT,
        [KEY_UP] = RETRO_DEVICE_ID_JOYPAD_UP, [KEY_DOWN] = RETRO_DEVICE_ID_JOYPAD_DOWN,
        [KEY_LEFT] = RETRO_DEVICE_ID_JOYPAD_LEFT, [KEY_RIGHT] = RETRO_DEVICE_ID_JOYPAD_RIGHT,
    };
    uint32_t held = keypad_state();
    blocked_keys &= held;
    uint16_t joypad = 0;
    for (gba_key_t key = KEY_UP; key < KEY_MENU; key++) {
        if (key != KEY_UNUSED && ((held & ~blocked_keys) & (1U << key))) {
            joypad |= 1U << map[key];
        }
    }
    bool render = selector_display_frame_ready();
    bool game_boy = running_format == ROM_FORMAT_GB;
    bool running = game_boy ? gb_game_run(joypad, render) : gba_game_run(joypad, render);
    if (!running) {
        selector_display_wait_frame();
        close_game();
        view = VIEW_RETRY;
        draw_message("ROM ERROR", game_boy ? "GB execution or read error" : "SD card read interrupted",
                     "A:RETRY  MENU:SCAN");
        return;
    }
    // One GBA frame is 280896 cycles at 16.78 MHz (~59.73 Hz).
    next_frame_us += 16743;
    int64_t now = esp_timer_get_time();
    emulated_frames++;
    if (now < next_frame_us || emulated_frames % 4 == 0) {
        vTaskDelay(1);
    }
    if (now > next_frame_us + 16743) {
        next_frame_us = now;
    }
    while (esp_timer_get_time() < next_frame_us) {
        vTaskDelay(1);
    }
    int64_t elapsed_us = now - stats_start_us;
    if (elapsed_us >= 5000000) {
        ESP_LOGI("gba", "Emulation %.1f fps, display submissions %.1f fps",
                 emulated_frames * 1000000.0 / elapsed_us, submitted_frames * 1000000.0 / elapsed_us);
        stats_start_us = now;
        emulated_frames = 0;
        submitted_frames = 0;
    }
}

static void handle_key(gba_key_t key)
{
    if (view == VIEW_SCAN || view == VIEW_CHECK) {
        return;
    }
    if (key == KEY_MENU || (key == KEY_A && view == VIEW_RETRY)) {
        scan_library();
        return;
    }
    if (key == KEY_B && view == VIEW_INVALID) {
        view = VIEW_LIST;
        draw_list(selected, true);
        return;
    }
    if (view != VIEW_LIST) {
        return;
    }
    if (key == KEY_A) {
        view = VIEW_CHECK;
        xTaskNotify(storage_task_handle, REQUEST_CHECK, eSetValueWithOverwrite);
        draw_message("GAME LIBRARY", "Checking ROM...", "");
        return;
    }

    int step = 0;
    switch (key) {
    case KEY_UP: step = -1; break;
    case KEY_DOWN: step = 1; break;
    case KEY_L: step = -ROWS; break;
    case KEY_R: step = ROWS; break;
    default: return;
    }
    int next = (int)selected + step;
    if (next < 0) {
        next = 0;
    } else if ((size_t)next >= library->count) {
        next = library->count - 1;
    }
    if ((size_t)next != selected) {
        size_t previous = selected;
        selected = next;
        strcpy(selected_name, library->names[selected]);
        draw_list(previous, false);
    }
}

static void show_spi_diagnostics(void)
{
    static const struct {
        uint32_t color;
        uint32_t ink;
        const char *label;
    } bars[] = {
        {0xff0000, WHITE, "RED"}, {0x00ff00, 0, "GREEN"}, {0x0000ff, WHITE, "BLUE"},
        {0xffffff, 0, "WHITE"}, {0x000000, WHITE, "BLACK"},
    };
    selector_display_band(0, 40, PANEL, WHITE, "SPI DIAGNOSTICS");
    for (size_t i = 0; i < sizeof(bars) / sizeof(bars[0]); i++) {
        selector_display_band(40 + i * 44, 44, bars[i].color, bars[i].ink, bars[i].label);
    }
    ESP_LOGI("gba", "TFT color strips transferred: %s", selector_display_available() ? "yes" : "no");
    selector_display_band(260, 28, ROW, WHITE, "SD: TESTING");
    draw_footer("A:RETEST  B:GAME LIST");

    const char *status;
    switch (sd_storage_probe()) {
    case SD_PROBE_OK: status = "SD: READ/WRITE OK"; break;
    case SD_PROBE_MOUNT_ERROR: status = "SD: MOUNT FAILED"; break;
    default: status = "SD: FILE TEST FAILED"; break;
    }
    selector_display_band(260, 28, ROW, WHITE, status);
}

static void spi_diagnostics(QueueHandle_t events)
{
    show_spi_diagnostics();
    xQueueReset(events);
    gba_key_t key;
    for (;;) {
        if (xQueueReceive(events, &key, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (key == KEY_B) {
            return;
        }
        if (key == KEY_A) {
            show_spi_diagnostics();
            xQueueReset(events);
        }
    }
}

void app_main(void)
{
    ESP_LOGI("gba", "ESP32-S3 GBA firmware started");
    const uint32_t caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    const size_t heap_total = heap_caps_get_total_size(caps);

    ESP_LOGI("gba", "PSRAM detected: %zu MiB; PSRAM heap: %zu KiB total, %zu KiB free",
             esp_psram_get_size() / (1024 * 1024), heap_total / 1024,
             heap_caps_get_free_size(caps) / 1024);

    library = heap_caps_calloc(1, sizeof(*library), caps);
    QueueHandle_t events = xQueueCreate(16, sizeof(gba_key_t));
    ESP_ERROR_CHECK(library && events ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(keypad_start(events));
    esp_err_t display_error = selector_display_init();
    if (display_error != ESP_OK) {
        ESP_LOGE("gba", "TFT initialization failed: %s", esp_err_to_name(display_error));
        vTaskDelay(pdMS_TO_TICKS(40));
    }
    bool diagnostics_requested = (keypad_state() & (1U << KEY_SELECT)) != 0;
#ifdef CONFIG_GBA_SPI_DIAGNOSTIC_BOOT
    diagnostics_requested = true;
#endif
    if (diagnostics_requested) {
        spi_diagnostics(events);
    }
    if (!selector_display_available()) {
        return;
    }
    ui_task_handle = xTaskGetCurrentTaskHandle();
    ESP_ERROR_CHECK(xTaskCreate(storage_task, "rom_storage", 6144, NULL, 3,
                               &storage_task_handle) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    scan_library();
    for (;;) {
        gba_key_t key;
        if (view == VIEW_GAME) {
            bool pause = false;
            while (xQueueReceive(events, &key, 0) == pdTRUE) {
                pause |= key == KEY_MENU;
            }
            if (pause) {
                selector_display_wait_frame();
                pause_exit_selected = false;
                view = VIEW_PAUSE;
                draw_pause("");
                xQueueReset(events);
            } else {
                run_game_frame();
            }
            continue;
        }
        uint32_t result;
        if (xTaskNotifyWait(0, 0, &result, 0) == pdTRUE) {
            xQueueReset(events);
            if (view == VIEW_SCAN) {
                finish_scan(result);
            } else if (view == VIEW_CHECK) {
                finish_check(result);
                xQueueReset(events);
            }
        }
        if (xQueueReceive(events, &key, pdMS_TO_TICKS(10)) == pdTRUE) {
            if (view == VIEW_PAUSE) {
                handle_pause(key);
                if (view != VIEW_PAUSE) {
                    xQueueReset(events);
                }
            } else if (view != VIEW_GAME) {
                handle_key(key);
            }
        }
    }
}
