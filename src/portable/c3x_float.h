#ifndef C3X_FLOAT_H
#define C3X_FLOAT_H

#include <stdint.h>

typedef struct {
    uint64_t bits;
} c3x_float;

typedef struct {
    float value;
} c3x_f32_t;

#ifdef C3X_USE_HOST_FLOAT

typedef struct {
    float value;
} c3x_reg_t;

#define C3X_F32_INIT(value) { (float)(value) }

#else

typedef c3x_float c3x_reg_t;

#define C3X_F32_INIT(value) { (float)(value) }

#endif

static inline c3x_reg_t c3x_reg_identity(c3x_reg_t value);
c3x_reg_t c3x_ldf(c3x_f32_t value);

#ifdef C3X_USE_HOST_FLOAT
#define c3x_ldf_inline c3x_ldf
#else
/* LDF, the game's most frequent operation (every float it loads: vertices, matrices, collision), inlined: a normal
   float's bits give the C3x value directly (as c3x_from_double does a double's). Zeros, denormals, infinities and
   NaNs call c3x_ldf. tools/c3x_probe.c checks both against the general conversion. */
static inline c3x_reg_t c3x_ldf_inline(c3x_f32_t value) {
    union { float f; uint32_t u; } pun;
    uint32_t biased, f;
    int exponent;
    pun.f = value.value;
    biased = (pun.u >> 23) & 0xffu;
    f = pun.u & 0x007fffffu;
    if (biased == 0 || biased == 0xffu) {
        return c3x_ldf(value);
    }
    exponent = (int)biased - 127;
    if ((pun.u & 0x80000000u) == 0) {
        return (c3x_reg_t){ (uint64_t)(uint8_t)(int8_t)exponent << 32 | (uint64_t)(f << 8) };
    }
    if (f == 0) {
        return (c3x_reg_t){ (uint64_t)(uint8_t)(int8_t)(exponent - 1) << 32 | 0x80000000u };
    }
    return (c3x_reg_t){ (uint64_t)(uint8_t)(int8_t)exponent << 32 |
                        (0x80000000u | ((0x80000000u - (f << 8)) & 0x7fffffffu)) };
}
#endif

#define C3X_REG(value) _Generic((value), \
    c3x_f32_t: c3x_ldf_inline, \
    c3x_reg_t: c3x_reg_identity \
)(value)

#define C3X_REG_FROM_DOUBLE(value) (c3x_from_double((double)(value)))
#define C3X_IMM_F32(value) (c3x_from_short_double((double)(value)))
#define C3X_FROM_INT(value) (c3x_from_double((double)(value)))
#define C3X_TO_FLOAT(value) (c3x_to_float(C3X_REG(value)))
#define C3X_ADD(a, b) (c3x_add(C3X_REG(a), C3X_REG(b)))
#define C3X_SUB(a, b) (c3x_sub(C3X_REG(a), C3X_REG(b)))
#define C3X_MUL(a, b) (c3x_mul(C3X_REG(a), C3X_REG(b)))
#define C3X_DIV(a, b) (c3x_div(C3X_REG(a), C3X_REG(b)))
#define C3X_ADD_IMM(value, immediate) C3X_ADD((value), C3X_IMM_F32(immediate))
#define C3X_SUB_IMM(value, immediate) C3X_SUB((value), C3X_IMM_F32(immediate))
#define C3X_RSUB_IMM(immediate, value) C3X_SUB(C3X_IMM_F32(immediate), (value))
#define C3X_MUL_IMM(value, immediate) C3X_MUL((value), C3X_IMM_F32(immediate))
#define C3X_DIV_IMM(value, immediate) C3X_DIV((value), C3X_IMM_F32(immediate))
#define C3X_NEG(a) (c3x_neg(C3X_REG(a)))
#define C3X_ABS(a) (c3x_abs(C3X_REG(a)))
#define C3X_EQ(a, b) (c3x_cmp(C3X_REG(a), C3X_REG(b)) == 0)
#define C3X_NE(a, b) (c3x_cmp(C3X_REG(a), C3X_REG(b)) != 0)
#define C3X_LT(a, b) (c3x_cmp(C3X_REG(a), C3X_REG(b)) < 0)
#define C3X_LE(a, b) (c3x_cmp(C3X_REG(a), C3X_REG(b)) <= 0)
#define C3X_GT(a, b) (c3x_cmp(C3X_REG(a), C3X_REG(b)) > 0)
#define C3X_GE(a, b) (c3x_cmp(C3X_REG(a), C3X_REG(b)) >= 0)
#define C3X_EQ_IMM(value, immediate) C3X_EQ((value), C3X_IMM_F32(immediate))
#define C3X_NE_IMM(value, immediate) C3X_NE((value), C3X_IMM_F32(immediate))
#define C3X_LT_IMM(value, immediate) C3X_LT((value), C3X_IMM_F32(immediate))
#define C3X_LE_IMM(value, immediate) C3X_LE((value), C3X_IMM_F32(immediate))
#define C3X_GT_IMM(value, immediate) C3X_GT((value), C3X_IMM_F32(immediate))
#define C3X_GE_IMM(value, immediate) C3X_GE((value), C3X_IMM_F32(immediate))
#define C3X_RND(a) (c3x_rnd(a))
#define C3X_FROM_RAW32(raw) (c3x_load(raw))
#define C3X_TO_RAW32(value) (c3x_store(value))
#define C3X_STF(value) (c3x_stf(value))
#define C3X_STF_IMM(immediate) C3X_STF(C3X_IMM_F32(immediate))
#define C3X_STF_INT(value) C3X_STF(C3X_FROM_INT(value))
#define C3X_LDF(value) (c3x_ldf_inline(value))
#define C3X_FIX(value) (c3x_fix(C3X_REG(value)))
#define C3X_ADDI(src, dst) ((dst) = c3x_addi(C3X_REG(dst), C3X_REG(src)))
#define C3X_LDI(src, dst) ((dst) = c3x_ldi(C3X_REG(dst), (int32_t)(src)))

c3x_reg_t c3x_load(uint32_t raw);
c3x_reg_t c3x_load_short(uint16_t raw);
c3x_reg_t c3x_from_short_double(double value);
uint32_t c3x_store(c3x_reg_t value);
c3x_f32_t c3x_stf(c3x_reg_t value);
c3x_reg_t c3x_from_double(double value);
float c3x_to_float(c3x_reg_t value);
c3x_reg_t c3x_rnd(c3x_reg_t value);
c3x_reg_t c3x_add(c3x_reg_t a, c3x_reg_t b);
c3x_reg_t c3x_sub(c3x_reg_t a, c3x_reg_t b);
c3x_reg_t c3x_mul(c3x_reg_t a, c3x_reg_t b);
c3x_reg_t c3x_div(c3x_reg_t a, c3x_reg_t b);
c3x_reg_t c3x_neg(c3x_reg_t value);
c3x_reg_t c3x_abs(c3x_reg_t value);
c3x_reg_t c3x_addi(c3x_reg_t dst, c3x_reg_t src);
c3x_reg_t c3x_ldi(c3x_reg_t dst, int32_t src);
int c3x_cmp(c3x_reg_t a, c3x_reg_t b);
int c3x_fix(c3x_reg_t value);

static inline c3x_reg_t c3x_reg_identity(c3x_reg_t value) {
    return value;
}

#endif /* C3X_FLOAT_H */
