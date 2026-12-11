#include "rom_library.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "sd_storage.h"

static const char *TAG = "rom_library";

static int compare_names(const void *a, const void *b)
{
    int order = strcasecmp(a, b);
    return order ? order : strcmp(a, b);
}

rom_result_t rom_scan(rom_library_t *library)
{
    library->count = 0;
    library->truncated = false;
    esp_err_t err = sd_storage_remount();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "SD mount failed: %s", esp_err_to_name(err));
        return ROM_NO_CARD;
    }

    DIR *dir = opendir(ROM_DIRECTORY);
    if (!dir) {
        int error = errno;
        ESP_LOGW(TAG, "Cannot open %s: %s", ROM_DIRECTORY, strerror(error));
        return error == ENOENT || error == ENOTDIR ? ROM_NO_DIRECTORY : ROM_IO_ERROR;
    }

    int read_error;
    for (;;) {
        errno = 0;
        const struct dirent *entry = readdir(dir);
        if (!entry) {
            read_error = errno;
            break;
        }
        size_t length = strlen(entry->d_name);
        if (entry->d_type != DT_REG || length >= ROM_NAME_SIZE - 1 ||
            rom_format(entry->d_name) == ROM_FORMAT_UNKNOWN) {
            continue;
        }
        if (library->count == ROM_LIMIT) {
            library->truncated = true;
            read_error = 0;
            break;
        }
        memcpy(library->names[library->count++], entry->d_name, length + 1);
    }
    closedir(dir);
    if (read_error) {
        ESP_LOGW(TAG, "Directory read failed: %s", strerror(read_error));
        library->count = 0;
        return ROM_IO_ERROR;
    }
    qsort(library->names, library->count, sizeof(library->names[0]), compare_names);
    ESP_LOGI(TAG, "Found %zu ROMs%s", library->count, library->truncated ? " (limit reached)" : "");
    return ROM_OK;
}

rom_result_t rom_check(const char *name)
{
    rom_format_t format = rom_format(name);
    if (format == ROM_FORMAT_UNKNOWN) return ROM_INVALID;
    char path[ROM_PATH_SIZE];
    snprintf(path, sizeof(path), "%s/%s", ROM_DIRECTORY, name);
    FILE *file = fopen(path, "rb");
    if (!file) {
        ESP_LOGW(TAG, "Cannot open %s: %s", path, strerror(errno));
        return ROM_IO_ERROR;
    }
    struct stat status;
    if (fstat(fileno(file), &status) != 0) {
        fclose(file);
        return ROM_IO_ERROR;
    }
    if (status.st_size > 32 * 1024 * 1024) {
        fclose(file);
        return ROM_INVALID;
    }
    uint8_t header[0x150];
    size_t required = format == ROM_FORMAT_GB ? 0x150 : 0xc0;
    size_t size = fread(header, 1, required, file);
    bool io_error = ferror(file) != 0;
    fclose(file);
    if (io_error) {
        return ROM_IO_ERROR;
    }
    if (size != required || (format == ROM_FORMAT_GB
            ? !gb_rom_header_valid(header, size, status.st_size) : header[0xb2] != 0x96)) {
        ESP_LOGW(TAG, "Invalid or unsupported ROM: %s", path);
        return ROM_INVALID;
    }
    ESP_LOGI(TAG, "Selected ROM: %s", path);
    return ROM_OK;
}
