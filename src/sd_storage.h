#pragma once

#include "esp_err.h"

typedef enum {
    SD_PROBE_OK,
    SD_PROBE_MOUNT_ERROR,
    SD_PROBE_IO_ERROR,
} sd_probe_result_t;

esp_err_t sd_storage_remount(void);
sd_probe_result_t sd_storage_probe(void);
