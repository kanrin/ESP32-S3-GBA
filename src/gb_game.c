#include "gb_game.h"

#include <errno.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#include "libretro.h"
#include "rom_library.h"
#include "save_file.h"
#include "third_party/peanut_gb.h"

#define SAVE_ROOT SD_MOUNT_POINT "/saves"
#define GB_SAVE_DIR SAVE_ROOT "/gb"
enum { GB_BANK_SIZE = 16384, GB_ROM_CACHED_BANKS = 4 };

static struct gb_s gb;
static uint8_t *rom;
static size_t rom_size;
static FILE *rom_file;
static uint8_t *banks;
static unsigned bank_ids[GB_ROM_CACHED_BANKS];
static uint8_t *cart_ram;
static size_t cart_ram_size;
static bool battery;
static uint16_t *frame;
static gba_video_callback_t present;
static save_file_t save;
static jmp_buf abort_frame;

bool gb_rom_header_valid(const uint8_t *header, size_t length, size_t file_size)
{
    if (length < 0x150 || header[0x143] == 0xc0 || header[0x148] > 8 || header[0x149] > 5) {
        return false;
    }
    const uint8_t mapper = header[0x147];
    if (!(mapper <= 3 || mapper == 5 || mapper == 6 || mapper == 8 || mapper == 9 ||
          (mapper >= 0x0f && mapper <= 0x13) || (mapper >= 0x19 && mapper <= 0x1b))) {
        return false;
    }
    uint8_t checksum = 0;
    for (size_t i = 0x134; i <= 0x14c; i++) {
        checksum -= header[i] + 1;
    }
    return checksum == header[0x14d] && file_size == ((size_t)32768 << header[0x148]);
}

static uint8_t read_rom(struct gb_s *core, uint_fast32_t addr)
{
    if (addr >= rom_size) return 0xff;
    if (rom) return rom[addr];
    unsigned bank = addr / GB_BANK_SIZE;
    unsigned slot = bank % GB_ROM_CACHED_BANKS;
    uint8_t *data = banks + slot * GB_BANK_SIZE;
    if (bank_ids[slot] != bank) {
        if (fseek(rom_file, (long)bank * GB_BANK_SIZE, SEEK_SET) != 0 ||
            fread(data, 1, GB_BANK_SIZE, rom_file) != GB_BANK_SIZE) {
            longjmp(abort_frame, 1);
        }
        bank_ids[slot] = bank;
    }
    return data[addr % GB_BANK_SIZE];
}

static uint8_t read_ram(struct gb_s *core, uint_fast32_t addr)
{
    return addr < cart_ram_size ? cart_ram[addr] : 0xff;
}

static void write_ram(struct gb_s *core, uint_fast32_t addr, uint8_t value)
{
    if (addr < cart_ram_size) cart_ram[addr] = value;
}

static void fatal_error(struct gb_s *core, enum gb_error_e error, uint16_t address)
{
    longjmp(abort_frame, 1);
}

static void draw_line(struct gb_s *core, const uint8_t pixels[GB_WIDTH], uint_fast8_t line)
{
    static const uint16_t palette[] = {0xe7f4, 0xa58c, 0x5366, 0x1984};
    for (size_t x = 0; x < GB_WIDTH; x++) {
        frame[line * GB_WIDTH + x] = palette[pixels[x] & 3];
    }
}

