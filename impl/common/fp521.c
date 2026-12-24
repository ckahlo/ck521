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
/* Loops whose unrolling costs flash (3 kB for the safegcd on a Cortex-M4)
 * for no measurable gain are marked NO_UNROLL. */
#if defined(__clang__)
#  define NO_UNROLL _Pragma("clang loop unroll(disable)")
#elif defined(__GNUC__)
#  define NO_UNROLL _Pragma("GCC unroll 1")
#else
#  define NO_UNROLL
#endif
#define SG_LOOP NO_UNROLL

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

#ifndef CK521R1_MULX   /* with the assembly, fe_sqr is defined below */
void fe_sqr(limb_t *r, const limb_t *a)
{
    limb_t t[2 * L];
    sqr_full(t, a);
    redc(r, t);
}
#endif

/* ---------------------------------------------------------------- */
/* CIOS: multiplication and reduction interleaved in a single pass.    */
/* The extra limb of the general algorithm is dropped thanks to the    */
/* spare bits in the top limb of p (the no-carry shortcut).            */
/* ---------------------------------------------------------------- */

#ifdef CK521R1_MULX
/* x86-64 with BMI2/ADX: the generated assembly in ../x86_64/fp521_mulx.S
 * (MULX, ADCX/ADOX, fully unrolled, final subtraction included). */
void ck521_fe_mul_mulx(limb_t *r, const limb_t *a, const limb_t *b);
void ck521_fe_sqr_mulx(limb_t *r, const limb_t *a);
void fe_mul_cios(limb_t *r, const limb_t *a, const limb_t *b)
{
    ck521_fe_mul_mulx(r, a, b);
}
void fe_sqr(limb_t *r, const limb_t *a)
{
    ck521_fe_sqr_mulx(r, a);
}
#else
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
#endif /* CK521R1_MULX */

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

/* ---------------------------------------------------------------- */
/* Lazy additions for the point formulas. A value is "lazy" when it is  */
/* only known to be below 128 p (< 2^528); the spare bits of the limb    */
/* representation hold that, and the Montgomery multiplication accepts  */
/* lazy inputs (a b < 2^1056 << p R) and returns a canonical result     */
/* below p. So between multiplications nothing is reduced: fe_add_lazy  */
/* is one pass, fe_sub_lazy4/32 are a + 4p - b and a + 32p - b in one  */
/* pass, and the formulas keep every lazy value below 128 p (bounds in  */
/* comments of ec521.c). fe_reduce brings a lazy value back below p.    */
/* ---------------------------------------------------------------- */

void fe_add_lazy(limb_t *r, const limb_t *a, const limb_t *b)
{
    limb_t carry = 0;
    for (int i = 0; i < L; i++) {
        dlimb_t s = (dlimb_t)a[i] + b[i] + carry;
        r[i] = (limb_t)s;
        carry = (limb_t)(s >> LB);
    }
}

/* r = a + c p - b in one pass, for b < c p; c = 4 or 32 */
static inline void sub_lazy(limb_t *r, const limb_t *a, const limb_t *b, const limb_t *cp)
{
    limb_t carry = 0, borrow = 0;
    for (int i = 0; i < L; i++) {
        dlimb_t s = (dlimb_t)a[i] + cp[i] + carry;
        carry = (limb_t)(s >> LB);
        dlimb_t d = (dlimb_t)(limb_t)s - b[i] - borrow;
        r[i] = (limb_t)d;
        borrow = (limb_t)(d >> (2 * LB - 1));
    }
}
void fe_sub_lazy4 (limb_t *r, const limb_t *a, const limb_t *b) { sub_lazy(r, a, b, FE_4P); }
void fe_sub_lazy32(limb_t *r, const limb_t *a, const limb_t *b) { sub_lazy(r, a, b, FE_32P); }

/* one round of r = a - (a >> 521) p; with p > 0.975 * 2^521 this takes
 * a < 128 p to below 4.2 * 2^521, and a second round to below 1.1 * 2^521 */
static __attribute__((noinline)) void reduce_round(limb_t *r, const limb_t *a)
{
    limb_t q = a[L - 1] >> (521 - (L - 1) * LB);
    limb_t borrow = 0, carry = 0;
    NO_UNROLL
    for (int i = 0; i < L; i++) {
        dlimb_t m = (dlimb_t)q * FE_P[i] + carry;
        carry = (limb_t)(m >> LB);
        dlimb_t d = (dlimb_t)a[i] - (limb_t)m - borrow;
        r[i] = (limb_t)d;
        borrow = (limb_t)(d >> (2 * LB - 1));
    }
}

/* a lazy value (below 128 p) -> canonical [0, p) */
void fe_reduce(limb_t *r, const limb_t *a)
{
    reduce_round(r, a);
    reduce_round(r, r);
    limb_t t[L];
    limb_t borrow = fe_sub_raw(t, r, FE_P);
    fe_select(r, r, t, borrow - 1);
}

