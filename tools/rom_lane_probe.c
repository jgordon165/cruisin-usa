/* ROM-free check of the ROM loader (src/portable/rom.c) on any byte order.
 *
 * The 4.5 set is twenty 512 KiB chips, four to a bank, each giving one byte lane of the board's 32-bit words.
 * This writes a synthetic ZIP with those entry names and a known pattern in each chip, loads it with
 * portable_rom_load, and checks every word against the value the lanes make (by arithmetic, not by memory
 * layout), then that a set with a chip missing is refused. It prints a hash of the words, which must be the
 * same on every host: CI compares the PC against big-endian PowerPC under qemu (docs/xbox360.md).
 *
 *   rom-lane-probe <scratch.zip>
 */
#include "machine.h"
#include "miniz.h"
#include "rom.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CHIP_BYTES = CRUSN_PROGRAM_ROM_WORDS, CHIPS = 20 };

/* The 4.5 set's chips in rom.c's order: bank by bank, byte lanes 0 to 3. */
static const char* const CHIP_NAMES[CHIPS] = {
    "v4.5_4-11-95_cruisn_usa_u10_86b3.u10", "v4.5_4-11-95_cruisn_usa_u11_6d73.u11",
    "v4.5_4-11-95_cruisn_usa_u12_4b32.u12", "v4.5_4-11-95_cruisn_usa_u13_430e.u13",
    "l1_cruisin_u.s.a._game_rom_u14.u14", "l1_cruisin_u.s.a._game_rom_u15.u15",
    "l1_cruisin_u.s.a._game_rom_u16.u16", "l1_cruisin_u.s.a._game_rom_u17.u17",
    "l1_cruisin_u.s.a._game_rom_u18.u18", "l1_cruisin_u.s.a._game_rom_u19.u19",
    "l1_cruisin_u.s.a._game_rom_u20.u20", "l1_cruisin_u.s.a._game_rom_u21.u21",
    "l1_cruisin_u.s.a._game_rom_u22.u22", "l1_cruisin_u.s.a._game_rom_u23.u23",
    "l1_cruisin_u.s.a._game_rom_u24.u24", "l1_cruisin_u.s.a._game_rom_u25.u25",
    "l1_cruisin_u.s.a._game_rom_u26.u26", "l1_cruisin_u.s.a._game_rom_u27.u27",
    "l1_cruisin_u.s.a._game_rom_u28.u28", "l1_cruisin_u.s.a._game_rom_u29.u29",
};

static uint8_t chip_byte(int chip, uint32_t offset) {
    uint32_t x = offset * 2654435761u + (uint32_t)chip * 0x9E3779B9u;
    x ^= x >> 15;
    return (uint8_t)(x ^ (x >> 7) ^ (uint32_t)chip);
}

static int write_set(const char* path, int skip_chip) {
    mz_zip_archive zip;
    uint8_t* data = malloc(CHIP_BYTES);
    int ok = data != NULL;
    memset(&zip, 0, sizeof zip);
    ok = ok && mz_zip_writer_init_file(&zip, path, 0);
    for (int chip = 0; ok && chip < CHIPS; ++chip) {
        if (chip == skip_chip) {
            continue;
        }
        for (uint32_t i = 0; i < CHIP_BYTES; ++i) {
            data[i] = chip_byte(chip, i);
        }
        ok = mz_zip_writer_add_mem(&zip, CHIP_NAMES[chip], data, CHIP_BYTES, MZ_BEST_SPEED);
    }
    ok = ok && mz_zip_writer_finalize_archive(&zip);
    mz_zip_writer_end(&zip);
    free(data);
    return ok ? 0 : -1;
}

static u32 words[CRUSN_ROM_WORDS];

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "rom-lane-probe.zip";
    uint32_t hash = 2166136261u;
    size_t bad = 0;

    if (write_set(path, -1) != 0) {
        fprintf(stderr, "rom-lane-probe: could not write %s\n", path);
        return 1;
    }
    if (portable_rom_load(path, words, CRUSN_ROM_WORDS) != 0) {
        fprintf(stderr, "rom-lane-probe: portable_rom_load refused the synthetic set\n");
        return 1;
    }
    for (size_t w = 0; w < CRUSN_ROM_WORDS; ++w) {
        const int bank = (int)(w / CHIP_BYTES);
        const uint32_t offset = (uint32_t)(w % CHIP_BYTES);
        u32 expected = 0;
        if (bank < CHIPS / 4) {
            for (int lane = 0; lane < 4; ++lane) {
                expected |= (u32)chip_byte(bank * 4 + lane, offset) << (lane * 8);
            }
        }
        if (words[w] != expected && bad++ < 8) {
            fprintf(stderr, "word %06zx: %08x, expected %08x\n", w, (unsigned)words[w], (unsigned)expected);
        }
        for (int i = 0; i < 32; i += 8) {
            hash = (hash ^ ((words[w] >> i) & 0xffu)) * 16777619u;
        }
    }
    if (bad) {
        fprintf(stderr, "rom-lane-probe: %zu words differ\n", bad);
        return 1;
    }
    if (write_set(path, 7) != 0 || portable_rom_load(path, words, CRUSN_ROM_WORDS) == 0) {
        fprintf(stderr, "rom-lane-probe: a set without u17 was not refused\n");
        return 1;
    }
    remove(path);
    printf("rom-lane-probe words=%u hash=%08x\n", (unsigned)CRUSN_ROM_WORDS, (unsigned)hash);
    return 0;
}
