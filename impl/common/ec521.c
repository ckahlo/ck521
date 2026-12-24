/* ck521r1 -- curve arithmetic: tangent coordinates and scalar multiplication.
 * Portable C, generic in the limb width (see ck521r1_params.h).
 *
 * SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 Christian Kahlo / VX4.NET
 *
 * Representation jacL = (X, N, Z, L) with
 *     x = X/Z^2,   y = N/(2 Z^3),   N = 2Y,   L = 3X^2 + a Z^4.
 * L is the numerator of the tangent slope. Carrying it is the reason the
 * doubling costs 4M+3S for ARBITRARY a. ck521r1 has a verifiably
 * pseudo-random A, and this is precisely where that stops being a
 * disadvantage: no A = -3 model and no isomorphism detour is needed.
 *
 * The doubling returns -2P, so the sign flips at every step; with an even
 * window width it cancels out, which is why WBITS is even here.
 *
 * Completeness without any run-time test. An addition of [u]P and [v]P
 * fails exactly when one of u, v, u-v, u+v is divisible by n. Three facts
 * together rule that out for every scalar in [1, n-1]:
 *
 *   1. Recoding. K = k for odd k, and K = n - k for even k. K therefore
 *      stays inside [1, n-1], the range the proofs are stated for, and the
 *      chain length does not depend on the scalar. For even k the chain
 *      yields -[k]P, corrected by one masked negation at the end.
 *      Making the scalar odd as k + n would instead inflate it and leave
 *      that range -- do not do it.
 *
 *   2. Odd-digit lemma. With signed odd digits the accumulator comes
 *      straight out of a doubling and is therefore a non-zero EVEN
 *      multiple, while the digit is ODD. As integers the two can be
 *      neither equal nor opposite. Adding a point to itself is thus
 *      structurally impossible, for every addition except the last.
 *
 *   3. Last addition. There the operands reach up to n, and exactly one
 *      candidate remains: K = n XOR 2M, with M the mask of the bit
 *      positions added last. For windows of w bits M = 2^w - 1, so 2M
 *      inverts bits 1..w, and whether the candidate lies below n is
 *      decided by bit w of n.
 *
 *      For ck521r1 the low 16 bits of n are 0100000100001111. Bit 4 is 0,
 *      so at w = 4 the candidate is n + 2 and lies ABOVE n: ck521r1 has no
 *      exceptional scalar at this window width. Safe widths are
 *      4, 5, 6, 7, 9, 10 and 11; widths 2, 3 and 8 do have one. Changing
 *      WBITS therefore requires re-deriving this.
 *
 * Verified: all scalars from 1 to 100000, 4000 random ones and the 1000
 * largest produce no exceptional case. pt_exceptions below is a watchdog
 * that must stay at zero.
 */

#include <stdint.h>
#include <string.h>
#include <stdint.h>
#include "ck521r1_params.h"
#ifdef CK521R1_COMB
#include "ck521r1_comb.h"
#endif

#define L_ FE_LIMBS
#define LB LIMB_BITS
#define BYTES (L_ * sizeof(limb_t))
#define WBITS 4
#define TABN  (1 << (WBITS - 1))

void fe_add(limb_t *, const limb_t *, const limb_t *);
void fe_sub(limb_t *, const limb_t *, const limb_t *);
void fe_mul_cios(limb_t *, const limb_t *, const limb_t *);
void fe_sqr(limb_t *, const limb_t *);
void fe_inv(limb_t *, const limb_t *);
int  fe_is_zero(const limb_t *);
int  fe_eq(const limb_t *, const limb_t *);
void fe_add_lazy(limb_t *, const limb_t *, const limb_t *);
void fe_sub_lazy4(limb_t *, const limb_t *, const limb_t *);
void fe_sub_lazy32(limb_t *, const limb_t *, const limb_t *);

/* Measured on x86-64: S = M, so a dedicated squaring routine does not pay.
 * Square through the CIOS multiplication. */
