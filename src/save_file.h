#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "rom_library.h"

typedef struct {
    char current[ROM_NAME_SIZE + 32];
    char backup[ROM_NAME_SIZE + 32];
    char temp[ROM_NAME_SIZE + 32];
} save_file_t;

void save_file_init(save_file_t *save, const char *dir, const char *name, size_t stem);
bool save_file_load(const save_file_t *save, void *memory, size_t length);
bool save_file_write(const save_file_t *save, const void *memory, size_t length);
