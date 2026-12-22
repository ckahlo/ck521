/* SPDX-License-Identifier: Apache-2.0 */
/*
 * ck521r1 point arithmetic on top of the fiat-crypto field code.
 *
 * - Addition: the complete projective formula of Renes, Costello and Batina
 *   (EUROCRYPT 2016, Algorithm 1, general a). On ck521r1 it is valid for every
 *   pair of points, including doubling, inverses and the point at infinity
 *   (see ../../tools/complete_add.py), so there are no special cases.
 * - Scalar multiplication: one doubling and one addition per scalar bit, always
 *   both, with a constant-time select. No branch or table index depends on the
 *   scalar. This is a source-level property, not a side-channel evaluation.
 *
 * Reference code: clarity over speed. Coordinates are projective (X : Y : Z),
 * field elements in the Montgomery domain, the point at infinity is (0 : 1 : 0).
 * Octet strings are 66 octets, little-endian (the fiat-crypto convention; SEC1
 * uses big-endian).
 *
 * Build: cc -O2 -DCK521_WORD=64 -c ck521r1_ec.c      (or -DCK521_WORD=32)
 */
#include <stdint.h>
#include <stddef.h>

#ifndef CK521_WORD
#  define CK521_WORD 64
#endif
#if CK521_WORD == 64
#  include "ck521r1_64.c"
typedef uint64_t ck_word;
#  define CK_LIMBS 9
#elif CK521_WORD == 32
#  include "ck521r1_32.c"
typedef uint32_t ck_word;
#  define CK_LIMBS 17
#else
#  error "CK521_WORD must be 64 or 32"
#endif

#define CK521R1_BYTES 66
#define CK521R1_BITS 521

typedef ck_word ck_fe[CK_LIMBS];
typedef struct { ck_fe X, Y, Z; } ck521r1_point;

