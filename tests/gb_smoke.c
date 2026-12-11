#undef NDEBUG
#include <assert.h>
#include <unistd.h>

#include "../src/rom_library.h"
#undef SD_MOUNT_POINT
#define SD_MOUNT_POINT GB_TEST_SD_ROOT
#include "../src/gb_game.c"

static uint16_t pixel;
static unsigned frames;

static void read_pixel(const uint16_t *data, size_t pitch)
{
    assert(pitch == GB_WIDTH * sizeof(*data));
    pixel = data[0];
    frames++;
}

static void write_fixture(uint8_t cgb, bool corrupt)
{
    uint8_t image[32768] = {0};
    const uint8_t program[] = {
        // Disable LCD, set palette, write tile zero with color 1, then enable LCD.
        0xaf, 0xe0, 0x40, 0x3e, 0xe4, 0xe0, 0x47, 0x21, 0x00, 0x80, 0x06, 0x08,
        0x3e, 0xff, 0x22, 0xaf, 0x22, 0x05, 0x20, 0xf8, 0x3e, 0x91, 0xe0, 0x40,
        // Select action buttons, then change color 1 to the darkest shade on A.
        0x3e, 0x10, 0xe0, 0x00, 0xf0, 0x00, 0xe6, 0x01, 0x20, 0xf6,
        0x3e, 0xec, 0xe0, 0x47, 0x18, 0xf0,
    };
    image[0x100] = 0xc3;
    image[0x101] = 0x50;
    image[0x102] = 0x01;
    image[0x143] = cgb;
    image[0x147] = 3;
    image[0x149] = 2;
    for (int i = 0x134; i <= 0x14c; i++) image[0x14d] -= image[i] + 1;
    if (corrupt) image[0x14d]++;
    memcpy(image + 0x150, program, sizeof(program));
    FILE *file = fopen(ROM_DIRECTORY "/smoke.GB", "wb");
    assert(file && fwrite(image, 1, sizeof(image), file) == sizeof(image));
    assert(fclose(file) == 0);
}

int main(void)
{
    assert(rom_format("smoke.GB") == ROM_FORMAT_GB && rom_format("test.GbA") == ROM_FORMAT_GBA);
    assert(rom_format("test.gbc") == ROM_FORMAT_UNKNOWN && rom_format(".gb") == ROM_FORMAT_UNKNOWN);
    assert(mkdir(SD_MOUNT_POINT, 0777) == 0 || errno == EEXIST);
    assert(mkdir(ROM_DIRECTORY, 0777) == 0 || errno == EEXIST);
    write_fixture(0xc0, false);
    assert(!gb_game_start("smoke.GB", read_pixel));
    write_fixture(0, true);
    assert(!gb_game_start("smoke.GB", read_pixel));
    write_fixture(0x80, false);
    assert(gb_game_start("smoke.GB", read_pixel));

    for (int i = 0; i < 4; i++) assert(gb_game_run(0, true));
    assert(frames == 4 && pixel == 0xa58c);
    assert(gb_game_run(1 << RETRO_DEVICE_ID_JOYPAD_A, false));
    assert(frames == 4);
    assert(gb_game_run(0, true));
    assert(frames == 5 && pixel == 0x1984);

    __gb_write(&gb, 0x0000, 0x0a);
    __gb_write(&gb, 0xa000, 0x53);
    assert(__gb_read(&gb, 0xa000) == 0x53);
    assert(gb_game_save());
    gb_game_close();
    assert(!gb_game_run(0, true));
    assert(gb_game_start("smoke.GB", read_pixel));
    __gb_write(&gb, 0x0000, 0x0a);
    assert(__gb_read(&gb, 0xa000) == 0x53);
    assert(access(GB_SAVE_DIR "/smoke.sav", F_OK) == 0);
    assert(access(SAVE_ROOT "/smoke.sav", F_OK) != 0);
    gb_game_close();

    FILE *file = fopen(ROM_DIRECTORY "/smoke.GB", "r+b");
    uint8_t header[0x150];
    assert(file && fread(header, 1, sizeof(header), file) == sizeof(header));
    header[0x147] = 0x19;
    header[0x148] = 8;
    header[0x149] = 0;
    header[0x14d] = 0;
    for (int i = 0x134; i <= 0x14c; i++) header[0x14d] -= header[i] + 1;
    rewind(file);
    assert(fwrite(header, 1, sizeof(header), file) == sizeof(header) && fflush(file) == 0);
    assert(ftruncate(fileno(file), 8 * 1024 * 1024) == 0);
    assert(fseek(file, 6 * 1024 * 1024, SEEK_SET) == 0 && fputc(0xa5, file) == 0xA5);
    assert(fclose(file) == 0);
    assert(gb_game_start("smoke.GB", read_pixel) && !rom && banks);
    __gb_write(&gb, 0x2000, 0x80);
    __gb_write(&gb, 0x3000, 0x01);
    assert(__gb_read(&gb, 0x4000) == 0xa5);
    assert(gb_game_run(0, true));
    gb_game_close();
}