#define FE_MUL(r,a,b) fe_mul_cios((r),(a),(b))
#ifdef CK521R1_MULX
#define FE_SQR(r,a)   fe_sqr((r),(a))        /* 45 MULX in assembly */
#else
#define FE_SQR(r,a)   fe_mul_cios((r),(a),(a))
#endif

static void fe_dbl(limb_t *r, const limb_t *a){ fe_add(r,a,a); }
static void fe_dbl_lazy(limb_t *r, const limb_t *a){ fe_add_lazy(r,a,a); }
/* 32p - a for a lazy a below 32p */
static void fe_neg_lazy(limb_t *r, const limb_t *a){ limb_t z[L_]; memset(z, 0, sizeof z); fe_sub_lazy32(r, z, a); }
static void fe_neg(limb_t *r, const limb_t *a)
{ limb_t z[L_]; memset(z,0,sizeof z); fe_sub(r,z,a); }

typedef struct { limb_t X[L_], N[L_], Z[L_], L[L_]; } pt_t;
typedef struct { limb_t x[L_], n[L_]; } aff_t;

void pt_dbl(pt_t *o, const pt_t *P);

/* dbl-tangent-4m3s, taken verbatim from the formula catalogue and verified
 * against the group law on ck521r1 (60 random points at random scale, with
 * the invariant L = 3X^2 + a Z^4 preserved). Returns -2P. */
void pt_dbl(pt_t *o, const pt_t *P)
{
    /* Lazy arithmetic (see fp521.c): a multiplication returns a value below
     * p whatever its inputs; the sums between are left unreduced. Bounds in
     * multiples of p, for an input with X, N < 32, L < 5, Z arbitrary (what
     * pt_madd and this function return): */
    limb_t g[L_], v[L_], A[L_], D[L_], E[L_], t1[L_], t2[L_], t3[L_];
    FE_SQR(g, P->N);                              /* < 1 */
    FE_MUL(v, P->X, g);                           /* < 1 */
    FE_SQR(A, P->L);                              /* < 1 */
    FE_MUL(o->Z, P->N, P->Z);                     /* < 1; before N is overwritten (o may be P) */
    fe_dbl_lazy(t2, v);                           /* 2v < 2 */
    fe_add_lazy(t1, t2, v);                       /* 3v < 3 */
    fe_sub_lazy4(D, A, t1);                       /* D = A - 3v, < 5 */
    FE_SQR(E, D);                                 /* < 1 */
    fe_sub_lazy4(o->X, A, t2);                    /* X' = A - 2v, < 5 */
    fe_add_lazy(t3, P->L, t1);                    /* L + 3v < 8 */
    fe_sub_lazy4(t1, t3, A);                      /* L - D = L + 3v - A, < 12 */
    fe_sub_lazy32(t3, t1, g);                     /* < 44 */
    fe_add_lazy(t1, t1, g);                       /* < 13 */
    FE_MUL(t1, t3, t1);                           /* < 1 */
    fe_add_lazy(t3, A, E);                        /* < 2 */
    fe_sub_lazy4(o->N, t3, t1);                   /* N' < 6 */
    FE_MUL(t1, P->L, o->N);                       /* < 1 */
    fe_add_lazy(o->L, E, t1);                     /* L' < 2 */
}

/* Watchdog. Must always remain zero: if it fires, a precondition is
 * violated (the point is not of order n, the scalar is outside [1, n-1],
 * or the digit layout was changed). No fallback, no run-time branch. */
int pt_exceptions = 0;

/* madd-tangent-10m3s: jacN (X,N,Z) plus affine (x,n) -> jacL, producing L'
 * along the way. Verified against the group law on 60 random pairs. */
