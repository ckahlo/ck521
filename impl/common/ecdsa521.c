/* ck521r1 -- scalar arithmetic modulo n, ECDSA and ECDH.
 * Portable C, generic in the limb width.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 Christian Kahlo / VX4.NET
 *
 * Builds on fp521.c (field mod p) and ec521.c (curve).
 *
 * The hash function deliberately does NOT live here: ecdsa_sign takes e,
 * not the message. The specification fixes SHA-512; computing the hash is
 * the caller's job, which keeps this file free of hash code.
 *
 * Scalars cross the interface in ordinary (non-Montgomery) form, as
 * FE_LIMBS limbs, least significant first.
 *
 * n > p for ck521r1, so an x-coordinate is always smaller than n and the
 * reduction of r modulo n is a no-op. Checked when the constants are
 * generated, not assumed here.
 */

#include <stdint.h>
#include <string.h>
#include "ck521r1_params.h"
#include "ck521r1_scalar.h"

#define L_ FE_LIMBS
#define LB LIMB_BITS
#define BYTES (L_ * sizeof(limb_t))

void fe_add(limb_t *, const limb_t *, const limb_t *);
void fe_sub(limb_t *, const limb_t *, const limb_t *);
void fe_mul_cios(limb_t *, const limb_t *, const limb_t *);
void fe_inv(limb_t *, const limb_t *);
void fe_to_mont(limb_t *, const limb_t *);
void fe_from_mont(limb_t *, const limb_t *);
int  fe_eq(const limb_t *, const limb_t *);
int  fe_is_zero(const limb_t *);
void pt_mul(limb_t *, limb_t *, const limb_t *, const limb_t *, const limb_t *);
int  pt_validate(const limb_t *, const limb_t *);
#ifdef CK521R1_COMB
void pt_mul_fixed(limb_t *, limb_t *, const limb_t *);
#define MUL_G(rx, ry, k) pt_mul_fixed((rx), (ry), (k))
#else
#define MUL_G(rx, ry, k) pt_mul((rx), (ry), (k), FE_GX, FE_GY)
#endif

static inline limb_t mask_nonzero(limb_t x)
{ return (limb_t)0 - (limb_t)((x | ((limb_t)0 - x)) >> (LB - 1)); }

/* ---------------------------------------------------------------- */
/* Arithmetic modulo n: the same CIOS with the no-carry shortcut, since  */
/* n leaves as many spare bits in its top limb as p does.               */
/* ---------------------------------------------------------------- */

static limb_t sc_sub_raw(limb_t *r, const limb_t *a, const limb_t *b)
{
    limb_t borrow = 0;
    for (int i = 0; i < L_; i++) {
        dlimb_t d = (dlimb_t)a[i] - b[i] - borrow;
        r[i] = (limb_t)d;
        borrow = (limb_t)(d >> (2 * LB - 1));
    }
    return borrow;
}

static inline void sc_select(limb_t *r, const limb_t *x, const limb_t *t, limb_t keep)
{ for (int i = 0; i < L_; i++) r[i] = (x[i] & ~keep) | (t[i] & keep); }

void sc_add(limb_t *r, const limb_t *a, const limb_t *b)
{
    limb_t carry = 0;
    for (int i = 0; i < L_; i++) {
        dlimb_t s = (dlimb_t)a[i] + b[i] + carry;
        r[i] = (limb_t)s;
        carry = (limb_t)(s >> LB);
    }
    limb_t t[L_];
    limb_t borrow = sc_sub_raw(t, r, SC_N);
    sc_select(r, r, t, borrow - 1);
}

