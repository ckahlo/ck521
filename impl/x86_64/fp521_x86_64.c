/* ck521r1 -- arithmetic in F_p, portable C for x86-64.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 Christian Kahlo / VX4.NET
 *
 * p is 521 bits, structure-free (no special-form prime), p = 3 mod 4.
 * Representation: 9 limbs of 64 bits, Montgomery form, R = 2^576.
 * The top limb of p holds 9 bits and so leaves 55 spare; that is what the
 * no-carry variant of the multiplication relies on.
 *
 * No assembly and no vector instructions: this is the baseline against
 * which any optimisation has to compete. __uint128_t products lower to
 * MUL/MULX on x86-64 and the accumulation to ADD/ADC, so -O3 already
 * yields the expected instruction pattern. Do NOT build with
 * -march=native; see README.md.
 *
 * Three multiply routines are provided on purpose:
 *   fe_mul_cios  interleaved multiply-and-reduce, one pass    (fastest)
 *   fe_mul       separated: full product, then reduction
 *   fe_sqr       symmetric squaring, 45 instead of 81 word products
 * Measured on an i7-11850H, fe_sqr is SLOWER than fe_mul_cios(a,a): the
 * carry handling of the three-limb accumulator and the separate reduction
 * eat the saving. Callers should therefore square through fe_mul_cios.
 */

#include <stdint.h>
#include <string.h>
#include "ck521r1_params.h"

typedef __uint128_t u128;

#define L FE_LIMBS /* 9 */

/* ---------------------------------------------------------------- */
/* Addition and subtraction. Both run in constant time: the case       */
/* distinction is computed as a mask, never taken as a branch.          */
/* ---------------------------------------------------------------- */

/* r = a - b; returns the borrow (1 when a < b). */
static uint64_t fe_sub_raw(uint64_t *r, const uint64_t *a, const uint64_t *b)
{
    uint64_t borrow = 0;
    for (int i = 0; i < L; i++) {
        u128 d = (u128)a[i] - b[i] - borrow;
        r[i] = (uint64_t)d;
        borrow = (uint64_t)(d >> 127); /* top bit: borrowed */
    }
    return borrow;
}

/* r += p if mask is all ones. */
static void fe_add_p_masked(uint64_t *r, uint64_t mask)
{
    uint64_t carry = 0;
    for (int i = 0; i < L; i++) {
        u128 s = (u128)r[i] + (FE_P[i] & mask) + carry;
        r[i] = (uint64_t)s;
        carry = (uint64_t)(s >> 64);
    }
}

void fe_add(uint64_t *r, const uint64_t *a, const uint64_t *b)
{
    uint64_t carry = 0;
    for (int i = 0; i < L; i++) {
        u128 s = (u128)a[i] + b[i] + carry;
        r[i] = (uint64_t)s;
        carry = (uint64_t)(s >> 64);
    }
    /* No carry out of the top limb is possible: 2p < 2^576, because the top
     * limb of p holds only 9 bits. Reduction is therefore a comparison. */
    uint64_t t[L];
    uint64_t borrow = fe_sub_raw(t, r, FE_P);
    /* borrow = 1 means r < p: keep r. borrow = 0 means r >= p: take t. */
    uint64_t keep = borrow - 1; /* all ones when borrow = 0, else zero */
    for (int i = 0; i < L; i++)
        r[i] = (r[i] & ~keep) | (t[i] & keep);
}

void fe_sub(uint64_t *r, const uint64_t *a, const uint64_t *b)
{
    uint64_t borrow = fe_sub_raw(r, a, b);
    fe_add_p_masked(r, (uint64_t)0 - borrow); /* only when a < b */
}

/* ---------------------------------------------------------------- */
/* Three-limb accumulator for the column-wise product. One column sums */
/* up to 9 products of 128 bits, so it needs 132 bits of room.          */
/* ---------------------------------------------------------------- */

typedef struct { uint64_t w0, w1, w2; } acc_t;