void pt_madd(pt_t *o, const pt_t *R, const aff_t *T)
{
    /* Same convention; T is affine and canonical. Input bounds as for
     * pt_dbl; returns X < 9, N < 10, L < 5, Z < 2. */
    limb_t zz[L_], h[L_], r[L_], I[L_], J[L_], V[L_], D[L_], t1[L_], t2[L_];
    FE_SQR(zz, R->Z);
    FE_MUL(h, T->x, zz); fe_sub_lazy32(h, h, R->X);          /* < 33 */
    FE_MUL(r, T->n, R->Z); FE_MUL(r, r, zz); fe_sub_lazy32(r, r, R->N); /* < 33 */

    /* No case distinction is needed here; see the header comment. The
     * counter is only a watchdog: if it ever fires, one of the
     * preconditions does not hold. */
    pt_exceptions += fe_is_zero(h);

    fe_dbl_lazy(t1, h); FE_SQR(I, t1);                        /* 2h < 66 */
    FE_MUL(J, h, I);
    FE_MUL(V, R->X, I);
    FE_SQR(t1, r); fe_sub_lazy4(t1, t1, J);                   /* < 5 */
    fe_dbl_lazy(t2, V); fe_sub_lazy4(t1, t1, t2);             /* X3 < 9 */
    fe_sub_lazy32(D, V, t1);                                  /* < 33 */
    FE_MUL(t2, r, D);
    FE_MUL(o->N, R->N, J);
    fe_sub_lazy4(o->N, t2, o->N); fe_dbl_lazy(o->N, o->N);    /* N3 < 10 */
    fe_add_lazy(t2, D, J); FE_MUL(t2, D, t2);                 /* D + J < 34 */
    FE_MUL(o->L, r, o->N); fe_sub_lazy4(o->L, t2, o->L);      /* L3 < 5 */
    FE_MUL(o->Z, R->Z, h); fe_dbl_lazy(o->Z, o->Z);           /* Z3 < 2 */
    memcpy(o->X, t1, sizeof t1);
}

/* Plain Jacobian helpers, used only to build the table once. Simplicity
 * matters more than speed here. */
typedef struct { limb_t X[L_], Y[L_], Z[L_]; } jac_t;

static void jac_dbl(jac_t *o, const jac_t *P)
{
    limb_t XX[L_],YY[L_],YYYY[L_],ZZ[L_],S[L_],M[L_],T[L_],t1[L_],t2[L_];
    FE_SQR(XX,P->X); FE_SQR(YY,P->Y); FE_SQR(YYYY,YY); FE_SQR(ZZ,P->Z);
    fe_add(t1,P->X,YY); FE_SQR(t1,t1); fe_sub(t1,t1,XX); fe_sub(t1,t1,YYYY);
    fe_dbl(S,t1);
    fe_dbl(t1,XX); fe_add(t1,t1,XX);
    FE_SQR(t2,ZZ); FE_MUL(t2,t2,FE_A); fe_add(M,t1,t2);
    FE_SQR(T,M); fe_dbl(t1,S); fe_sub(T,T,t1);
    fe_add(t1,P->Y,P->Z); FE_SQR(t1,t1); fe_sub(t1,t1,YY); fe_sub(o->Z,t1,ZZ);
    fe_sub(t1,S,T); FE_MUL(t1,M,t1);
    fe_dbl(t2,YYYY); fe_dbl(t2,t2); fe_dbl(t2,t2);
    fe_sub(o->Y,t1,t2);
    memcpy(o->X,T,sizeof T);
}

