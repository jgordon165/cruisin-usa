/* The DCS sound board from your ROM set, as hashes of its output: CI's ROM parity job runs it on the PC and on
 * big-endian PowerPC under qemu and compares (.github/workflows/xbox360.yml, docs/xbox360.md). It boots the board
 * as the game does (dcs_board_create), sends a fixed series of commands, and prints a hash and the peak level of
 * each quarter second. The commands needn't be the game's: the point is the same samples on both byte orders.
 *
 *   dcs-probe [roms/crusnusa.zip] [seconds]      run from the repository root; default 6 seconds */
#include "dcs_board.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char** argv) {
    const char* zip = argc > 1 ? argv[1] : "roms/crusnusa.zip";
    const int seconds = argc > 2 ? atoi(argv[2]) : 6;
    const int block = DCS_BOARD_SAMPLE_RATE / 4;
    char error[256];
    dcs_board* board = dcs_board_create(zip, error, sizeof error);
    int nonzero = 0;
    if (board == NULL) {
        fprintf(stderr, "dcs-probe: %s\n", error);
        return 1;
    }
    printf("dcs-probe: board started from %s\n", zip);
    for (int b = 0; b < seconds * 4; ++b) {
        uint32_t hash = 2166136261u;
        int peak = 0;
        /* Every half second another command: the board's own command range, low numbers first. */
        if (b % 2 == 0) {
            dcs_board_send_command(board, (uint16_t)(b / 2 + 1));
        }
        for (int i = 0; i < block; ++i) {
            const int16_t s = dcs_board_next_sample(board);
            const int level = s < 0 ? -s : s;
            hash = (hash ^ (uint16_t)s) * 16777619u;
            if (level > peak) peak = level;
            nonzero += s != 0;
        }
        printf("%5.2fs %08x peak %d\n", b / 4.0, hash, peak);
    }
    printf("dcs-probe: %d nonzero samples\n", nonzero);
    dcs_board_destroy(board);
    return 0;
}
