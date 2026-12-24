/* ck521r1 -- arithmetic in F_p, portable C, generic in the limb width.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 Christian Kahlo / VX4.NET
 *
 * p is 521 bits, structure-free (no special-form prime), p = 3 mod 4.
 * Montgomery form. The limb width comes from ck521r1_params.h:
 *   64-bit limbs:  9 limbs, R = 2^576, the top limb of p leaves 55 spare bits
 *   32-bit limbs: 17 limbs, R = 2^544, the top limb of p leaves 23 spare bits
 * Either way the spare bits are what the no-carry variant of the
 * multiplication relies on.
 *
 * No assembly and no vector instructions. Products of two limbs are formed
 * in dlimb_t (__uint128_t or uint64_t); on x86-64 that lowers to MUL/MULX
 * and ADD/ADC, on ARMv7 the 32x32+32+32 inner step is exactly UMAAL.
 *
 * Constant time at the source level: every case distinction is a mask,
 * every loop has a fixed trip count, no array index depends on data.
 *
 * Three multiply routines are provided on purpose:
 *   fe_mul_cios  interleaved multiply-and-reduce, one pass    (fastest)
 *   fe_mul       separated: full product, then reduction
 *   fe_sqr       symmetric squaring, half the word products
 * On every platform measured so far fe_mul_cios(a, a) beats fe_sqr, and
 * fe_mul_cios beats fe_mul. Callers square through fe_mul_cios. The other
 * two stay as references and for platforms where the balance differs.
 */

#include <stdint.h>
#include <string.h>
#include "ck521r1_params.h"

#define L FE_LIMBS
#define LB LIMB_BITS

/* all ones when x != 0, else zero -- without a branch */
static inline limb_t mask_nonzero(limb_t x)
{
    return (limb_t)0 - (limb_t)((x | ((limb_t)0 - x)) >> (LB - 1));
}

/* ---------------------------------------------------------------- */
/* Addition and subtraction                                           */
/* ---------------------------------------------------------------- */

/* r = a - b; returns the borrow (1 when a < b). */
static limb_t fe_sub_raw(limb_t *r, const limb_t *a, const limb_t *b)
{
    limb_t borrow = 0;
    for (int i = 0; i < L; i++) {
        dlimb_t d = (dlimb_t)a[i] - b[i] - borrow;
        r[i] = (limb_t)d;
        borrow = (limb_t)(d >> (2 * LB - 1));
    }
    return borrow;
}

/* r += p where mask is all ones. */
static void fe_add_p_masked(limb_t *r, limb_t mask)
{
    limb_t carry = 0;
    for (int i = 0; i < L; i++) {
        dlimb_t s = (dlimb_t)r[i] + (FE_P[i] & mask) + carry;
        r[i] = (limb_t)s;
        carry = (limb_t)(s >> LB);
    }
}

/* r = x where keep is zero, t where keep is all ones. */
static inline void fe_select(limb_t *r, const limb_t *x, const limb_t *t, limb_t keep)
{
    for (int i = 0; i < L; i++) r[i] = (x[i] & ~keep) | (t[i] & keep);
}

void fe_add(limb_t *r, const limb_t *a, const limb_t *b)
{
    limb_t carry = 0;
    for (int i = 0; i < L; i++) {
        dlimb_t s = (dlimb_t)a[i] + b[i] + carry;
        r[i] = (limb_t)s;
        carry = (limb_t)(s >> LB);
    }
    /* No carry out of the top limb: 2p < R because of the spare bits. */
    limb_t t[L];
    limb_t borrow = fe_sub_raw(t, r, FE_P);
    fe_select(r, r, t, borrow - 1);          /* r >= p: take r - p */
}

void fe_sub(limb_t *r, const limb_t *a, const limb_t *b)
{
    limb_t borrow = fe_sub_raw(r, a, b);
    fe_add_p_masked(r, (limb_t)0 - borrow);  /* only when a < b */
}

/* ---------------------------------------------------------------- */
/* Three-limb accumulator for the column-wise product                 */
/* ---------------------------------------------------------------- */

typedef struct { limb_t w0, w1, w2; } acc_t;

static inline void acc_add2(acc_t *s, limb_t lo, limb_t hi)
{
    s->w0 += lo;
    limb_t c = (s->w0 < lo);
    limb_t h = hi + c;
    s->w2 += (h < hi);
    s->w1 += h;
    s->w2 += (s->w1 < h);
}

static inline void acc_mul(acc_t *s, limb_t x, limb_t y)
{
    dlimb_t pr = (dlimb_t)x * y;
    acc_add2(s, (limb_t)pr, (limb_t)(pr >> LB));
}

/* One product, counted twice, multiplied once. */
static inline void acc_mul2(acc_t *s, limb_t x, limb_t y)
{
    dlimb_t pr = (dlimb_t)x * y;
    limb_t lo = (limb_t)pr, hi = (limb_t)(pr >> LB);
    acc_add2(s, lo, hi);
    acc_add2(s, lo, hi);
}

static inline limb_t acc_shift(acc_t *s)
{
    limb_t out = s->w0;
    s->w0 = s->w1;
    s->w1 = s->w2;
    s->w2 = 0;
    return out;
}