static void jac_add(jac_t *o, const jac_t *P, const jac_t *Q)
{
    /* add-2007-bl with the temporaries reused: eight field elements. */
    limb_t Z1Z1[L_], Z2Z2[L_], U1[L_], S1[L_], H[L_], r[L_], I[L_], V[L_];
    FE_SQR(Z1Z1,P->Z); FE_SQR(Z2Z2,Q->Z);
    FE_MUL(U1,P->X,Z2Z2);
    FE_MUL(H,Q->X,Z1Z1);  fe_sub(H,H,U1);                 /* H = U2 - U1 */
    FE_MUL(S1,P->Y,Q->Z); FE_MUL(S1,S1,Z2Z2);
    FE_MUL(r,Q->Y,P->Z);  FE_MUL(r,r,Z1Z1);
    fe_sub(r,r,S1); fe_dbl(r,r);                          /* r = 2 (S2 - S1) */
    fe_dbl(I,H); FE_SQR(I,I);                             /* I = (2H)^2 */
    FE_MUL(V,U1,I);                                       /* V = U1 I */
    FE_MUL(I,H,I);                                        /* I := J = H I */
    FE_SQR(U1,r); fe_sub(U1,U1,I); fe_sub(U1,U1,V); fe_sub(U1,U1,V);  /* X3 */
    fe_sub(V,V,U1); FE_MUL(V,r,V);                        /* r (V - X3) */
    FE_MUL(S1,S1,I); fe_dbl(S1,S1); fe_sub(o->Y,V,S1);    /* Y3 */
    fe_add(r,P->Z,Q->Z); FE_SQR(r,r); fe_sub(r,r,Z1Z1); fe_sub(r,r,Z2Z2);
    FE_MUL(o->Z,r,H);                                     /* Z3 */
    memcpy(o->X,U1,BYTES);
}

/* Table 1P, 3P, ..., 15P with ONE common denominator Zc and no inversion.
 *
 * Each point (X_i : Y_i : Z_i) is scaled by c_i = prod_{j != i} Z_j, so that
 * (X_i c_i^2 : Y_i c_i^3 : Zc) with Zc = prod_j Z_j. Read with Zc as the
 * unit, the pairs (X_i c_i^2, Y_i c_i^3) are AFFINE points on the isomorphic
 * curve E': y^2 = x^3 + a Zc^4 x + b Zc^6, image of E under
 * (x, y) -> (Zc^2 x, Zc^3 y). The whole chain runs on E'. The formulas never
 * use b, and a only enters through the initial L, so a' = a Zc^4 is all that
 * changes. At the end the result (X : N : Z) on E' is (X : N : Z Zc) on E,
 * and a single inversion of 2 Z Zc gives the affine result on E.
 *
 * Cost: 3 (TABN-1) multiplications for the cofactors, 1S + 3M per point,
 * instead of one inversion of about 780 M. */
void pt_table(aff_t *tab, limb_t *zc, limb_t *a_iso,
              const limb_t *px, const limb_t *py)
{
    /* The odd multiples are built in Jacobian form straight into the output
     * table (X in .x, Y in .n) with their Z kept apart; the scaling then
     * overwrites them in place. Keeps the stack at one jac_t plus TABN
     * field elements instead of TABN jac_t. */
    limb_t Z[TABN][L_];
    jac_t cur, two;
    memcpy(cur.X,px,BYTES); memcpy(cur.Y,py,BYTES); memcpy(cur.Z,FE_ONE,BYTES);
    jac_dbl(&two,&cur);
    for (int i=0;i<TABN;i++){
        if (i) jac_add(&cur,&cur,&two);
        memcpy(tab[i].x, cur.X, BYTES); memcpy(tab[i].n, cur.Y, BYTES); memcpy(Z[i], cur.Z, BYTES);
    }

    /* c_i = prod_{j != i} Z_j = prefix[i] * suffix_i, the suffix as a running
     * product from the top so that only the prefixes need an array. */
    limb_t prefix[TABN][L_], suf[L_], c[L_], c2[L_];
    memcpy(prefix[0], FE_ONE, BYTES);
    for (int i=1;i<TABN;i++) FE_MUL(prefix[i], prefix[i-1], Z[i-1]);
    FE_MUL(zc, prefix[TABN-1], Z[TABN-1]);

    memcpy(suf, FE_ONE, BYTES);
    for (int i=TABN-1;i>=0;i--){
        FE_MUL(c, prefix[i], suf);                 /* cofactor of point i */
        FE_SQR(c2, c);
        FE_MUL(tab[i].x, tab[i].x, c2);            /* X c^2 */
        FE_MUL(c2, c2, c);                         /* c^3 */
        FE_MUL(tab[i].n, tab[i].n, c2);            /* Y c^3 */
        fe_dbl(tab[i].n, tab[i].n);                /* n = 2y */
        FE_MUL(suf, suf, Z[i]);
    }

    /* a' = a Zc^4 */
    FE_SQR(c, zc); FE_SQR(c2, c); FE_MUL(a_iso, FE_A, c2);
}

