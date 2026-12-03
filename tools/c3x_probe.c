/* ROM-free check of the translated TMS320C3x floating point (src/portable/c3x_float.c).
 *
 * Runs every operation over a fixed pseudo-random sequence of operands (raw C3x words with every exponent,
 * near-ties, zeros and extremes, and doubles) and prints one FNV-1a hash per operation. The output must be
 * identical on every host: CI compares the PC (little-endian, 64-bit) against 32-bit big-endian PowerPC under
 * qemu, the Xbox 360's byte order and word size (docs/xbox360.md, "Big-endian checks").
 *
 *   c3x-probe [iterations]      default 2000000
 */
#include "c3x_float.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char* name;
    uint32_t hash;
} probe_hash;

enum { OP_LOAD, OP_ROUNDTRIP, OP_DOUBLE, OP_SHORT, OP_RND, OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_NEG_ABS, OP_CMP,
       OP_FIX, OP_ADDI, OP_LDI, OP_FLOAT, OP_RAW_FLOAT, OP_RAW_DOUBLE, OP_COUNT };

static probe_hash hashes[OP_COUNT] = {
    { "load", 2166136261u }, { "store/ldf/stf", 2166136261u }, { "from_double", 2166136261u },
    { "load_short", 2166136261u }, { "rnd", 2166136261u }, { "add", 2166136261u }, { "sub", 2166136261u },
    { "mul", 2166136261u }, { "div", 2166136261u }, { "neg/abs", 2166136261u }, { "cmp", 2166136261u },
    { "fix", 2166136261u }, { "addi", 2166136261u }, { "ldi", 2166136261u }, { "to_float", 2166136261u },
    { "ldf(any float)", 2166136261u }, { "from_double(any)", 2166136261u },
};

static uint64_t rng_state = 0x9E3779B97F4A7C15ull;

static uint32_t next32(void) {
    /* xorshift64*: the same sequence on every host. */
    rng_state ^= rng_state >> 12;
    rng_state ^= rng_state << 25;
    rng_state ^= rng_state >> 27;
    return (uint32_t)((rng_state * 0x2545F4914F6CDD1Dull) >> 32);
}

static void mix32(int op, uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        hashes[op].hash = (hashes[op].hash ^ ((value >> (i * 8)) & 0xffu)) * 16777619u;
    }
}

/* The whole register, not just its stored 32 bits: the extended precision is what later operations see. */
static void mix_reg(int op, c3x_reg_t value) {
    mix32(op, (uint32_t)value.bits);
    mix32(op, (uint32_t)(value.bits >> 32));
}

/* A raw C3x word: exponent in the top byte (two's complement), sign and fraction below. Biased toward the
   cases that matter: zero (-128), the extremes, equal and adjacent exponents, all-ones and near-tie fractions. */
static uint32_t raw_operand(void) {
    const uint32_t r = next32();
    uint32_t exponent;
    uint32_t mantissa = next32();
    switch (r & 7u) {
    case 0: exponent = 0x80u; break;                      /* -128: zero */
    case 1: exponent = (r >> 8) & 1u ? 0x7fu : 0x81u; break; /* the largest and smallest normal exponents */
    case 2: exponent = (r >> 8) & 0x0fu; break;           /* small positive exponents */
    case 3: exponent = (0x100u - ((r >> 8) & 0x0fu)) & 0xffu; break;
    default: exponent = (r >> 8) & 0xffu; break;
    }
    switch ((r >> 16) & 7u) {
    case 0: mantissa &= 0x80000000u; break;               /* fraction zero */
    case 1: mantissa |= 0x7fffffffu; break;               /* fraction all ones */
    case 2: mantissa = (mantissa & 0xffffff00u) | 0x80u; break; /* a rounding tie in the low byte */
    case 3: mantissa = (mantissa & 0xffffff00u) | 0x7fu; break;
    default: break;
    }
    return (exponent << 24) | (mantissa >> 8);
}

static double double_operand(void) {
    const uint32_t r = next32();
    const int32_t whole = (int32_t)next32();
    switch (r & 3u) {
    case 0: return (double)whole;
    case 1: return (double)whole / (double)(1u << (r >> 27));
    case 2: return (double)(int16_t)r * 0.001;
    default: return (double)whole * 1e-9;
    }
}

static long inline_mismatches;