bool gb_game_start(const char *name, gba_video_callback_t video)
{
    if (frame || !name || rom_format(name) != ROM_FORMAT_GB || strlen(name) >= ROM_NAME_SIZE || strchr(name, '/')) {
        return false;
    }
    char path[ROM_PATH_SIZE];
    snprintf(path, sizeof(path), "%s/%s", ROM_DIRECTORY, name);
    rom_file = fopen(path, "rb");
    if (!rom_file) return false;

    struct stat status;
    uint8_t header[0x150];
    if (fstat(fileno(rom_file), &status) != 0 || fread(header, 1, sizeof(header), rom_file) != sizeof(header) ||
        !gb_rom_header_valid(header, sizeof(header), status.st_size)) {
        goto fail;
    }
    rom_size = status.st_size;
    frame = malloc(GB_WIDTH * GB_HEIGHT * sizeof(*frame));
    if (!frame) goto fail;
    if (rom_size <= 4 * 1024 * 1024) rom = malloc(rom_size);
    if (rom) {
        if (fseek(rom_file, 0, SEEK_SET) != 0 || fread(rom, 1, rom_size, rom_file) != rom_size) goto fail;
        fclose(rom_file);
        rom_file = NULL;
    } else {
        banks = malloc(GB_BANK_SIZE * GB_ROM_CACHED_BANKS);
        if (!banks) goto fail;
        memset(bank_ids, 0xff, sizeof(bank_ids));
    }
    memset(&gb, 0, sizeof(gb));
    if (setjmp(abort_frame) != 0 || gb_init(&gb, read_rom, read_ram, write_ram, fatal_error, NULL) != GB_INIT_NO_ERROR ||
        gb_get_save_size_s(&gb, &cart_ram_size) != 0) {
        goto fail;
    }

    uint8_t mapper = header[0x147];
    battery = mapper == 0x03 || mapper == 0x06 || mapper == 0x09 ||
              mapper == 0x10 || mapper == 0x13 || mapper == 0x1b;
    if (cart_ram_size) {
        cart_ram = malloc(cart_ram_size);
        if (!cart_ram) goto fail;
        memset(cart_ram, 0xff, cart_ram_size);
    }
    save_file_init(&save, GB_SAVE_DIR, name, strlen(name) - 3);
    if (battery && cart_ram_size && !save_file_load(&save, cart_ram, cart_ram_size)) goto fail;
    gb_init_lcd(&gb, draw_line);
    memset(frame, 0, GB_WIDTH * GB_HEIGHT * sizeof(*frame));
    present = video;
    return true;

fail:
    gb_game_close();
    return false;
}

bool gb_game_run(uint16_t keys, bool render_video)
{
    if (!frame || setjmp(abort_frame) != 0) return false;
    static const unsigned ids[] = {
        RETRO_DEVICE_ID_JOYPAD_A, RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_SELECT,
        RETRO_DEVICE_ID_JOYPAD_START, RETRO_DEVICE_ID_JOYPAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_LEFT,
        RETRO_DEVICE_ID_JOYPAD_UP, RETRO_DEVICE_ID_JOYPAD_DOWN,
    };
    gb.direct.joypad = 0xff;
    for (size_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
        if (keys & (1U << ids[i])) gb.direct.joypad &= ~(1U << i);
    }
    gb.display.lcd_draw_line = render_video ? draw_line : NULL;
    gb_run_frame(&gb);
    if (render_video && present) {
        if (!(gb.hram_io[IO_LCDC] & LCDC_ENABLE)) {
            memset(frame, 0xff, GB_WIDTH * GB_HEIGHT * sizeof(*frame));
        }
        present(frame, GB_WIDTH * sizeof(*frame));
    }
    return true;
}

bool gb_game_save(void)
{
    if (!frame) return false;
    if (!battery || !cart_ram_size) return true;
    if (mkdir(SAVE_ROOT, 0775) != 0 && errno != EEXIST) return false;
    if (mkdir(GB_SAVE_DIR, 0775) != 0 && errno != EEXIST) return false;
    return save_file_write(&save, cart_ram, cart_ram_size);
}

void gb_game_close(void)
{
    if (rom_file) fclose(rom_file);
    free(rom);
    free(banks);
    free(cart_ram);
    free(frame);
    rom_file = NULL;
    rom = banks = cart_ram = NULL;
    frame = NULL;
    rom_size = cart_ram_size = 0;
    present = NULL;
}