/* Constant-time selection of entry |d|/2 from the table, and negation when
 * d < 0, both by masks: no data-dependent index, no branch. */
static void tab_select(aff_t *out, const aff_t *tab, int d)
{
    const limb_t neg  = (limb_t)0 - (limb_t)((unsigned)d >> 31);   /* ~0 if d < 0 */
    const unsigned idx  = (unsigned)((d ^ (int)neg) - (int)neg) >> 1;   /* |d| >> 1 */
    limb_t x[L_], n[L_];
    memset(x, 0, sizeof x); memset(n, 0, sizeof n);
    for (unsigned i=0;i<TABN;i++){
        const limb_t m = (limb_t)0 - (limb_t)((i ^ idx) == 0);
        for (int j=0;j<L_;j++){ x[j] |= tab[i].x[j] & m; n[j] |= tab[i].n[j] & m; }
    }
    limb_t nn[L_]; fe_neg(nn, n);
    for (int j=0;j<L_;j++){ out->x[j] = x[j]; out->n[j] = (n[j] & ~neg) | (nn[j] & neg); }
}

/* Regular signed-digit recoding (Joye/Tunstall): every digit odd, drawn
 * from {+-1, ..., +-15}, never zero. One addition per window, whatever
 * the scalar. */
/* Recoding into signed ODD digits. Fixed length: exactly DIGITS digits for
 * every scalar, so the running time does not depend on the scalar. The
 * identity still holds for small K because the surplus digits -(2^w - 1)
 * sum to zero. */
#define DIGITS ((521 + WBITS) / WBITS)      /* 131 at w = 4 */

int recode(int8_t *digits, const limb_t *k)
{
    limb_t t[L_];
    memcpy(t, k, BYTES);
    const limb_t mask = (1u << (WBITS+1)) - 1;
    for (int m = 0; m < DIGITS - 1; m++) {
        int dd = (int)(t[0] & mask) - (1 << WBITS);
        digits[m] = (int8_t)dd;
        /* t -= dd, as a full-width subtraction of the sign-extended digit:
         * no branch on the digit, same work for every value. */
        { limb_t sub = (limb_t)(long long)dd, borrow = 0;
          for (int j=0;j<L_;j++){
              dlimb_t r = (dlimb_t)t[j] - sub - borrow;
              t[j] = (limb_t)r; borrow = (limb_t)(r >> (2*LB-1));
              sub = (limb_t)0 - (limb_t)((unsigned)dd >> 31);   /* sign extension for the upper limbs */
          } }
        for (int j=0;j<L_-1;j++) t[j] = (t[j]>>WBITS) | (t[j+1]<<(LB-WBITS));
        t[L_-1] >>= WBITS;
    }
    digits[DIGITS-1] = (int8_t)t[0];
    return DIGITS;
}

/* 1 if (x, y) in ordinary form is a point on the curve with x, y < p.
 * h = 1 for ck521r1, so there is no subgroup to check. Public inputs,
 * early exits allowed. */
