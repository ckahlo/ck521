/* ck521r1 -- curve arithmetic: tangent coordinates and scalar multiplication.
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
#include "ck521r1_params.h"

#define L_ FE_LIMBS
#define WBITS 4
#define TABN  (1 << (WBITS - 1))

void fe_add(uint64_t *, const uint64_t *, const uint64_t *);
void fe_sub(uint64_t *, const uint64_t *, const uint64_t *);
void fe_mul_cios(uint64_t *, const uint64_t *, const uint64_t *);
void fe_inv(uint64_t *, const uint64_t *);

/* Measured on x86-64: S = M, so a dedicated squaring routine does not pay.
 * Square through the CIOS multiplication. */
#define FE_MUL(r,a,b) fe_mul_cios((r),(a),(b))
#define FE_SQR(r,a)   fe_mul_cios((r),(a),(a))

static const uint64_t FE_ORDER[L_] = {
  0x2f5741b55f35410fULL, 0x00cf649a6de1e27bULL, 0x90ebcf900baf86a7ULL,
  0x9fbcfba6f875188fULL, 0x87abec58b968f179ULL, 0x126661bf39f1817dULL,
  0x93802560ef38c4a5ULL, 0x0b67b58c9bdac314ULL, 0x00000000000001f3ULL };

static void fe_dbl(uint64_t *r, const uint64_t *a){ fe_add(r,a,a); }
static void fe_neg(uint64_t *r, const uint64_t *a)
{ uint64_t z[L_]; memset(z,0,sizeof z); fe_sub(r,z,a); }

typedef struct { uint64_t X[L_], N[L_], Z[L_], L[L_]; } pt_t;
typedef struct { uint64_t x[L_], n[L_]; } aff_t;

void pt_dbl(pt_t *o, const pt_t *P);

/* dbl-tangent-4m3s, taken verbatim from the formula catalogue and verified
 * against the group law on ck521r1 (60 random points at random scale, with
 * the invariant L = 3X^2 + a Z^4 preserved). Returns -2P. */
void pt_dbl(pt_t *o, const pt_t *P)
{
    uint64_t g[L_], v[L_], A[L_], D[L_], E[L_], t1[L_], t2[L_], t3[L_];
    FE_SQR(g, P->N);
    FE_MUL(v, P->X, g);
    FE_SQR(A, P->L);
    fe_dbl(t1, v); fe_add(t1, t1, v);
    fe_sub(D, A, t1);
    FE_SQR(E, D);
    fe_dbl(t1, v); fe_sub(t2, A, t1);            /* X' */
    fe_sub(t1, P->L, D);
    fe_sub(t3, t1, g);
    fe_add(t1, t1, g);
    FE_MUL(t1, t3, t1);
    fe_add(t3, A, E); fe_sub(t3, t3, t1);        /* N' */
    FE_MUL(t1, P->L, t3);
    fe_add(o->L, E, t1);
    FE_MUL(o->Z, P->N, P->Z);
    memcpy(o->X, t2, sizeof t2);
    memcpy(o->N, t3, sizeof t3);
}

/* Watchdog. Must always remain zero: if it fires, a precondition is
 * violated (the point is not of order n, the scalar is outside [1, n-1],
 * or the digit layout was changed). No fallback, no run-time branch. */
int pt_exceptions = 0;

int fe_is_zero_(const uint64_t *a)
{ uint64_t acc = 0; for (int i=0;i<L_;i++) acc |= a[i]; return acc == 0; }

/* madd-tangent-10m3s: jacN (X,N,Z) plus affine (x,n) -> jacL, producing L'
 * along the way. Verified against the group law on 60 random pairs. */
