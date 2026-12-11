#pragma once

#include "gba_game.h"

#define GB_WIDTH 160
#define GB_HEIGHT 144

bool gb_game_start(const char *name, gba_video_callback_t video);
bool gb_game_run(uint16_t keys, bool render_video);
bool gb_game_save(void);
void gb_game_close(void);