int pt_validate(const limb_t *x, const limb_t *y)
{
    /* x, y < p */
    for (int which = 0; which < 2; which++) {
        const limb_t *v = which ? y : x;
        int less = 0, done = 0;
        for (int i = L_ - 1; i >= 0 && !done; i--) {
            if (v[i] < FE_P[i]) { less = 1; done = 1; }
            else if (v[i] > FE_P[i]) done = 1;
        }
        if (!less) return 0;
    }
    limb_t xm[L_], ym[L_], lhs[L_], rhs[L_], t[L_];
    extern void fe_to_mont(limb_t *, const limb_t *);
    fe_to_mont(xm, x); fe_to_mont(ym, y);
    FE_SQR(lhs, ym);
    FE_SQR(t, xm); FE_MUL(rhs, t, xm);          /* x^3 */
    FE_MUL(t, FE_A, xm); fe_add(rhs, rhs, t);   /* + a x */
    fe_add(rhs, rhs, FE_B);                     /* + b */
    return fe_eq(lhs, rhs);
}

void pt_mul(limb_t *rx, limb_t *ry, const limb_t *k,
            const limb_t *px, const limb_t *py)
{
    aff_t tab[TABN], sel;
    limb_t zc[L_], a_iso[L_];
    pt_table(tab, zc, a_iso, px, py);

    /* Make the scalar odd: K = k for odd k, otherwise K = n - k. */
    limb_t kk[L_];
    const limb_t even = (limb_t)0 - (limb_t)(((k[0] & 1) ^ 1)); /* ~0 if k is even */
    { limb_t diff[L_], borrow = 0;
      for (int j=0;j<L_;j++){
          dlimb_t d = (dlimb_t)FE_ORDER[j] - k[j] - borrow;
          diff[j] = (limb_t)d;
          borrow = (limb_t)(d >> (2*LB-1));
      }
      for (int j=0;j<L_;j++) kk[j] = (k[j] & ~even) | (diff[j] & even);
    }

    int8_t digits[DIGITS];
    int m = recode(digits, kk);

    /* Accumulator on E': affine start point, Z = 1, L = 3 X^2 + a'. */
    pt_t R;
    tab_select(&sel, tab, digits[m-1]);
    memcpy(R.X, sel.x, BYTES);
    memcpy(R.N, sel.n, BYTES);
    memcpy(R.Z, FE_ONE, BYTES);
    { limb_t t1[L_], t2[L_];
      FE_SQR(t1,R.X); fe_dbl(t2,t1); fe_add(t2,t2,t1); fe_add(R.L,t2,a_iso); }

    for (int i=m-2;i>=0;i--){
        for (int j=0;j<WBITS;j++) pt_dbl(&R,&R);
        tab_select(&sel, tab, digits[i]);
        pt_madd(&R,&R,&sel);
    }

    /* Back to E and to affine with ONE inversion: Zt = Z Zc, w = 1/(2 Zt),
     * then x = X (2w)^2 = 4 X w^2 and y = N / (2 Zt^3) = 4 N w^3. */
    limb_t w[L_], w2[L_];
    FE_MUL(zc, R.Z, zc);                       /* Zt = Z Zc, reusing zc */
    fe_dbl(zc, zc);
    fe_inv(w, zc);
    FE_SQR(w2, w);
    FE_MUL(rx, R.X, w2); fe_dbl(rx, rx); fe_dbl(rx, rx);      /* 4 X w^2 */
    FE_MUL(w2, w2, w);                                         /* w^3 */
    FE_MUL(w, R.N, w2); fe_dbl(w, w); fe_dbl(w, w);            /* 4 N w^3 */
    fe_neg(w2, w);
    for (int j=0;j<L_;j++) ry[j] = (w[j] & ~even) | (w2[j] & even);
}

/* ---------------------------------------------------------------- */
/* Fixed base: comb over precomputed multiples of G, following a layout   */
/* the layout checker accepted on ck521r1 (ck521r1_comb.h, generated).    */
/* Same recoding as pt_mul: K = k for odd k, n - k for even k, final      */
/* masked negation. x = (K >> 1) | 2^(D-1) holds the sign of each digit.   */
/* Every lookup is a masked scan over its table; no index depends on k.    */
/* Precondition: 1 <= k <= n - 1.                                         */
/* ---------------------------------------------------------------- */
#ifdef CK521R1_COMB_H

static inline limb_t comb_bit(const limb_t *x, int i)
{ return (x[i / LB] >> (i % LB)) & 1; }