void pt_madd(pt_t *o, const pt_t *R, const aff_t *T)
{
    uint64_t zz[L_], h[L_], r[L_], I[L_], J[L_], V[L_], D[L_], t1[L_], t2[L_];
    FE_SQR(zz, R->Z);
    FE_MUL(h, T->x, zz); fe_sub(h, h, R->X);
    FE_MUL(r, T->n, R->Z); FE_MUL(r, r, zz); fe_sub(r, r, R->N);

    /* No case distinction is needed here; see the header comment. The
     * counter is only a watchdog: if it ever fires, one of the
     * preconditions does not hold. */
    if (fe_is_zero_(h)) { pt_exceptions++; }

    fe_dbl(t1, h); FE_SQR(I, t1);
    FE_MUL(J, h, I);
    FE_MUL(V, R->X, I);
    FE_SQR(t1, r); fe_sub(t1, t1, J); fe_dbl(t2, V); fe_sub(t1, t1, t2);
    fe_sub(D, V, t1);
    FE_MUL(t2, r, D);
    FE_MUL(o->N, R->N, J);
    fe_sub(o->N, t2, o->N); fe_dbl(o->N, o->N);
    fe_add(t2, D, J); FE_MUL(t2, D, t2);
    FE_MUL(o->L, r, o->N); fe_sub(o->L, t2, o->L);
    FE_MUL(o->Z, R->Z, h); fe_dbl(o->Z, o->Z);
    memcpy(o->X, t1, sizeof t1);
}

/* Plain Jacobian helpers, used only to build the table once. Simplicity
 * matters more than speed here. */
typedef struct { uint64_t X[L_], Y[L_], Z[L_]; } jac_t;

static void jac_dbl(jac_t *o, const jac_t *P)
{
    uint64_t XX[L_],YY[L_],YYYY[L_],ZZ[L_],S[L_],M[L_],T[L_],t1[L_],t2[L_];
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
    uint64_t Z1Z1[L_],Z2Z2[L_],U1[L_],U2[L_],S1[L_],S2[L_];
    uint64_t H[L_],I[L_],J[L_],r[L_],V[L_],t1[L_],t2[L_];
    FE_SQR(Z1Z1,P->Z); FE_SQR(Z2Z2,Q->Z);
    FE_MUL(U1,P->X,Z2Z2); FE_MUL(U2,Q->X,Z1Z1);
    FE_MUL(S1,P->Y,Q->Z); FE_MUL(S1,S1,Z2Z2);
    FE_MUL(S2,Q->Y,P->Z); FE_MUL(S2,S2,Z1Z1);
    fe_sub(H,U2,U1);
    fe_dbl(t1,H); FE_SQR(I,t1); FE_MUL(J,H,I);
    fe_sub(t1,S2,S1); fe_dbl(r,t1);
    FE_MUL(V,U1,I);
    FE_SQR(t1,r); fe_sub(t1,t1,J); fe_dbl(t2,V); fe_sub(t1,t1,t2);
    fe_sub(t2,V,t1); FE_MUL(t2,r,t2);
    FE_MUL(o->Y,S1,J); fe_dbl(o->Y,o->Y); fe_sub(o->Y,t2,o->Y);
    fe_add(t2,P->Z,Q->Z); FE_SQR(t2,t2);
    fe_sub(t2,t2,Z1Z1); fe_sub(t2,t2,Z2Z2);
    FE_MUL(o->Z,t2,H);
    memcpy(o->X,t1,sizeof t1);
}

/* Table 1P, 3P, ..., 15P in affine form; one single inversion for all of
 * them (Montgomery's trick). This inversion is about 925 multiplications
 * and dominates the table build; the tree method over a common
 * denominator would remove it. */
void pt_table(aff_t *tab, const uint64_t *px, const uint64_t *py)
{
    jac_t P, two, cur, pts[TABN];
    memcpy(P.X,px,L_*8); memcpy(P.Y,py,L_*8); memcpy(P.Z,FE_ONE,L_*8);
    jac_dbl(&two,&P);
    pts[0]=P; cur=P;
    for (int i=1;i<TABN;i++){ jac_add(&cur,&cur,&two); pts[i]=cur; }

    uint64_t pre[TABN][L_], acc[L_], inv[L_], zi[L_], zi2[L_], zi3[L_], t[L_];
    memcpy(acc,pts[0].Z,L_*8); memcpy(pre[0],acc,L_*8);
    for (int i=1;i<TABN;i++){ FE_MUL(acc,acc,pts[i].Z); memcpy(pre[i],acc,L_*8); }
    fe_inv(inv,acc);
    for (int i=TABN-1;i>=0;i--){
        if (i){ FE_MUL(zi,inv,pre[i-1]); FE_MUL(inv,inv,pts[i].Z); }
        else  { memcpy(zi,inv,L_*8); }
        FE_SQR(zi2,zi); FE_MUL(zi3,zi2,zi);
        FE_MUL(tab[i].x,pts[i].X,zi2);
        FE_MUL(t,pts[i].Y,zi3);
        fe_dbl(tab[i].n,t);
    }
}

