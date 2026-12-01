// ROM-free check of the ADSP-2105's boot loader (lib/adsp2100, adsp2105_load_boot_data) on any byte order.
//
// The DCS board hands the loader the boot ROM as a byte stream (src/portable/dcs_board.cpp). The loader must read
// it the same way on every host: on the Xbox 360, big-endian, MAME's byte-swapped variant booted a scrambled
// program and the game had no sound. This loads a synthetic boot image and checks every program word against the
// stream (by arithmetic), then prints a hash that CI compares across byte orders (docs/xbox360.md).
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define MSB_FIRST
#else
#define LSB_FIRST
#endif
#define UINT32 uint32_t
#define HAS_ADSP2101 1
#define HAS_ADSP2105 1
#include "adsp2100/adsp2100.h"

#include <cstdint>
#include <cstdio>
#include <vector>

// The interpreter's program memory and hooks, which the loader doesn't use (src/portable/dcs_board.cpp has the real ones).
uint32_t* adsp2100_op_rom = nullptr;
uint32_t adsp2100_host_read_dm(uint32_t) { return 0; }
void adsp2100_host_write_dm(uint32_t, uint32_t) {}
uint32_t adsp2100_host_read_pm(uint32_t) { return 0; }
void adsp2100_host_write_pm(uint32_t, uint32_t) {}

int main()
{
    // A boot page: the word count, (byte 3 + 1) * 8, then a 24-bit opcode in the first three bytes of each four.
    const unsigned pages = 6;
    const unsigned words = 8 * (pages + 1);
    std::vector<uint8_t> image(words * 4);
    for (size_t i = 0; i < image.size(); ++i)
        image[i] = static_cast<uint8_t>(i * 37u + 11u);
    image[3] = static_cast<uint8_t>(pages);

    std::vector<uint32_t> program(0x4000, 0xdeadbeefu);
    adsp2105_load_boot_data(image.data(), program.data());

    int bad = 0;
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < words; ++i) {
        const uint32_t expected = static_cast<uint32_t>(image[i * 4] << 16 | image[i * 4 + 1] << 8 | image[i * 4 + 2]);
        if (program[i] != expected && bad++ < 8)
            std::fprintf(stderr, "word %u: %06x, expected %06x\n", i, program[i], expected);
        for (int b = 0; b < 32; b += 8)
            hash = (hash ^ ((program[i] >> b) & 0xffu)) * 16777619u;
    }
    if (program[words] != 0xdeadbeefu) {
        std::fprintf(stderr, "the loader wrote past the %u words its header gives\n", words);
        bad++;
    }
    if (bad) {
        std::fprintf(stderr, "dcs-boot-probe: %d words wrong\n", bad);
        return 1;
    }
    std::printf("dcs-boot-probe words=%u hash=%08x\n", words, hash);
    return 0;
}
