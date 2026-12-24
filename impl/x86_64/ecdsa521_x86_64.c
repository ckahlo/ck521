/* ck521r1 -- scalar arithmetic modulo n, ECDSA and ECDH.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 Christian Kahlo / VX4.NET
 *
 * Builds on fp521_x86_64.c (field mod p) and ec521_x86_64.c (curve).
 *
 * The hash function deliberately does NOT live here: ecdsa_sign takes e,
 * not the message. The specification fixes SHA-512; computing the hash is
 * the caller's job, which keeps this file free of hash code.
 *
 * Scalars cross the interface in ordinary (non-Montgomery) form, as nine
 * limbs of 64 bits, least significant first.
 *
 * Note n > p for ck521r1, so an x-coordinate is always smaller than n and
 * the reduction of r modulo n is a no-op. This is checked when the
 * constants are generated, not assumed here.
 */

#include <stdint.h>
#include <string.h>
#include "ck521r1_params.h"
#include "ck521r1_scalar.h"

#define L_ FE_LIMBS
typedef __uint128_t u128;

void fe_add(uint64_t *, const uint64_t *, const uint64_t *);
void fe_sub(uint64_t *, const uint64_t *, const uint64_t *);
void fe_mul_cios(uint64_t *, const uint64_t *, const uint64_t *);
void fe_inv(uint64_t *, const uint64_t *);
void fe_to_mont(uint64_t *, const uint64_t *);
void fe_from_mont(uint64_t *, const uint64_t *);
int  fe_eq(const uint64_t *, const uint64_t *);
void pt_mul(uint64_t *, uint64_t *, const uint64_t *, const uint64_t *, const uint64_t *);

/* ---------------------------------------------------------------- */
/* Arithmetic modulo n. Same construction as the field mod p: CIOS with  */
/* the no-carry shortcut, since n too leaves 55 spare bits up top.      */
/* ---------------------------------------------------------------- */

static uint64_t sc_sub_raw(uint64_t *r, const uint64_t *a, const uint64_t *b)
{
    uint64_t borrow = 0;
    for (int i = 0; i < L_; i++) {
        u128 d = (u128)a[i] - b[i] - borrow;
        r[i] = (uint64_t)d;
        borrow = (uint64_t)(d >> 127);
    }
    return borrow;
}

void sc_add(uint64_t *r, const uint64_t *a, const uint64_t *b)
{
    uint64_t carry = 0;
    for (int i = 0; i < L_; i++) {
        u128 s = (u128)a[i] + b[i] + carry;
        r[i] = (uint64_t)s;
        carry = (uint64_t)(s >> 64);
    }
    uint64_t t[L_];
    uint64_t borrow = sc_sub_raw(t, r, SC_N);
    uint64_t keep = borrow - 1;
    for (int i = 0; i < L_; i++) r[i] = (r[i] & ~keep) | (t[i] & keep);
}

void sc_mul(uint64_t *r, const uint64_t *a, const uint64_t *b)
{
    uint64_t t[L_ + 1];
    memset(t, 0, sizeof t);
    for (int i = 0; i < L_; i++) {
        uint64_t carry = 0;
        for (int j = 0; j < L_; j++) {
            u128 s = (u128)a[j] * b[i] + t[j] + carry;
            t[j] = (uint64_t)s;
            carry = (uint64_t)(s >> 64);
        }
        u128 s = (u128)t[L_] + carry;
        t[L_] = (uint64_t)s;
        uint64_t hi = (uint64_t)(s >> 64);

        uint64_t m = t[0] * SC_NINV;
        { u128 u = (u128)m * SC_N[0] + t[0]; carry = (uint64_t)(u >> 64); }
        for (int j = 1; j < L_; j++) {
            u128 u = (u128)m * SC_N[j] + t[j] + carry;
            t[j - 1] = (uint64_t)u;
            carry = (uint64_t)(u >> 64);
        }
        u128 u = (u128)t[L_] + carry;
        t[L_ - 1] = (uint64_t)u;
        t[L_] = hi + (uint64_t)(u >> 64);
    }
    uint64_t tmp[L_];
    uint64_t borrow = sc_sub_raw(tmp, t, SC_N);
    uint64_t keep = t[L_] ? ~(uint64_t)0 : (borrow - 1);
    for (int i = 0; i < L_; i++) r[i] = (t[i] & ~keep) | (tmp[i] & keep);
}

void sc_to_mont(uint64_t *r, const uint64_t *a)   { sc_mul(r, a, SC_R2); }
void sc_from_mont(uint64_t *r, const uint64_t *a)
{
    uint64_t one[L_] = {1};
    for (int i = 1; i < L_; i++) one[i] = 0;
    sc_mul(r, a, one);
}

/* Inverse modulo n as a^(n-2); n is prime. */
void sc_inv(uint64_t *r, const uint64_t *a)
{
    uint64_t e[L_], two[L_] = {2};
    for (int i = 1; i < L_; i++) two[i] = 0;
    (void)sc_sub_raw(e, SC_N, two);

    uint64_t acc[L_];
    memcpy(acc, a, L_*8);
    int started = 0;
    for (int bit = 520; bit >= 0; bit--) {
        if (started) sc_mul(acc, acc, acc);
        if ((e[bit / 64] >> (bit % 64)) & 1) {
            if (!started) { memcpy(acc, a, L_*8); started = 1; }
            else sc_mul(acc, acc, a);
        }
    }
    memcpy(r, acc, L_*8);
}