static void mul_full(limb_t *t, const limb_t *a, const limb_t *b)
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

static void sqr_full(limb_t *t, const limb_t *a)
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

/* Montgomery reduction of a 2L-limb product (separated operand scanning).
 * The carry propagation runs over all upper limbs every time. */
static void redc(limb_t *r, limb_t *t)
{
    limb_t overflow = 0;
    for (int i = 0; i < L; i++) {
        limb_t m = t[i] * QINV_NEG;
        limb_t carry = 0;
        for (int j = 0; j < L; j++) {
            dlimb_t s = (dlimb_t)m * FE_P[j] + t[i + j] + carry;
            t[i + j] = (limb_t)s;
            carry = (limb_t)(s >> LB);
        }
        for (int j = i + L; j < 2 * L; j++) {
            dlimb_t s = (dlimb_t)t[j] + carry;
            t[j] = (limb_t)s;
            carry = (limb_t)(s >> LB);
        }
        overflow |= carry;
    }
    memcpy(r, t + L, L * sizeof(limb_t));
    limb_t tmp[L];
    limb_t borrow = fe_sub_raw(tmp, r, FE_P);
    fe_select(r, r, tmp, (borrow - 1) | mask_nonzero(overflow));
}

void fe_mul(limb_t *r, const limb_t *a, const limb_t *b)
{
    limb_t t[2 * L];
    mul_full(t, a, b);
    redc(r, t);
}

void fe_sqr(limb_t *r, const limb_t *a)
{
    limb_t t[2 * L];
    sqr_full(t, a);
    redc(r, t);
}

/* ---------------------------------------------------------------- */
/* CIOS: multiplication and reduction interleaved in a single pass.    */
/* The extra limb of the general algorithm is dropped thanks to the    */
/* spare bits in the top limb of p (the no-carry shortcut).            */
/* ---------------------------------------------------------------- */

void fe_mul_cios(limb_t *r, const limb_t *a, const limb_t *b)
{
    limb_t t[L + 1];
    memset(t, 0, sizeof(t));

    for (int i = 0; i < L; i++) {
        limb_t carry = 0;
        for (int j = 0; j < L; j++) {
            dlimb_t s = (dlimb_t)a[j] * b[i] + t[j] + carry;
            t[j] = (limb_t)s;
            carry = (limb_t)(s >> LB);
        }
        dlimb_t s = (dlimb_t)t[L] + carry;
        t[L] = (limb_t)s;
        limb_t hi = (limb_t)(s >> LB);      /* stays zero: no-carry */

        limb_t m = t[0] * QINV_NEG;
        {
            dlimb_t u = (dlimb_t)m * FE_P[0] + t[0];
            carry = (limb_t)(u >> LB);
        }
        for (int j = 1; j < L; j++) {
            dlimb_t u = (dlimb_t)m * FE_P[j] + t[j] + carry;
            t[j - 1] = (limb_t)u;
            carry = (limb_t)(u >> LB);
        }
        dlimb_t u = (dlimb_t)t[L] + carry;
        t[L - 1] = (limb_t)u;
        t[L] = hi + (limb_t)(u >> LB);
    }

    limb_t tmp[L];
    limb_t borrow = fe_sub_raw(tmp, t, FE_P);
    fe_select(r, t, tmp, (borrow - 1) | mask_nonzero(t[L]));
}

/* ---------------------------------------------------------------- */
/* Conversion, comparison, inversion                                  */
/* ---------------------------------------------------------------- */

void fe_to_mont(limb_t *r, const limb_t *a) { fe_mul_cios(r, a, FE_R2); }

void fe_from_mont(limb_t *r, const limb_t *a)
{
    limb_t t[2 * L];
    memcpy(t, a, L * sizeof(limb_t));
    memset(t + L, 0, L * sizeof(limb_t));
    redc(r, t);
}

int fe_eq(const limb_t *a, const limb_t *b)
{
    limb_t acc = 0;
    for (int i = 0; i < L; i++) acc |= a[i] ^ b[i];
    return acc == 0;
}

int fe_is_zero(const limb_t *a)
{
    limb_t acc = 0;
    for (int i = 0; i < L; i++) acc |= a[i];
    return acc == 0;
}

/* Inversion as a^(p-2), square-and-multiply over the public exponent p-2:
 * 520 squarings and about 250 multiplications, all through fe_mul_cios.
 * The branches below depend only on the public exponent. Since p = 3 mod 4 a
 * square root would be a^((p+1)/4), no Tonelli-Shanks. */
void fe_inv(limb_t *r, const limb_t *a)
{
    limb_t e[L], two[L];
    memset(two, 0, sizeof two); two[0] = 2;
    (void)fe_sub_raw(e, FE_P, two);

    limb_t acc[L];
    memcpy(acc, a, L * sizeof(limb_t));
    int started = 0;
    for (int bit = 520; bit >= 0; bit--) {
        if (started) fe_mul_cios(acc, acc, acc);
        if ((e[bit / LB] >> (bit % LB)) & 1) {
            if (!started) { memcpy(acc, a, L * sizeof(limb_t)); started = 1; }
            else fe_mul_cios(acc, acc, a);
        }
    }
    memcpy(r, acc, L * sizeof(limb_t));
}