/* Equality and zero tests accept lazy inputs. */
int fe_eq(const limb_t *a, const limb_t *b)
{
    limb_t ra[L], rb[L], d = 0;
    fe_reduce(ra, a); fe_reduce(rb, b);
    for (int i = 0; i < L; i++) d |= ra[i] ^ rb[i];
    return d == 0;
}

int fe_is_zero(const limb_t *a)
{
    limb_t ra[L], d = 0;
    fe_reduce(ra, a);
    for (int i = 0; i < L; i++) d |= ra[i];
    return d == 0;
}

/* Inversion as a^(p-2): square-and-multiply over the public exponent, 520
 * squarings and about 250 multiplications through fe_mul_cios. Kept as the
 * reference for fe_inv below and for the self-test. Since p = 3 mod 4 a
 * square root would be a^((p+1)/4), no Tonelli-Shanks. */
void fe_inv_fermat(limb_t *r, const limb_t *a)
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

/* ---------------------------------------------------------------- */
/* Inversion by Bernstein-Yang's safegcd, constant time, after the    */
/* modinv of libsecp256k1 (half-delta variant). Values f, g, d, e live  */
/* in signed limbs of SG_BITS = LIMB_BITS - 2 bits; each batch runs     */
/* SG_BATCH divsteps on the low limb, collects them in a 2x2 matrix     */
/* scaled by 2^SG_BITS, and applies the matrix to the full numbers.     */
/* SG_ROUNDS batches exceed the proven bound of 1202 divsteps for a     */
/* 521-bit modulus (Bernstein-Yang, Theorem 11.2); the Python model in  */
/* the repository history needed at most 19 batches of 59.             */
/* ---------------------------------------------------------------- */

#if LIMB_BITS == 64
typedef int64_t slimb_t; typedef __int128 sdlimb_t;
#  define SG_BATCH 59
#  define SG_ROUNDS 21            /* 21 * 59 = 1239 >= 1202 */
#else
typedef int32_t slimb_t; typedef int64_t sdlimb_t;
#  define SG_BATCH 30
#  define SG_ROUNDS 41            /* 41 * 30 = 1230 >= 1202 */
#endif
#define SB SG_BITS
#define SLN SG_LIMBS
#define SMASK ((limb_t)(((limb_t)1 << SB) - 1))

/* unsigned L limbs of LB bits -> SLN signed limbs of SB bits (non-negative input) */
static void sg_from_fe(slimb_t *s, const limb_t *a)
{
    SG_LOOP
    for (int i = 0; i < SLN; i++) {
        int bit = i * SB, w = bit / LB, o = bit % LB;
        limb_t v = a[w] >> o;
        if (o && w + 1 < L) v |= a[w + 1] << (LB - o);
        s[i] = (slimb_t)(v & SMASK);
    }
}

/* SLN signed limbs, normalised to [0, p) with non-negative limbs -> L limbs */
static void sg_to_fe(limb_t *a, const slimb_t *s)
{
    memset(a, 0, L * sizeof(limb_t));
    SG_LOOP
    for (int i = 0; i < SLN; i++) {
        int bit = i * SB, w = bit / LB, o = bit % LB;
        limb_t v = (limb_t)s[i];
        if (w < L) a[w] |= v << o;
        if (o && w + 1 < L) a[w + 1] |= v >> (LB - o);
    }
}

/* SG_BATCH divsteps on the low limb; returns zeta and the matrix */
static slimb_t sg_divsteps(slimb_t zeta, limb_t f0, limb_t g0, slimb_t t[4])
{
    limb_t u = (limb_t)1 << (SB - SG_BATCH), v = 0, q = 0, r = u;
    limb_t f = f0, g = g0, c1, c2, x, y, z;
    for (int i = 0; i < SG_BATCH; i++) {
        c1 = (limb_t)(zeta >> (LB - 1));          /* all ones when zeta < 0 */
        c2 = (limb_t)0 - (g & 1);                 /* all ones when g odd */
        x = (f ^ c1) - c1; y = (u ^ c1) - c1; z = (v ^ c1) - c1;
        g += x & c2; q += y & c2; r += z & c2;
        c1 &= c2;
        zeta = (slimb_t)(((limb_t)zeta ^ c1)) - 1;
        f += g & c1; u += q & c1; v += r & c1;
        g >>= 1; u <<= 1; v <<= 1;
    }
    t[0] = (slimb_t)u; t[1] = (slimb_t)v; t[2] = (slimb_t)q; t[3] = (slimb_t)r;
    return zeta;
}

/* [f, g] = t * [f, g] / 2^SB */
static void sg_update_fg(slimb_t *f, slimb_t *g, const slimb_t t[4])
{
    const slimb_t u = t[0], v = t[1], q = t[2], r = t[3];
    sdlimb_t cf = (sdlimb_t)u * f[0] + (sdlimb_t)v * g[0];
    sdlimb_t cg = (sdlimb_t)q * f[0] + (sdlimb_t)r * g[0];
    cf >>= SB; cg >>= SB;                         /* low SB bits are zero by construction */
    SG_LOOP
    for (int i = 1; i < SLN; i++) {
        cf += (sdlimb_t)u * f[i] + (sdlimb_t)v * g[i];
        cg += (sdlimb_t)q * f[i] + (sdlimb_t)r * g[i];
        f[i - 1] = (slimb_t)((limb_t)cf & SMASK); cf >>= SB;
        g[i - 1] = (slimb_t)((limb_t)cg & SMASK); cg >>= SB;
    }
    f[SLN - 1] = (slimb_t)cf;
    g[SLN - 1] = (slimb_t)cg;
}