int main(int argc, char** argv) {
    long iterations = argc > 1 ? strtol(argv[1], NULL, 10) : 2000000;
    if (iterations <= 0) {
        return 2;
    }
    for (long i = 0; i < iterations; ++i) {
        const c3x_reg_t a = c3x_load(raw_operand());
        const c3x_reg_t b = c3x_load(raw_operand());
        mix_reg(OP_LOAD, a);
        mix32(OP_ROUNDTRIP, c3x_store(a));
        mix_reg(OP_ROUNDTRIP, c3x_ldf(c3x_stf(a)));
        mix_reg(OP_DOUBLE, c3x_from_double(double_operand()));
        mix_reg(OP_DOUBLE, c3x_from_short_double(double_operand()));
        mix_reg(OP_SHORT, c3x_load_short((uint16_t)next32()));
        mix_reg(OP_RND, c3x_rnd(a));
        mix_reg(OP_RND, c3x_rnd(c3x_mul(a, b)));
        mix_reg(OP_RND, c3x_rnd(c3x_add(a, b)));
        mix_reg(OP_ADD, c3x_add(a, b));
        mix_reg(OP_SUB, c3x_sub(a, b));
        mix_reg(OP_MUL, c3x_mul(a, b));
        if (c3x_store(b) >> 24 != 0x80u) {
            mix_reg(OP_DIV, c3x_div(a, b));
        }
        mix_reg(OP_NEG_ABS, c3x_neg(a));
        mix_reg(OP_NEG_ABS, c3x_abs(a));
        mix32(OP_CMP, (uint32_t)c3x_cmp(a, b));
        mix32(OP_FIX, (uint32_t)c3x_fix(a));
        mix_reg(OP_ADDI, c3x_addi(a, b));
        mix_reg(OP_LDI, c3x_ldi(a, (int32_t)next32()));
        {
            /* Any float and any double, bit pattern by bit pattern (finite: tiny, huge, denormal, zero of
               either sign), through the conversions and back. */
            uint32_t fbits = next32();
            uint64_t dbits = (uint64_t)next32() << 32 | next32();
            float f;
            double d;
            c3x_f32_t value;
            if ((fbits & 0x7f800000u) == 0x7f800000u) fbits &= ~0x40000000u;
            if ((dbits & 0x7ff0000000000000ull) == 0x7ff0000000000000ull) dbits &= ~0x4000000000000000ull;
            if (next32() % 8 == 0) fbits &= 0x807fffffu; /* denormals */
            if (next32() % 8 == 0) dbits &= 0x800fffffffffffffull;
            memcpy(&f, &fbits, sizeof f);
            memcpy(&d, &dbits, sizeof d);
            value.value = f;
            const c3x_reg_t r = c3x_ldf(value);
#ifndef C3X_USE_HOST_FLOAT
            /* The inlined LDF the game uses (c3x_float.h) must be the exported one, bit for bit. */
            if (c3x_ldf_inline(value).bits != r.bits && inline_mismatches++ < 4) {
                fprintf(stderr, "c3x_ldf_inline differs for float bits %08x\n", fbits);
            }
            {
                const c3x_f32_t stored_a = c3x_stf(a);
                if (c3x_ldf_inline(stored_a).bits != c3x_ldf(stored_a).bits && inline_mismatches++ < 4) {
                    fprintf(stderr, "c3x_ldf_inline differs for a stored register\n");
                }
            }
#endif
            mix_reg(OP_RAW_FLOAT, r);
            mix32(OP_RAW_FLOAT, (uint32_t)c3x_fix(r));
            {
                const float back = c3x_to_float(r);
                uint32_t bits;
                memcpy(&bits, &back, sizeof bits);
                mix32(OP_RAW_FLOAT, bits);
            }
            {
                const c3x_f32_t stored = c3x_stf(r);
                uint32_t bits;
                memcpy(&bits, &stored.value, sizeof bits);
                mix32(OP_RAW_FLOAT, bits);
            }
            const c3x_reg_t rd = c3x_from_double(d);
            mix_reg(OP_RAW_DOUBLE, rd);
            mix32(OP_RAW_DOUBLE, (uint32_t)c3x_fix(rd));
        }
        {
            const float f = c3x_to_float(a);
            uint32_t bits;
            memcpy(&bits, &f, sizeof bits);
            mix32(OP_FLOAT, bits);
        }
    }
    if (inline_mismatches) {
        fprintf(stderr, "c3x-probe: c3x_ldf_inline differs from c3x_ldf %ld times\n", inline_mismatches);
        return 1;
    }
    printf("c3x-probe iterations=%ld\n", iterations);
    for (int op = 0; op < OP_COUNT; ++op) {
        printf("%-14s %08x\n", hashes[op].name, hashes[op].hash);
    }
    return 0;
}
