/* Differential test of fp521.c against fiat-crypto's verified output for the
 * same limb width: ../../reference/fiat/ck521r1_64.c or ck521r1_32.c. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "ck521r1_params.h"
#if LIMB_BITS == 64
#  include "../../reference/fiat/ck521r1_64.c"
#else
#  include "../../reference/fiat/ck521r1_32.c"
#endif

void fe_add(limb_t*, const limb_t*, const limb_t*);
void fe_sub(limb_t*, const limb_t*, const limb_t*);
void fe_add_lazy(limb_t*, const limb_t*, const limb_t*);
void fe_sub_lazy4(limb_t*, const limb_t*, const limb_t*);
void fe_sub_lazy32(limb_t*, const limb_t*, const limb_t*);
void fe_reduce(limb_t*, const limb_t*);
void fe_mul(limb_t*, const limb_t*, const limb_t*);
void fe_sqr(limb_t*, const limb_t*);
void fe_mul_cios(limb_t*, const limb_t*, const limb_t*);
void fe_to_mont(limb_t*, const limb_t*);
void fe_from_mont(limb_t*, const limb_t*);

#define L_ FE_LIMBS
#define BYTES (L_ * sizeof(limb_t))

static uint64_t s0 = 0x243f6a8885a308d3ULL, s1 = 0x13198a2e03707344ULL;
static uint64_t rnd(void){ uint64_t x=s0,y=s1; s0=y; x^=x<<23; s1=x^y^(x>>17)^(y>>26); return s1+y; }
static void rnd_fe(limb_t *a){
    for (;;) {
        for (int i=0;i<L_;i++) a[i]=(limb_t)rnd();
        a[L_-1] &= (limb_t)((1u << (521 - (L_-1)*LIMB_BITS)) - 1);   /* top limb: 9 bits */
        /* below p? compare from the top */
        int less = 0, done = 0;
        for (int i=L_-1;i>=0 && !done;i--){ if (a[i]<FE_P[i]) {less=1;done=1;} else if (a[i]>FE_P[i]) done=1; }
        if (less) return;
    }
}

static int bad = 0;
static void cmp(const char *what, const limb_t *m, const limb_t *f)
{ if (memcmp(m,f,BYTES)) { if(!bad++) printf("  MISMATCH in %s\n", what); } }

int main(void)
{
    const int N = 20000;
    for (int i = 0; i < N; i++) {
        limb_t a[L_], b[L_], m[L_], f[L_], am[L_], bm[L_], fa[L_], fb[L_];
        rnd_fe(a); rnd_fe(b);
        fe_to_mont(am, a);  fiat_ck521r1_to_montgomery(fa, a);
        fe_to_mont(bm, b);  fiat_ck521r1_to_montgomery(fb, b);
        cmp("to_montgomery", am, fa);
        fe_add(m, am, bm);      fiat_ck521r1_add(f, fa, fb);          cmp("add", m, f);
        fe_sub(m, am, bm);      fiat_ck521r1_sub(f, fa, fb);          cmp("sub", m, f);
        fe_mul(m, am, bm);      fiat_ck521r1_mul(f, fa, fb);          cmp("mul", m, f);
        fe_mul_cios(m, am, bm); fiat_ck521r1_mul(f, fa, fb);          cmp("mul_cios", m, f);
        fe_sqr(m, am);          fiat_ck521r1_square(f, fa);           cmp("sqr", m, f);
        fe_from_mont(m, am);    fiat_ck521r1_from_montgomery(f, fa);  cmp("from_montgomery", m, f);
    }
    /* The lazy path: unreduced inputs up to 127 p into add, sub and the
     * CIOS multiplication, every result reduced and compared with fiat on
     * the reduced inputs. k p is added limb-wise with a carry. */
    for (int i = 0; i < N; i++) {
        limb_t a[L_], b[L_], la[L_], lb[L_], ra[L_], rb[L_], m[L_], f[L_];
        rnd_fe(a); rnd_fe(b);
        unsigned ka = (unsigned)rnd() % 128, kb = (unsigned)rnd() % 128;
        limb_t c = 0;
        for (int j = 0; j < L_; j++) { dlimb_t t = (dlimb_t)a[j] + (dlimb_t)ka * FE_P[j] + c; la[j] = (limb_t)t; c = (limb_t)(t >> LIMB_BITS); }
        c = 0;
        for (int j = 0; j < L_; j++) { dlimb_t t = (dlimb_t)b[j] + (dlimb_t)kb * FE_P[j] + c; lb[j] = (limb_t)t; c = (limb_t)(t >> LIMB_BITS); }
        fe_reduce(ra, la); cmp("reduce", ra, a);
        fe_reduce(rb, lb); cmp("reduce", rb, b);
        fe_add_lazy(m, la, lb); fe_reduce(m, m); fiat_ck521r1_add(f, a, b); cmp("add_lazy", m, f);
        if (kb < 4)  { fe_sub_lazy4(m, la, lb);  fe_reduce(m, m); fiat_ck521r1_sub(f, a, b); cmp("sub_lazy4", m, f); }
        if (kb < 32) { fe_sub_lazy32(m, la, lb); fe_reduce(m, m); fiat_ck521r1_sub(f, a, b); cmp("sub_lazy32", m, f); }
        fe_mul_cios(m, la, lb); fiat_ck521r1_mul(f, a, b); cmp("cios on lazy inputs", m, f);
    }
    limb_t z[L_], one[L_], pm1[L_], pm2[L_];
    memset(z,0,BYTES); memset(one,0,BYTES); one[0]=1;
    memcpy(pm1, FE_P, BYTES); pm1[0]--; memcpy(pm2, FE_P, BYTES); pm2[0]-=2;
    const limb_t *edge[4] = { z, one, pm1, pm2 };
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) {
        limb_t m[L_], f[L_], am[L_], bm[L_], fa[L_], fb[L_];
        fe_to_mont(am, edge[i]); fiat_ck521r1_to_montgomery(fa, edge[i]);
        fe_to_mont(bm, edge[j]); fiat_ck521r1_to_montgomery(fb, edge[j]);
        fe_add(m, am, bm); fiat_ck521r1_add(f, fa, fb); cmp("add (edge)", m, f);
        fe_sub(m, am, bm); fiat_ck521r1_sub(f, fa, fb); cmp("sub (edge)", m, f);
        fe_mul(m, am, bm); fiat_ck521r1_mul(f, fa, fb); cmp("mul (edge)", m, f);
        fe_mul_cios(m, am, bm); fiat_ck521r1_mul(f, fa, fb); cmp("cios (edge)", m, f);
        fe_sqr(m, am);     fiat_ck521r1_square(f, fa);  cmp("sqr (edge)", m, f);
    }
    printf("%d-bit limbs: %d random pairs and 16 edge-case pairs, 7 operations each, plus %d pairs of lazy inputs below 128 p: %s\n",
           LIMB_BITS, N, N, bad ? "FAILED" : "every result identical to fiat-crypto");
    return bad != 0;
}