/* out = entry idx of table tab (masked scan), negated where neg is all ones */
static void comb_select(aff_t *out, int tab, unsigned idx, limb_t neg)
{
    limb_t x[L_], n[L_];
    memset(x, 0, sizeof x); memset(n, 0, sizeof n);
    for (unsigned e = COMB_OFFSET[tab]; e < COMB_OFFSET[tab + 1]; e++) {
        const limb_t m = (limb_t)0 - (limb_t)(((e - COMB_OFFSET[tab]) ^ idx) == 0);
        for (int j = 0; j < L_; j++) { x[j] |= COMB_TABLE[e].x[j] & m; n[j] |= COMB_TABLE[e].n[j] & m; }
    }
    limb_t nn[L_]; fe_neg(nn, n);
    for (int j = 0; j < L_; j++) { out->x[j] = x[j]; out->n[j] = (n[j] & ~neg) | (nn[j] & neg); }
}

void pt_mul_fixed(limb_t *rx, limb_t *ry, const limb_t *k)
{
    /* K = k or n - k, then x = (K >> 1) | 2^(D-1) */
    limb_t x[L_];
    const limb_t even = (limb_t)0 - (limb_t)(((k[0] & 1) ^ 1));
    { limb_t diff[L_], borrow = 0;
      for (int j = 0; j < L_; j++) {
          dlimb_t d = (dlimb_t)FE_ORDER[j] - k[j] - borrow;
          diff[j] = (limb_t)d; borrow = (limb_t)(d >> (2*LB-1));
      }
      for (int j = 0; j < L_; j++) x[j] = (k[j] & ~even) | (diff[j] & even);
      for (int j = 0; j < L_ - 1; j++) x[j] = (x[j] >> 1) | (x[j+1] << (LB - 1));
      x[L_-1] >>= 1;
      x[(COMB_DIGITS-1) / LB] |= (limb_t)1 << ((COMB_DIGITS-1) % LB);
    }

    pt_t R; aff_t sel;
    for (int s = 0; s < COMB_LOOKUPS; s++) {
        const comb_look_t *lk = &COMB_LOOK[s];
        if (lk->dbl) {                              /* layout step, not data */
            pt_dbl(&R, &R);                         /* -2R */
            fe_neg_lazy(R.N, R.N);                  /* 2R: L is even in Y, unchanged; N < 6 -> < 32 */
        }
        const limb_t stop = lk->top < 0 ? 1 : comb_bit(x, lk->top);
        unsigned idx = 0;
        for (int j = 0; j < lk->nlow; j++)
            idx |= (unsigned)((comb_bit(x, lk->low[j]) ^ stop ^ 1) & 1) << j;
        comb_select(&sel, lk->tab, idx, (limb_t)0 - (limb_t)(stop ^ 1));
        if (s == 0) {
            memcpy(R.X, sel.x, BYTES); memcpy(R.N, sel.n, BYTES); memcpy(R.Z, FE_ONE, BYTES);
            limb_t t1[L_], t2[L_];
            FE_SQR(t1, R.X); fe_dbl(t2, t1); fe_add(t2, t2, t1); fe_add(R.L, t2, FE_A);
        } else {
            pt_madd(&R, &R, &sel);
        }
    }

    /* to affine with one inversion of 2Z, as in pt_mul */
    limb_t w[L_], w2[L_];
    fe_dbl(w2, R.Z);
    fe_inv(w, w2);
    FE_SQR(w2, w);
    FE_MUL(rx, R.X, w2); fe_dbl(rx, rx); fe_dbl(rx, rx);
    FE_MUL(w2, w2, w);
    FE_MUL(w, R.N, w2); fe_dbl(w, w); fe_dbl(w, w);
    fe_neg(w2, w);
    for (int j = 0; j < L_; j++) ry[j] = (w[j] & ~even) | (w2[j] & even);
}
#endif /* CK521R1_COMB_H */
