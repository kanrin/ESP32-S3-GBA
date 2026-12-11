#pragma once

#include <stdbool.h>
#include <stddef.h>

#define SD_MOUNT_POINT "/sdcard"
#define ROM_DIRECTORY SD_MOUNT_POINT "/roms"
#define ROM_NAME_SIZE 256
#define ROM_PATH_SIZE (sizeof(ROM_DIRECTORY) + ROM_NAME_SIZE)
#define ROM_LIMIT 512

typedef struct {
    size_t count;
    bool truncated;
    char names[ROM_LIMIT][ROM_NAME_SIZE];
} rom_library_t;

typedef enum {
    ROM_OK,
    ROM_NO_CARD,
    ROM_NO_DIRECTORY,
    ROM_IO_ERROR,
    ROM_INVALID,
} rom_result_t;

rom_result_t rom_scan(rom_library_t *library);
rom_result_t rom_check(const char *name);
