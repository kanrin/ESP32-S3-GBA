#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef void (*gba_video_callback_t)(const uint16_t *frame, size_t pitch);

bool gba_game_start(const char *name, gba_video_callback_t video);
bool gba_game_run(uint16_t keys, bool render_video);
bool gba_game_save(void);
void gba_game_close(void);
