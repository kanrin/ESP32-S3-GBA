#undef NDEBUG
#include <assert.h>
#include <unistd.h>

#include "../src/rom_library.h"
#undef SD_MOUNT_POINT
#define SD_MOUNT_POINT GBA_TEST_SD_ROOT
#include "../src/gba_game.c"

static uint16_t pixel;
static unsigned frames;

static void read_pixel(const uint16_t *data, size_t pitch)
{
    assert(pitch >= 480);
    pixel = data[0];
    frames++;
}

static void write_arm_word(FILE *file, uint32_t instruction)
{
    for (unsigned byte = 0; byte < 4; byte++) {
        assert(fputc((instruction >> (byte * 8)) & 0xff, file) != EOF);
    }
}

static void write_test_rom(const char *path, long code_offset, off_t size)
{
    // ARM code sets bitmap mode, paints the first pixel red and turns it
    // green when the active-low GBA A key is read from KEYINPUT.
    const uint32_t code[] = {
        0xe59f0030, 0xe59f1030, 0xe1c010b0, 0xe59f002c,
        0xe3a0101f, 0xe1c010b0, 0xe59f2024, 0xe1d210b0,
        0xe3110001, 0x03a01ff8, 0x01c010b0, 0xeafffffa,
        0, 0, 0x04000000, 0x403, 0x06000000, 0x04000130,
    };
    FILE *file = fopen(path, "wb");
    assert(file);
    write_arm_word(file, 0xea000000 | ((code_offset - 8) / 4));
    assert(fseek(file, 0xb2, SEEK_SET) == 0 && fputc(0x96, file) == 0x96);
    assert(fseek(file, code_offset, SEEK_SET) == 0);
    for (size_t i = 0; i < sizeof(code) / sizeof(code[0]); i++) {
        write_arm_word(file, code[i]);
    }
    assert(fflush(file) == 0 && ftruncate(fileno(file), size) == 0);
    assert(fclose(file) == 0);
}

int main(void)
{
    assert(mkdir(SD_MOUNT_POINT, 0777) == 0 || errno == EEXIST);
    assert(mkdir(ROM_DIRECTORY, 0777) == 0 || errno == EEXIST);
    write_test_rom(ROM_DIRECTORY "/smoke.gba", 0xc0, 512);
    assert(!gba_game_run(0, true));
    assert(!gba_game_start("missing.gba", read_pixel));
    assert(gba_game_start("smoke.gba", read_pixel));
    assert(!gba_game_start("smoke.gba", read_pixel));
    for (int i = 0; i < 5; i++) assert(gba_game_run(0, true));
    assert(frames == 5 && pixel == 0xf800);

    assert(gba_game_run(1 << RETRO_DEVICE_ID_JOYPAD_A, false));
    for (int i = 0; i < 299; i++) assert(gba_game_run(0, false));
    assert(frames == 5);
    assert(gba_game_run(0, true));
    assert(frames == 6 && pixel == 0x07c0);

    ((uint8_t *)retro_get_memory_data(RETRO_MEMORY_SAVE_RAM))[0] = 0x54;
    assert(gba_game_save());
    gba_game_close();
    assert(!gba_game_run(0, true) && !gba_game_save());
    assert(gba_game_start("smoke.gba", read_pixel));
    assert(((uint8_t *)retro_get_memory_data(RETRO_MEMORY_SAVE_RAM))[0] == 0x54);
    assert(gba_game_save());
    gba_game_close();
    assert(unlink(SAVE_DIRECTORY "/smoke.sav") == 0);
    assert(gba_game_start("smoke.gba", read_pixel));
    assert(((uint8_t *)retro_get_memory_data(RETRO_MEMORY_SAVE_RAM))[0] == 0x54);
    gba_game_close();

    write_test_rom(ROM_DIRECTORY "/paged.gba", 6 * 1024 * 1024, 8 * 1024 * 1024);
    assert(gba_game_start("paged.gba", read_pixel));
    for (int i = 0; i < 5; i++) assert(gba_game_run(0, true));
    assert(pixel == 0xf800);
    gba_game_close();
    assert(gba_game_start("paged.gba", read_pixel));
    assert(truncate(ROM_DIRECTORY "/paged.gba", 4 * 1024 * 1024) == 0);
    unsigned before_error = frames;
    assert(!gba_game_run(0, true));
    assert(frames == before_error);
    gba_game_close();
}
