#include "sd_storage.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "rom_library.h"
#include "sdkconfig.h"

static const char *TAG = "sd_storage";
static bool bus_ready;
static sdmmc_card_t *card;

esp_err_t sd_storage_remount(void)
{
    if (card) {
        esp_err_t err = esp_vfs_fat_sdcard_unmount(SD_MOUNT_POINT, card);
        card = NULL;
        if (err != ESP_OK) {
            return err;
        }
    }
    if (!bus_ready) {
        const spi_bus_config_t bus = {
            .mosi_io_num = 11, .miso_io_num = 13, .sclk_io_num = 12,
            .quadwp_io_num = -1, .quadhd_io_num = -1,
        };
        esp_err_t err = spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO);
        if (err != ESP_OK) {
            return err;
        }
        bus_ready = true;
    }

    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI3_HOST;
    host.max_freq_khz = CONFIG_GBA_SD_CLOCK_MHZ * 1000;
    sdspi_device_config_t device = SDSPI_DEVICE_CONFIG_DEFAULT();
    device.host_id = SPI3_HOST;
    device.gpio_cs = 14;
    const esp_vfs_fat_sdmmc_mount_config_t config = {
        .format_if_mount_failed = false,
        .max_files = 2,
    };
    esp_err_t err = esp_vfs_fat_sdspi_mount(SD_MOUNT_POINT, &host, &device, &config, &card);
    if (err == ESP_OK) {
        uint64_t bytes = (uint64_t)card->csd.capacity * card->csd.sector_size;
        ESP_LOGI(TAG, "Mounted SPI3 microSD: %" PRIu64 " MiB at %d kHz",
                 bytes / (1024 * 1024), card->real_freq_khz);
    }
    return err;
}

static bool verify_test_file(char *path)
{
    uint8_t expected[512];
    uint8_t actual[sizeof(expected)];
    for (size_t i = 0; i < sizeof(expected); i++) {
        expected[i] = (uint8_t)(i * 13U + (i >> 8));
    }

    int fd = mkstemp(path);
    if (fd < 0) {
        ESP_LOGW(TAG, "Creating temporary test file failed: %s", strerror(errno));
        return false;
    }
    bool ok = write(fd, expected, sizeof(expected)) == sizeof(expected) && fsync(fd) == 0;
    if (close(fd) != 0) {
        ok = false;
    }
    if (ok) {
        fd = open(path, O_RDONLY);
        if (fd < 0) {
            ok = false;
        } else {
            ok = read(fd, actual, sizeof(actual)) == sizeof(actual) &&
                 memcmp(actual, expected, sizeof(expected)) == 0;
            if (close(fd) != 0) {
                ok = false;
            }
        }
    }
    if (unlink(path) != 0) {
        ESP_LOGW(TAG, "Removing %s failed: %s", path, strerror(errno));
        ok = false;
    }
    return ok;
}

sd_probe_result_t sd_storage_probe(void)
{
    esp_err_t err = sd_storage_remount();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Diagnostic mount failed: %s", esp_err_to_name(err));
        return SD_PROBE_MOUNT_ERROR;
    }
    char path[] = SD_MOUNT_POINT "/SPXXXXXX";
    if (!verify_test_file(path)) {
        ESP_LOGW(TAG, "Diagnostic write, read-back, or cleanup failed");
        return SD_PROBE_IO_ERROR;
    }
    ESP_LOGI(TAG, "Diagnostic write, read-back, and cleanup passed (512 bytes)");
    return SD_PROBE_OK;
}