/* Regular signed-digit recoding (Joye/Tunstall): every digit odd, drawn
 * from {+-1, ..., +-15}, never zero. One addition per window, whatever
 * the scalar. */
/* Recoding into signed ODD digits. Fixed length: exactly DIGITS digits for
 * every scalar, so the running time does not depend on the scalar. The
 * identity still holds for small K because the surplus digits -(2^w - 1)
 * sum to zero. */
#define DIGITS ((521 + WBITS) / WBITS)      /* 131 at w = 4 */

int recode(int8_t *digits, const uint64_t *k)
{
    uint64_t t[L_];
    memcpy(t, k, L_*8);
    const uint64_t mask = (1u << (WBITS+1)) - 1;
    for (int m = 0; m < DIGITS - 1; m++) {
        int dd = (int)(t[0] & mask) - (1 << WBITS);
        digits[m] = (int8_t)dd;
        if (dd >= 0) { uint64_t b = (uint64_t)dd;
            for (int j=0;j<L_ && b;j++){ uint64_t o=t[j]; t[j]-=b; b=(t[j]>o); } }
        else { uint64_t c = (uint64_t)(-dd);
            for (int j=0;j<L_ && c;j++){ uint64_t o=t[j]; t[j]+=c; c=(t[j]<o); } }
        for (int j=0;j<L_-1;j++) t[j] = (t[j]>>WBITS) | (t[j+1]<<(64-WBITS));
        t[L_-1] >>= WBITS;
    }
    digits[DIGITS-1] = (int8_t)t[0];
    return DIGITS;
}

void pt_mul(uint64_t *rx, uint64_t *ry, const uint64_t *k,
            const uint64_t *px, const uint64_t *py)
{
    aff_t tab[TABN], sel;
    pt_table(tab, px, py);

    /* Make the scalar odd: K = k for odd k, otherwise K = n - k. */
    uint64_t kk[L_];
    const uint64_t even = (uint64_t)0 - (uint64_t)(((k[0] & 1) ^ 1)); /* ~0 if k is even */
    { uint64_t diff[L_], borrow = 0;
      for (int j=0;j<L_;j++){
          unsigned __int128 d = (unsigned __int128)FE_ORDER[j] - k[j] - borrow;
          diff[j] = (uint64_t)d;
          borrow = (uint64_t)(d >> 127);
      }
      for (int j=0;j<L_;j++) kk[j] = (k[j] & ~even) | (diff[j] & even);
    }

    int8_t digits[DIGITS];
    int m = recode(digits, kk);

    int d = digits[m-1], idx = (d>0?d:-d) >> 1;
    memcpy(sel.x, tab[idx].x, L_*8);
    if (d>0) memcpy(sel.n, tab[idx].n, L_*8); else fe_neg(sel.n, tab[idx].n);

    pt_t R;
    memcpy(R.X, sel.x, L_*8);
    memcpy(R.N, sel.n, L_*8);
    memcpy(R.Z, FE_ONE, L_*8);
    { uint64_t t1[L_], t2[L_];
      FE_SQR(t1,R.X); fe_dbl(t2,t1); fe_add(t2,t2,t1); fe_add(R.L,t2,FE_A); }

    for (int i=m-2;i>=0;i--){
        for (int j=0;j<WBITS;j++) pt_dbl(&R,&R);
        d = digits[i]; idx = (d>0?d:-d) >> 1;
        memcpy(sel.x, tab[idx].x, L_*8);
        if (d>0) memcpy(sel.n, tab[idx].n, L_*8); else fe_neg(sel.n, tab[idx].n);
        pt_madd(&R,&R,&sel);
    }

    uint64_t zi[L_], zi2[L_], zi3[L_], two[L_], twoi[L_], t[L_];
    fe_inv(zi,R.Z);
    FE_SQR(zi2,zi); FE_MUL(zi3,zi2,zi);
    FE_MUL(rx,R.X,zi2);
    FE_MUL(t,R.N,zi3);
    fe_add(two,FE_ONE,FE_ONE); fe_inv(twoi,two);
    FE_MUL(ry,t,twoi);
    { uint64_t neg[L_]; fe_neg(neg, ry);
      for (int j=0;j<L_;j++) ry[j] = (ry[j] & ~even) | (neg[j] & even); }
}
