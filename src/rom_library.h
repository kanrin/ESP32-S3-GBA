#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

#define SD_MOUNT_POINT "/sdcard"
#define ROM_DIRECTORY SD_MOUNT_POINT "/roms"
#define ROM_NAME_SIZE 256
#define ROM_PATH_SIZE (sizeof(ROM_DIRECTORY) + ROM_NAME_SIZE)
#define ROM_LIMIT 512

typedef enum { ROM_FORMAT_UNKNOWN, ROM_FORMAT_GBA, ROM_FORMAT_GB } rom_format_t;

static inline rom_format_t rom_format(const char *name)
{
    const char *suffix = strrchr(name, '.');
    if (!suffix || suffix == name) return ROM_FORMAT_UNKNOWN;
    if (strcasecmp(suffix, ".gba") == 0) return ROM_FORMAT_GBA;
    if (strcasecmp(suffix, ".gb") == 0) return ROM_FORMAT_GB;
    return ROM_FORMAT_UNKNOWN;
}

bool gb_rom_header_valid(const uint8_t *header, size_t length, size_t file_size);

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