void sc_mul(limb_t *r, const limb_t *a, const limb_t *b)
{
    limb_t t[L_ + 1];
    memset(t, 0, sizeof t);
    for (int i = 0; i < L_; i++) {
        limb_t carry = 0;
        for (int j = 0; j < L_; j++) {
            dlimb_t s = (dlimb_t)a[j] * b[i] + t[j] + carry;
            t[j] = (limb_t)s;
            carry = (limb_t)(s >> LB);
        }
        dlimb_t s = (dlimb_t)t[L_] + carry;
        t[L_] = (limb_t)s;
        limb_t hi = (limb_t)(s >> LB);

        limb_t m = t[0] * SC_NINV;
        { dlimb_t u = (dlimb_t)m * SC_N[0] + t[0]; carry = (limb_t)(u >> LB); }
        for (int j = 1; j < L_; j++) {
            dlimb_t u = (dlimb_t)m * SC_N[j] + t[j] + carry;
            t[j - 1] = (limb_t)u;
            carry = (limb_t)(u >> LB);
        }
        dlimb_t u = (dlimb_t)t[L_] + carry;
        t[L_ - 1] = (limb_t)u;
        t[L_] = hi + (limb_t)(u >> LB);
    }
    limb_t tmp[L_];
    limb_t borrow = sc_sub_raw(tmp, t, SC_N);
    sc_select(r, t, tmp, (borrow - 1) | mask_nonzero(t[L_]));
}

void sc_to_mont(limb_t *r, const limb_t *a)   { sc_mul(r, a, SC_R2); }
void sc_from_mont(limb_t *r, const limb_t *a)
{
    limb_t one[L_];
    memset(one, 0, sizeof one); one[0] = 1;
    sc_mul(r, a, one);
}

/* Inverse modulo n by the same safegcd as the field (fp521.c), for a in
 * Montgomery form mod n. The old a^(n-2) chain stays for the self-test. */
void sg_inverse(limb_t *, const limb_t *, const limb_t *, limb_t);
void sc_inv_fermat(limb_t *r, const limb_t *a)
{
    limb_t e[L_], two[L_];
    memset(two, 0, sizeof two); two[0] = 2;
    (void)sc_sub_raw(e, SC_N, two);

    limb_t acc[L_];
    memcpy(acc, a, BYTES);
    int started = 0;
    for (int bit = 520; bit >= 0; bit--) {
        if (started) sc_mul(acc, acc, acc);
        if ((e[bit / LB] >> (bit % LB)) & 1) {
            if (!started) { memcpy(acc, a, BYTES); started = 1; }
            else sc_mul(acc, acc, a);
        }
    }
    memcpy(r, acc, BYTES);
}

void sc_inv(limb_t *r, const limb_t *a)
{
    limb_t plain[L_], inv[L_];
    sc_from_mont(plain, a);
    sg_inverse(inv, plain, SG_N, SG_NINV);        /* x^-1 = a^-1 R */
    sc_mul(r, inv, SC_R2);
    sc_mul(r, r, SC_ONE);
}

static int sc_is_zero(const limb_t *a) { limb_t d = 0; for (int i = 0; i < L_; i++) d |= a[i]; return d == 0; }

/* ---------------------------------------------------------------- */
/* Affine addition for PUBLIC inputs (signature verification). All     */
/* cases handled: distinct x, doubling (P = Q), and P = -Q, where the   */
/* sum is the point at infinity and the function returns 0.            */
/* ---------------------------------------------------------------- */
static int aff_add(limb_t *x3, limb_t *y3,
                   const limb_t *x1, const limb_t *y1,
                   const limb_t *x2, const limb_t *y2)
{
    limb_t num[L_], den[L_], lam[L_], t[L_];
    fe_sub(den, x2, x1);
    if (fe_is_zero(den)) {
        /* same x: either P = Q (double) or P = -Q (infinity) */
        if (!fe_eq(y1, y2)) return 0;
        fe_add(den, y1, y1);                        /* 2 y1 */
        if (fe_is_zero(den)) return 0;              /* order-2 point, cannot occur with n prime */
        fe_mul_cios(t, x1, x1); fe_add(num, t, t); fe_add(num, num, t);
        fe_add(num, num, FE_A);                     /* 3 x1^2 + a */
    } else {
        fe_sub(num, y2, y1);
    }
    fe_inv(t, den);
    fe_mul_cios(lam, num, t);
    fe_mul_cios(t, lam, lam);
    fe_sub(t, t, x1); fe_sub(t, t, x2);             /* x3 */
    fe_sub(num, x1, t);
    fe_mul_cios(den, lam, num);
    fe_sub(y3, den, y1);
    memcpy(x3, t, BYTES);
    return 1;
}