/* [d, e] = t * [d, e] / 2^SB  (mod p), d, e kept in (-2p, p) */
static void sg_update_de(slimb_t *d, slimb_t *e, const slimb_t t[4], const limb_t *mod, limb_t minv)
{
    const slimb_t u = t[0], v = t[1], q = t[2], r = t[3];
    const slimb_t sd = d[SLN - 1] >> (LB - 1), se = e[SLN - 1] >> (LB - 1);
    slimb_t md = (u & sd) + (v & se);
    slimb_t me = (q & sd) + (r & se);
    sdlimb_t cd = (sdlimb_t)u * d[0] + (sdlimb_t)v * e[0];
    sdlimb_t ce = (sdlimb_t)q * d[0] + (sdlimb_t)r * e[0];
    md -= (slimb_t)((minv * (limb_t)cd + (limb_t)md) & SMASK);
    me -= (slimb_t)((minv * (limb_t)ce + (limb_t)me) & SMASK);
    cd += (sdlimb_t)(slimb_t)mod[0] * md;
    ce += (sdlimb_t)(slimb_t)mod[0] * me;
    cd >>= SB; ce >>= SB;
    SG_LOOP
    for (int i = 1; i < SLN; i++) {
        cd += (sdlimb_t)u * d[i] + (sdlimb_t)v * e[i] + (sdlimb_t)(slimb_t)mod[i] * md;
        ce += (sdlimb_t)q * d[i] + (sdlimb_t)r * e[i] + (sdlimb_t)(slimb_t)mod[i] * me;
        d[i - 1] = (slimb_t)((limb_t)cd & SMASK); cd >>= SB;
        e[i - 1] = (slimb_t)((limb_t)ce & SMASK); ce >>= SB;
    }
    d[SLN - 1] = (slimb_t)cd;
    e[SLN - 1] = (slimb_t)ce;
}

/* d in (-2p, p) -> [0, p), negated first where sign < 0; limbs non-negative */
static void sg_normalize(slimb_t *d, slimb_t sign, const limb_t *mod)
{
    slimb_t cond_add = d[SLN - 1] >> (LB - 1);
    SG_LOOP
    for (int i = 0; i < SLN; i++) d[i] += (slimb_t)mod[i] & cond_add;
    slimb_t cond_neg = sign >> (LB - 1);
    SG_LOOP
    for (int i = 0; i < SLN; i++) d[i] = (d[i] ^ cond_neg) - cond_neg;
    SG_LOOP
    for (int i = 0; i < SLN - 1; i++) { d[i + 1] += d[i] >> SB; d[i] &= (slimb_t)SMASK; }
    cond_add = d[SLN - 1] >> (LB - 1);
    SG_LOOP
    for (int i = 0; i < SLN; i++) d[i] += (slimb_t)mod[i] & cond_add;
    SG_LOOP
    for (int i = 0; i < SLN - 1; i++) { d[i + 1] += d[i] >> SB; d[i] &= (slimb_t)SMASK; }
}

/* out = x^-1 mod m for the plain integer x in [0, m), m odd (x = 0 gives 0);
 * m in SG_LIMBS signed-size limbs, minv = m^-1 mod 2^SG_BITS. Shared by the
 * field (m = p) and the scalar arithmetic (m = n). */
void sg_inverse(limb_t *out, const limb_t *x, const limb_t *m, limb_t minv)
{
    slimb_t f[SLN], g[SLN], d[SLN], e[SLN], t[4], zeta = -1;
    SG_LOOP
    for (int i = 0; i < SLN; i++) { f[i] = (slimb_t)m[i]; d[i] = 0; e[i] = 0; }
    e[0] = 1;
    sg_from_fe(g, x);
    SG_LOOP
    for (int round = 0; round < SG_ROUNDS; round++) {
        zeta = sg_divsteps(zeta, (limb_t)f[0], (limb_t)g[0], t);
        sg_update_de(d, e, t, m, minv);
        sg_update_fg(f, g, t);
    }
    sg_normalize(d, f[SLN - 1], m);              /* f = +-1 now; d = +-x^-1 */
    sg_to_fe(out, d);
}

/* r = a^-1 in Montgomery form, for a in Montgomery form (a = 0 gives 0). */
void fe_inv(limb_t *r, const limb_t *a)
{
    limb_t plain[L], inv[L];
    fe_from_mont(plain, a);                       /* the integer x = a R^-1 */
    sg_inverse(inv, plain, SG_P, SG_PINV);        /* x^-1 = a^-1 R */
    fe_mul_cios(r, inv, FE_R2);                   /* (a^-1 R)(R^2)/R = a^-1 R^2 */
    fe_mul_cios(r, r, FE_ONE);                    /* ... /R = a^-1 R */
}