static const uint8_t CK_P[CK521R1_BYTES] = {
  0x93, 0x70, 0xe2, 0xdf, 0x10, 0x01, 0x3b, 0x12, 0x61, 0x95, 0xed,
  0xe9, 0x36, 0x1e, 0xc0, 0xa0, 0x7d, 0x83, 0x14, 0x39, 0xac, 0xcb,
  0x98, 0x80, 0xa9, 0xf5, 0xf6, 0x0d, 0xb0, 0xe6, 0x85, 0x31, 0x66,
  0xf1, 0x68, 0xb9, 0x58, 0xec, 0xab, 0x87, 0x7d, 0x81, 0xf1, 0x39,
  0xbf, 0x61, 0x66, 0x12, 0xa5, 0xc4, 0x38, 0xef, 0x60, 0x25, 0x80,
  0x93, 0x14, 0xc3, 0xda, 0x9b, 0x8c, 0xb5, 0x67, 0x0b, 0xf3, 0x01
};
static const uint8_t CK_P_MINUS_2[CK521R1_BYTES] = {
  0x91, 0x70, 0xe2, 0xdf, 0x10, 0x01, 0x3b, 0x12, 0x61, 0x95, 0xed,
  0xe9, 0x36, 0x1e, 0xc0, 0xa0, 0x7d, 0x83, 0x14, 0x39, 0xac, 0xcb,
  0x98, 0x80, 0xa9, 0xf5, 0xf6, 0x0d, 0xb0, 0xe6, 0x85, 0x31, 0x66,
  0xf1, 0x68, 0xb9, 0x58, 0xec, 0xab, 0x87, 0x7d, 0x81, 0xf1, 0x39,
  0xbf, 0x61, 0x66, 0x12, 0xa5, 0xc4, 0x38, 0xef, 0x60, 0x25, 0x80,
  0x93, 0x14, 0xc3, 0xda, 0x9b, 0x8c, 0xb5, 0x67, 0x0b, 0xf3, 0x01
};
static const uint8_t CK_A[CK521R1_BYTES] = {
  0x7d, 0x40, 0x87, 0x70, 0xaa, 0x24, 0x41, 0xb1, 0x8a, 0x4e, 0xd4,
  0x03, 0x80, 0x8e, 0x5b, 0x57, 0xaa, 0xc2, 0x94, 0xf0, 0x7e, 0xfc,
  0xb4, 0x81, 0xaa, 0x9f, 0x18, 0xb5, 0xa4, 0x96, 0x5c, 0xd2, 0xc4,
  0x33, 0x19, 0x2c, 0x19, 0x8e, 0x86, 0xa6, 0x00, 0x70, 0x51, 0x56,
  0x03, 0xcf, 0xb0, 0x54, 0x99, 0x04, 0xfa, 0xe4, 0xf6, 0xbc, 0x7a,
  0x4c, 0x0f, 0x61, 0xb8, 0x12, 0x84, 0xa6, 0x8f, 0x62, 0x96, 0x00
};
static const uint8_t CK_B[CK521R1_BYTES] = {
  0xde, 0xbf, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const uint8_t CK_B3[CK521R1_BYTES] = {
  0x9a, 0x3f, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const uint8_t CK_GX[CK521R1_BYTES] = {
  0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const uint8_t CK_GY[CK521R1_BYTES] = {
  0x2c, 0xf3, 0xa3, 0xf5, 0xff, 0x75, 0x9a, 0xea, 0xf8, 0x6f, 0xc6,
  0x8b, 0xef, 0x01, 0x95, 0x86, 0xfa, 0x8d, 0xd3, 0x34, 0x38, 0x6b,
  0x94, 0x15, 0x79, 0x69, 0x7c, 0x27, 0xce, 0x3d, 0x97, 0xfa, 0xd4,
  0xc7, 0xad, 0xbe, 0x39, 0xc8, 0x53, 0xa1, 0x1d, 0x33, 0xd9, 0x32,
  0x98, 0x31, 0x75, 0xde, 0xf3, 0x30, 0x74, 0xe5, 0xdb, 0x7c, 0x22,
  0xc0, 0xf9, 0xf0, 0x9f, 0x62, 0x5e, 0xa8, 0xec, 0x7c, 0x79, 0x00
};

static void fe_copy(ck_fe r, const ck_fe a) {
  size_t i;
  for (i = 0; i < CK_LIMBS; i++) r[i] = a[i];
}

/* octets (value below p) -> Montgomery domain */
static void fe_from_bytes(ck_fe r, const uint8_t in[CK521R1_BYTES]) {
  ck_fe t;
  fiat_ck521r1_from_bytes(t, in);
  fiat_ck521r1_to_montgomery(r, t);
}

static void fe_to_bytes(uint8_t out[CK521R1_BYTES], const ck_fe a) {
  ck_fe t;
  fiat_ck521r1_from_montgomery(t, a);
  fiat_ck521r1_to_bytes(out, t);
}

/* 1 if the 66-octet little-endian value is below p, else 0 (constant time) */
static int below_p(const uint8_t v[CK521R1_BYTES]) {
  unsigned borrow = 0;
  size_t i;
  for (i = 0; i < CK521R1_BYTES; i++) {
    unsigned d = (unsigned)v[i] - (unsigned)CK_P[i] - borrow;
    borrow = (d >> 8) & 1u;
  }
  return (int)borrow;
}

static void point_select(ck521r1_point *r, unsigned char bit, const ck521r1_point *a, const ck521r1_point *b) {
  fiat_ck521r1_selectznz(r->X, bit, a->X, b->X);   /* bit = 0: a, bit = 1: b */
  fiat_ck521r1_selectznz(r->Y, bit, a->Y, b->Y);
  fiat_ck521r1_selectznz(r->Z, bit, a->Z, b->Z);
}

/* Renes-Costello-Batina 2016, Algorithm 1; ca = a, cb3 = 3b (Montgomery domain) */
static void point_add_c(ck521r1_point *r, const ck521r1_point *p, const ck521r1_point *q,
                        const ck_fe ca, const ck_fe cb3) {
  ck_fe t0, t1, t2, t3, t4, t5, x3, y3, z3;
  fiat_ck521r1_mul(t0, p->X, q->X);
  fiat_ck521r1_mul(t1, p->Y, q->Y);
  fiat_ck521r1_mul(t2, p->Z, q->Z);
  fiat_ck521r1_add(t3, p->X, p->Y);
  fiat_ck521r1_add(t4, q->X, q->Y);
  fiat_ck521r1_mul(t3, t3, t4);
  fiat_ck521r1_add(t4, t0, t1);
  fiat_ck521r1_sub(t3, t3, t4);
  fiat_ck521r1_add(t4, p->X, p->Z);
  fiat_ck521r1_add(t5, q->X, q->Z);
  fiat_ck521r1_mul(t4, t4, t5);
  fiat_ck521r1_add(t5, t0, t2);
  fiat_ck521r1_sub(t4, t4, t5);
  fiat_ck521r1_add(t5, p->Y, p->Z);
  fiat_ck521r1_add(x3, q->Y, q->Z);
  fiat_ck521r1_mul(t5, t5, x3);
  fiat_ck521r1_add(x3, t1, t2);
  fiat_ck521r1_sub(t5, t5, x3);
  fiat_ck521r1_mul(z3, ca, t4);
  fiat_ck521r1_mul(x3, cb3, t2);
  fiat_ck521r1_add(z3, x3, z3);
  fiat_ck521r1_sub(x3, t1, z3);
  fiat_ck521r1_add(z3, t1, z3);
  fiat_ck521r1_mul(y3, x3, z3);
  fiat_ck521r1_add(t1, t0, t0);
  fiat_ck521r1_add(t1, t1, t0);
  fiat_ck521r1_mul(t2, ca, t2);
  fiat_ck521r1_mul(t4, cb3, t4);
  fiat_ck521r1_add(t1, t1, t2);
  fiat_ck521r1_sub(t2, t0, t2);
  fiat_ck521r1_mul(t2, ca, t2);
  fiat_ck521r1_add(t4, t4, t2);
  fiat_ck521r1_mul(t0, t1, t4);
  fiat_ck521r1_add(y3, y3, t0);
  fiat_ck521r1_mul(t0, t5, t4);
  fiat_ck521r1_mul(x3, t3, x3);
  fiat_ck521r1_sub(x3, x3, t0);
  fiat_ck521r1_mul(t0, t3, t1);
  fiat_ck521r1_mul(z3, t5, z3);
  fiat_ck521r1_add(z3, z3, t0);
  fe_copy(r->X, x3);
  fe_copy(r->Y, y3);
  fe_copy(r->Z, z3);
}

/* ---- public interface -------------------------------------------------- */

void ck521r1_point_infinity(ck521r1_point *r) {
  size_t i;
  for (i = 0; i < CK_LIMBS; i++) { r->X[i] = 0; r->Z[i] = 0; }
  fiat_ck521r1_set_one(r->Y);
}

void ck521r1_point_generator(ck521r1_point *r) {
  fe_from_bytes(r->X, CK_GX);
  fe_from_bytes(r->Y, CK_GY);
  fiat_ck521r1_set_one(r->Z);
}

/* r = p + q for any p, q on the curve (r may alias p or q) */
void ck521r1_point_add(ck521r1_point *r, const ck521r1_point *p, const ck521r1_point *q) {
  ck_fe ca, cb3;
  fe_from_bytes(ca, CK_A);
  fe_from_bytes(cb3, CK_B3);
  point_add_c(r, p, q, ca, cb3);
}

/* Affine coordinates as octets. Returns 1 if (x, y) is a point of the curve
   (both below p, curve equation holds) and sets r; returns 0 otherwise.
   The curve has prime order, so every such point has order n. */
int ck521r1_point_from_affine(ck521r1_point *r, const uint8_t x[CK521R1_BYTES], const uint8_t y[CK521R1_BYTES]) {
  ck_fe ca, cb, lhs, rhs, t;
  ck_word nz;
  if (!below_p(x) || !below_p(y)) return 0;
  fe_from_bytes(r->X, x);
  fe_from_bytes(r->Y, y);
  fiat_ck521r1_set_one(r->Z);
  fe_from_bytes(ca, CK_A);
  fe_from_bytes(cb, CK_B);
  fiat_ck521r1_square(lhs, r->Y);            /* y^2 */
  fiat_ck521r1_square(t, r->X);
  fiat_ck521r1_add(t, t, ca);
  fiat_ck521r1_mul(rhs, t, r->X);            /* x^3 + a*x */
  fiat_ck521r1_add(rhs, rhs, cb);
  fiat_ck521r1_sub(t, lhs, rhs);
  fiat_ck521r1_nonzero(&nz, t);
  return nz == 0;
}

/* Returns 0 for the point at infinity (x, y set to zero), else 1 with the
   affine coordinates. The inversion is z^(p-2) with a public exponent. */
int ck521r1_point_to_affine(uint8_t x[CK521R1_BYTES], uint8_t y[CK521R1_BYTES], const ck521r1_point *p) {
  ck_fe zi, t;
  ck_word nz;
  int i;
  fiat_ck521r1_set_one(zi);
  for (i = CK521R1_BITS - 1; i >= 0; i--) {
    fiat_ck521r1_square(zi, zi);
    if ((CK_P_MINUS_2[i >> 3] >> (i & 7)) & 1) fiat_ck521r1_mul(zi, zi, p->Z);
  }
  fiat_ck521r1_mul(t, p->X, zi);
  fe_to_bytes(x, t);
  fiat_ck521r1_mul(t, p->Y, zi);
  fe_to_bytes(y, t);
  fiat_ck521r1_nonzero(&nz, p->Z);
  return nz != 0;
}

/* r = k * p, k as 66 octets little-endian (bits 0..520 are used). Works for
   every k, including 0 and multiples of n. r may alias p. */
void ck521r1_scalar_mul(ck521r1_point *r, const uint8_t k[CK521R1_BYTES], const ck521r1_point *p) {
  ck_fe ca, cb3;
  ck521r1_point acc, sum, base;
  int i;
  fe_from_bytes(ca, CK_A);
  fe_from_bytes(cb3, CK_B3);
  base = *p;
  ck521r1_point_infinity(&acc);
  for (i = CK521R1_BITS - 1; i >= 0; i--) {
    unsigned char bit = (unsigned char)((k[i >> 3] >> (i & 7)) & 1);
    point_add_c(&acc, &acc, &acc, ca, cb3);
    point_add_c(&sum, &acc, &base, ca, cb3);
    point_select(&acc, bit, &acc, &sum);
  }
  *r = acc;
}

/* ECDH: shared = x-coordinate of k * (qx, qy). Returns 1 on success; 0 if the
   peer point is not on the curve or the result is the point at infinity. */
int ck521r1_ecdh(uint8_t shared_x[CK521R1_BYTES], const uint8_t k[CK521R1_BYTES],
                 const uint8_t qx[CK521R1_BYTES], const uint8_t qy[CK521R1_BYTES]) {
  ck521r1_point q;
  uint8_t y[CK521R1_BYTES];
  if (!ck521r1_point_from_affine(&q, qx, qy)) return 0;
  ck521r1_scalar_mul(&q, k, &q);
  return ck521r1_point_to_affine(shared_x, y, &q);
}