/* ---------------------------------------------------------------- */
/* ECDSA. All scalars in ordinary form.                                */
/* ---------------------------------------------------------------- */

/* r = x([k]G) mod n ; s = k^-1 (e + r d) mod n.
 * Returns 0 if r or s would be zero, in which case a fresh k is needed. */
int ecdsa_sign(limb_t *rr, limb_t *ss,
               const limb_t *e, const limb_t *d, const limb_t *k)
{
    limb_t rx[L_], ry[L_];
    MUL_G(rx, ry, k);
    fe_from_mont(rr, rx);                 /* n > p, so mod n is a no-op */
    if (sc_is_zero(rr)) return 0;

    limb_t km[L_], em[L_], dm[L_], rm[L_], t[L_];
    sc_to_mont(km, k); sc_to_mont(em, e); sc_to_mont(dm, d); sc_to_mont(rm, rr);
    sc_mul(t, rm, dm);
    sc_add(t, t, em);
    sc_inv(km, km);
    sc_mul(t, t, km);
    sc_from_mont(ss, t);
    return !sc_is_zero(ss);
}

/* Verifies (r, s) against e and the public point Q given in ordinary
 * affine form. Q is validated: on the curve, coordinates below p. */
int ecdsa_verify(const limb_t *e, const limb_t *rr, const limb_t *ss,
                 const limb_t *qx, const limb_t *qy)
{
    limb_t t[L_];
    if (sc_is_zero(rr) || sc_is_zero(ss)) return 0;       /* 1 <= r, s */
    if (!sc_sub_raw(t, rr, SC_N)) return 0;               /* r <= n - 1 */
    if (!sc_sub_raw(t, ss, SC_N)) return 0;
    if (!pt_validate(qx, qy)) return 0;

    /* u1 = e/s, u2 = r/s mod n; w doubles as scratch throughout */
    limb_t w[L_], u1[L_], u2[L_];
    sc_to_mont(w, ss); sc_inv(w, w);
    sc_to_mont(u1, e);  sc_mul(u1, u1, w); sc_from_mont(u1, u1);
    sc_to_mont(u2, rr); sc_mul(u2, u2, w); sc_from_mont(u2, u2);
    /* u2 != 0 since r, s != 0. u1 = 0 exactly when e = 0 mod n. */

    limb_t bx[L_], by[L_], ax[L_], ay[L_];
    fe_to_mont(ax, qx); fe_to_mont(ay, qy);
    pt_mul(bx, by, u2, ax, ay);                      /* [u2]Q */
    if (!sc_is_zero(u1)) {
        MUL_G(ax, ay, u1);                           /* [u1]G */
        if (!aff_add(bx, by, ax, ay, bx, by)) return 0;   /* sum is infinity */
    }
    fe_from_mont(w, bx);
    return fe_eq(w, rr);
}

/* ---------------------------------------------------------------- */
/* ECDH: the x-coordinate of [d]P in ordinary form. The peer point is  */
/* validated first; an invalid point yields 0 and no output.           */
/* ---------------------------------------------------------------- */
int ecdh(limb_t *sx, const limb_t *d, const limb_t *px, const limb_t *py)
{
    if (!pt_validate(px, py)) return 0;
    limb_t pxm[L_], pym[L_], rx[L_], ry[L_];
    fe_to_mont(pxm, px); fe_to_mont(pym, py);
    pt_mul(rx, ry, d, pxm, pym);
    fe_from_mont(sx, rx);
    return 1;
}