/* ---------------------------------------------------------------- */
/* Affine addition of two distinct points. For PUBLIC inputs only       */
/* (signature verification): the denominator is tested at the end, as   */
/* the completeness argument prescribes for public inputs.              */
/* ---------------------------------------------------------------- */
static int aff_add(uint64_t *x3, uint64_t *y3,
                   const uint64_t *x1, const uint64_t *y1,
                   const uint64_t *x2, const uint64_t *y2)
{
    uint64_t dx[L_], dy[L_], lam[L_], t[L_];
    fe_sub(dx, x2, x1);
    { uint64_t acc = 0; for (int i = 0; i < L_; i++) acc |= dx[i];
      if (acc == 0) return 0; }           /* equal x: not handled here */
    fe_sub(dy, y2, y1);
    fe_inv(t, dx);
    fe_mul_cios(lam, dy, t);
    fe_mul_cios(t, lam, lam);
    fe_sub(t, t, x1); fe_sub(t, t, x2);   /* x3 */
    fe_sub(dy, x1, t);
    fe_mul_cios(dx, lam, dy);
    fe_sub(y3, dx, y1);
    memcpy(x3, t, L_*8);
    return 1;
}

/* ---------------------------------------------------------------- */
/* ECDSA. All scalars in ordinary form.                                */
/* ---------------------------------------------------------------- */

/* r = x([k]G) mod n ; s = k^-1 (e + r d) mod n.
 * Returns 0 if r or s would be zero, in which case a fresh k is needed. */
int ecdsa_sign(uint64_t *rr, uint64_t *ss,
               const uint64_t *e, const uint64_t *d, const uint64_t *k)
{
    uint64_t px[L_], py[L_], rx[L_], ry[L_];
    memcpy(px, FE_GX, L_*8); memcpy(py, FE_GY, L_*8);
    pt_mul(rx, ry, k, px, py);
    fe_from_mont(rr, rx);                 /* n > p, so mod n is a no-op */

    uint64_t acc = 0;
    for (int i = 0; i < L_; i++) acc |= rr[i];
    if (acc == 0) return 0;

    uint64_t km[L_], em[L_], dm[L_], rm[L_], t[L_];
    sc_to_mont(km, k); sc_to_mont(em, e); sc_to_mont(dm, d); sc_to_mont(rm, rr);
    sc_mul(t, rm, dm);
    sc_add(t, t, em);
    sc_inv(km, km);
    sc_mul(t, t, km);
    sc_from_mont(ss, t);

    acc = 0;
    for (int i = 0; i < L_; i++) acc |= ss[i];
    return acc != 0;
}

/* Verifies (r, s) against e and the public point Q. */
int ecdsa_verify(const uint64_t *e, const uint64_t *rr, const uint64_t *ss,
                 const uint64_t *qx, const uint64_t *qy)
{
    /* 1 <= r, s <= n-1 */
    uint64_t t[L_], acc = 0;
    for (int i = 0; i < L_; i++) acc |= rr[i];
    if (acc == 0) return 0;
    acc = 0;
    for (int i = 0; i < L_; i++) acc |= ss[i];
    if (acc == 0) return 0;
    if (!sc_sub_raw(t, rr, SC_N)) return 0;
    if (!sc_sub_raw(t, ss, SC_N)) return 0;

    uint64_t w[L_], sm[L_], em[L_], rm[L_], u1[L_], u2[L_];
    sc_to_mont(sm, ss); sc_inv(w, sm);
    sc_to_mont(em, e);  sc_to_mont(rm, rr);
    sc_mul(u1, em, w); sc_from_mont(u1, u1);
    sc_mul(u2, rm, w); sc_from_mont(u2, u2);

    uint64_t gx[L_], gy[L_], ax[L_], ay[L_], bx[L_], by[L_], qxm[L_], qym[L_];
    memcpy(gx, FE_GX, L_*8); memcpy(gy, FE_GY, L_*8);
    fe_to_mont(qxm, qx); fe_to_mont(qym, qy);
    pt_mul(ax, ay, u1, gx, gy);
    pt_mul(bx, by, u2, qxm, qym);

    uint64_t sx[L_], sy[L_], out[L_];
    if (!aff_add(sx, sy, ax, ay, bx, by)) return 0;
    fe_from_mont(out, sx);
    return fe_eq(out, rr);
}

/* ---------------------------------------------------------------- */
/* ECDH: the x-coordinate of [d]P, in ordinary form.                   */
/* ---------------------------------------------------------------- */
int ecdh(uint64_t *sx, const uint64_t *d, const uint64_t *px, const uint64_t *py)
{
    uint64_t pxm[L_], pym[L_], rx[L_], ry[L_];
    fe_to_mont(pxm, px); fe_to_mont(pym, py);
    pt_mul(rx, ry, d, pxm, pym);
    fe_from_mont(sx, rx);
    return 1;
}