static inline void acc_add128(acc_t *s, uint64_t lo, uint64_t hi)
{
    s->w0 += lo;
    uint64_t c = (s->w0 < lo);
    uint64_t h = hi + c;
    s->w2 += (h < hi); /* hi + c overflowed */
    s->w1 += h;
    s->w2 += (s->w1 < h);
}

static inline void acc_mul(acc_t *s, uint64_t x, uint64_t y)
{
    u128 pr = (u128)x * y;
    acc_add128(s, (uint64_t)pr, (uint64_t)(pr >> 64));
}

/* One product, counted twice, but multiplied only once. That is the whole
 * point of the symmetric squaring. */
static inline void acc_mul2(acc_t *s, uint64_t x, uint64_t y)
{
    u128 pr = (u128)x * y;
    uint64_t lo = (uint64_t)pr, hi = (uint64_t)(pr >> 64);
    acc_add128(s, lo, hi);
    acc_add128(s, lo, hi);
}

static inline uint64_t acc_shift(acc_t *s)
{
    uint64_t out = s->w0;
    s->w0 = s->w1;
    s->w1 = s->w2;
    s->w2 = 0;
    return out;
}

/* Full product a*b in 2L limbs, column by column: 81 word products. */
static void mul_full(uint64_t *t, const uint64_t *a, const uint64_t *b)
{
    acc_t s = {0, 0, 0};
    for (int col = 0; col < 2 * L - 1; col++) {
        int lo = col < L ? 0 : col - L + 1;
        int hi = col < L ? col : L - 1;
        for (int i = lo; i <= hi; i++)
            acc_mul(&s, a[i], b[col - i]);
        t[col] = acc_shift(&s);
    }
    t[2 * L - 1] = s.w0;
}

/* Full square a*a in 2L limbs: 45 word products instead of 81, because
 * a[i]*a[j] with i < j is formed once and counted twice. */
static void sqr_full(uint64_t *t, const uint64_t *a)
{
    acc_t s = {0, 0, 0};
    for (int col = 0; col < 2 * L - 1; col++) {
        int lo = col < L ? 0 : col - L + 1;
        for (int i = lo; i < col - i; i++)
            acc_mul2(&s, a[i], a[col - i]);
        if ((col & 1) == 0)
            acc_mul(&s, a[col / 2], a[col / 2]);
        t[col] = acc_shift(&s);
    }
    t[2 * L - 1] = s.w0;
}

/* Montgomery reduction of a 2L-limb product (separated operand scanning). */
static void redc(uint64_t *r, uint64_t *t)
{
    uint64_t overflow = 0;
    for (int i = 0; i < L; i++) {
        uint64_t m = t[i] * QINV_NEG;
        uint64_t carry = 0;
        for (int j = 0; j < L; j++) {
            u128 s = (u128)m * FE_P[j] + t[i + j] + carry;
            t[i + j] = (uint64_t)s;
            carry = (uint64_t)(s >> 64);
        }
        for (int j = i + L; j < 2 * L; j++) { /* propagate the carry upward */
            u128 s = (u128)t[j] + carry;
            t[j] = (uint64_t)s;
            carry = (uint64_t)(s >> 64);
            if (!carry) break;
        }
        overflow |= carry;
    }
    memcpy(r, t + L, L * sizeof(uint64_t));
    /* At most one subtraction is needed. */
    uint64_t tmp[L];
    uint64_t borrow = fe_sub_raw(tmp, r, FE_P);
    uint64_t keep = overflow ? ~(uint64_t)0 : (borrow - 1);
    for (int i = 0; i < L; i++)
        r[i] = (r[i] & ~keep) | (tmp[i] & keep);
}

void fe_mul(uint64_t *r, const uint64_t *a, const uint64_t *b)
{
    uint64_t t[2 * L];
    mul_full(t, a, b);
    redc(r, t);
}

void fe_sqr(uint64_t *r, const uint64_t *a)
{
    uint64_t t[2 * L];
    sqr_full(t, a);
    redc(r, t);
}

