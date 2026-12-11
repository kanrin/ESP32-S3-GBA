#include "gba_game.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "libretro.h"
#include "rom_library.h"

#define SAVE_DIRECTORY SD_MOUNT_POINT "/saves"
#define SAVE_PATH_SIZE (sizeof(SAVE_DIRECTORY) + ROM_NAME_SIZE)

static char save_path[SAVE_PATH_SIZE];
static char backup_path[SAVE_PATH_SIZE];
static char temp_path[SAVE_PATH_SIZE];
static uint16_t input_mask;
static bool game_active;
static bool video_enabled;
static gba_video_callback_t present;
extern bool gpsp_rom_io_failed;

static void discard_perf_log(void) {}
static void poll_input(void) {}
static size_t discard_audio(const int16_t *data, size_t frames) { return frames; }

static bool environment(unsigned command, void *data)
{
    switch (command) {
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
        return *(enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_RGB565;
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
        return true;
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
        *(int *)data = video_enabled ? 1 : 0;
        return true;
    case RETRO_ENVIRONMENT_GET_PERF_INTERFACE:
        *(struct retro_perf_callback *)data = (struct retro_perf_callback){.perf_log = discard_perf_log};
        return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        struct retro_variable *variable = data;
        variable->value = strcmp(variable->key, "gpsp_bios") == 0 ? "builtin" : NULL;
        return variable->value != NULL;
    }
    default:
        return false;
    }
}

static int16_t input_state(unsigned port, unsigned device, unsigned index, unsigned id)
{
    if (port != 0 || device != RETRO_DEVICE_JOYPAD) {
        return 0;
    }
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) {
        return (int16_t)input_mask;
    }
    return id < 16 && (input_mask & (1U << id)) != 0;
}

static void video_frame(const void *data, unsigned width, unsigned height, size_t pitch)
{
    if (data && width == 240 && height == 160 && present && !gpsp_rom_io_failed) {
        present(data, pitch);
    }
}

static bool load_save(void)
{
    FILE *file = fopen(save_path, "rb");
    if (!file && errno == ENOENT) {
        file = fopen(backup_path, "rb");
    }
    if (!file) {
        return errno == ENOENT;
    }
    uint8_t *memory = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t capacity = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    size_t bytes = fread(memory, 1, capacity, file);
    // Imported saves can be smaller than gpSP's 128 KiB backing buffer.
    bool ok = bytes > 0 && !ferror(file);
    if (fclose(file) != 0) {
        ok = false;
    }
    return ok;
}

bool gba_game_start(const char *name, gba_video_callback_t video)
{
    if (game_active || !name) {
        return false;
    }
    size_t name_length = strlen(name);
    if (name_length <= 4 || name_length >= ROM_NAME_SIZE || strchr(name, '/')) {
        return false;
    }
    char path[ROM_PATH_SIZE];
    snprintf(path, sizeof(path), "%s/%s", ROM_DIRECTORY, name);
    int stem = (int)name_length - 4;
    snprintf(save_path, sizeof(save_path), "%s/%.*s.sav", SAVE_DIRECTORY, stem, name);
    snprintf(backup_path, sizeof(backup_path), "%s/%.*s.bak", SAVE_DIRECTORY, stem, name);
    snprintf(temp_path, sizeof(temp_path), "%s/%.*s.tmp", SAVE_DIRECTORY, stem, name);

    input_mask = 0;
    present = video;
    retro_set_environment(environment);
    retro_set_video_refresh(video_frame);
    retro_set_audio_sample_batch(discard_audio);
    retro_set_input_poll(poll_input);
    retro_set_input_state(input_state);
    retro_init();

    const struct retro_game_info game = {.path = path};
    if (!retro_load_game(&game)) {
        retro_deinit();
        present = NULL;
        return false;
    }
    game_active = true;
    if (!load_save()) {
        gba_game_close();
        return false;
    }
    return true;
}

bool gba_game_run(uint16_t keys, bool render_video)
{
    if (!game_active || gpsp_rom_io_failed) {
        return false;
    }
    input_mask = keys;
    video_enabled = render_video;
    retro_run();
    return !gpsp_rom_io_failed;
}

bool gba_game_save(void)
{
    if (!game_active) {
        return false;
    }
    if (mkdir(SAVE_DIRECTORY, 0775) != 0 && errno != EEXIST) {
        return false;
    }
    const void *memory = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    size_t length = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    FILE *file = fopen(temp_path, "wb");
    if (!file) {
        return false;
    }
    bool ok = fwrite(memory, 1, length, file) == length && fflush(file) == 0 && fsync(fileno(file)) == 0;
    if (fclose(file) != 0) {
        ok = false;
    }
    if (!ok) {
        unlink(temp_path);
        return false;
    }

    // FatFs rename does not replace an existing destination. Retain the
    // previous save so it can be recovered if power fails between renames.
    struct stat status;
    if (stat(save_path, &status) == 0) {
        if (!S_ISREG(status.st_mode) || (unlink(backup_path) != 0 && errno != ENOENT) ||
            rename(save_path, backup_path) != 0) {
            return false;
        }
    } else if (errno != ENOENT) {
        return false;
    }
    return rename(temp_path, save_path) == 0;
}

void gba_game_close(void)
{
    if (!game_active) {
        return;
    }
    game_active = false;
    retro_unload_game();
    retro_deinit();
    present = NULL;
}