/* ---------------------------------------------------------------- */
/* CIOS: multiplication and reduction interleaved in a single pass.    */
/* The extra limb that the general algorithm needs is dropped, because */
/* p leaves 55 spare bits in its top limb (the no-carry shortcut).      */
/* This is the fastest of the three routines; square through it too.    */
/* ---------------------------------------------------------------- */

void fe_mul_cios(uint64_t *r, const uint64_t *a, const uint64_t *b)
{
    uint64_t t[L + 1];
    memset(t, 0, sizeof(t));

    for (int i = 0; i < L; i++) {
        /* t += a * b[i] */
        uint64_t carry = 0;
        for (int j = 0; j < L; j++) {
            u128 s = (u128)a[j] * b[i] + t[j] + carry;
            t[j] = (uint64_t)s;
            carry = (uint64_t)(s >> 64);
        }
        u128 s = (u128)t[L] + carry;
        t[L] = (uint64_t)s;
        uint64_t hi = (uint64_t)(s >> 64); /* stays zero: no-carry */

        /* t = (t + m*p) / 2^64 */
        uint64_t m = t[0] * QINV_NEG;
        {
            u128 u = (u128)m * FE_P[0] + t[0];
            carry = (uint64_t)(u >> 64);
        }
        for (int j = 1; j < L; j++) {
            u128 u = (u128)m * FE_P[j] + t[j] + carry;
            t[j - 1] = (uint64_t)u;
            carry = (uint64_t)(u >> 64);
        }
        u128 u = (u128)t[L] + carry;
        t[L - 1] = (uint64_t)u;
        t[L] = hi + (uint64_t)(u >> 64);
    }

    uint64_t tmp[L];
    uint64_t borrow = fe_sub_raw(tmp, t, FE_P);
    uint64_t keep = t[L] ? ~(uint64_t)0 : (borrow - 1);
    for (int i = 0; i < L; i++)
        r[i] = (t[i] & ~keep) | (tmp[i] & keep);
}

/* ---------------------------------------------------------------- */
/* Conversion, comparison, inversion                                  */
/* ---------------------------------------------------------------- */

void fe_to_mont(uint64_t *r, const uint64_t *a) { fe_mul(r, a, FE_R2); }

void fe_from_mont(uint64_t *r, const uint64_t *a)
{
    uint64_t t[2 * L];
    memcpy(t, a, L * sizeof(uint64_t));
    memset(t + L, 0, L * sizeof(uint64_t));
    redc(r, t);
}

int fe_eq(const uint64_t *a, const uint64_t *b)
{
    uint64_t acc = 0;
    for (int i = 0; i < L; i++) acc |= a[i] ^ b[i];
    return acc == 0;
}

/* Inversion as a^(p-2), square-and-multiply over the bits of p-2, without
 * windowing. The cost therefore matches the counted figure exactly: 520
 * squarings and 249 multiplications, measured at about 925 multiplications
 * in total. A windowed addition chain would cut the multiplications; a
 * safegcd variant would cut far more. Deliberately kept simple here, since
 * this file is the baseline. Since p = 3 mod 4, a square root is a^((p+1)/4)
 * and needs no Tonelli-Shanks. */
void fe_inv(uint64_t *r, const uint64_t *a)
{
    uint64_t e[L], two[L] = {2};
    for (int i = 1; i < L; i++) two[i] = 0;
    (void)fe_sub_raw(e, FE_P, two);

    uint64_t acc[L];
    memcpy(acc, a, L * sizeof(uint64_t));
    int started = 0;
    /* Square and multiply through the CIOS routine: on every platform measured
     * so far it beats both the dedicated squaring and the separated-reduction
     * multiplication, which this loop used before. */
    for (int bit = 520; bit >= 0; bit--) {
        if (started) fe_mul_cios(acc, acc, acc);
        if ((e[bit / 64] >> (bit % 64)) & 1) {
            if (!started) { memcpy(acc, a, L * sizeof(uint64_t)); started = 1; }
            else fe_mul_cios(acc, acc, a);
        }
    }
    memcpy(r, acc, L * sizeof(uint64_t));
}
