/* Differential test: the field arithmetic of this sample against the
 * formally verified fiat-crypto output in ../../reference/fiat/ck521r1_64.c. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "ck521r1_params.h"
#include "../../reference/fiat/ck521r1_64.c"

void fe_add(uint64_t*, const uint64_t*, const uint64_t*);
void fe_sub(uint64_t*, const uint64_t*, const uint64_t*);
void fe_mul(uint64_t*, const uint64_t*, const uint64_t*);
void fe_sqr(uint64_t*, const uint64_t*);
void fe_mul_cios(uint64_t*, const uint64_t*, const uint64_t*);
void fe_to_mont(uint64_t*, const uint64_t*);
void fe_from_mont(uint64_t*, const uint64_t*);

static uint64_t s0 = 0x243f6a8885a308d3ULL, s1 = 0x13198a2e03707344ULL;
static uint64_t rnd(void){ uint64_t x=s0,y=s1; s0=y; x^=x<<23; s1=x^y^(x>>17)^(y>>26); return s1+y; }
static void rnd_fe(uint64_t *a){ do { for(int i=0;i<9;i++) a[i]=rnd(); a[8]&=0x1ff; } while(a[8]>=0x1f3); }

static int cmp(const char *what, const uint64_t *m, const uint64_t *f, int *bad)
{ if (memcmp(m,f,72)) { if(!(*bad)++) printf("  MISMATCH in %s\n", what); return 1; } return 0; }

int main(void)
{
    int bad = 0; const int N = 20000;
    for (int i = 0; i < N; i++) {
        uint64_t a[9], b[9], m[9], f[9], am[9], bm[9], fa[9], fb[9];
        rnd_fe(a); rnd_fe(b);
        fe_to_mont(am, a);  fiat_ck521r1_to_montgomery(fa, a);
        fe_to_mont(bm, b);  fiat_ck521r1_to_montgomery(fb, b);
        cmp("to_montgomery", am, fa, &bad);
        fe_add(m, am, bm);      fiat_ck521r1_add(f, fa, fb);          cmp("add", m, f, &bad);
        fe_sub(m, am, bm);      fiat_ck521r1_sub(f, fa, fb);          cmp("sub", m, f, &bad);
        fe_mul(m, am, bm);      fiat_ck521r1_mul(f, fa, fb);          cmp("mul", m, f, &bad);
        fe_mul_cios(m, am, bm); fiat_ck521r1_mul(f, fa, fb);          cmp("mul_cios", m, f, &bad);
        fe_sqr(m, am);          fiat_ck521r1_square(f, fa);           cmp("sqr", m, f, &bad);
        fe_from_mont(m, am);    fiat_ck521r1_from_montgomery(f, fa);  cmp("from_montgomery", m, f, &bad);
    }
    /* edge cases: 0, 1, p-1, p-2 */
    uint64_t z[9]={0}, one[9]={1}, pm1[9], pm2[9];
    memcpy(pm1, FE_P, 72); pm1[0]--; memcpy(pm2, FE_P, 72); pm2[0]-=2;
    const uint64_t *edge[4] = { z, one, pm1, pm2 };
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) {
        uint64_t m[9], f[9], am[9], bm[9], fa[9], fb[9];
        fe_to_mont(am, edge[i]); fiat_ck521r1_to_montgomery(fa, edge[i]);
        fe_to_mont(bm, edge[j]); fiat_ck521r1_to_montgomery(fb, edge[j]);
        fe_add(m, am, bm); fiat_ck521r1_add(f, fa, fb); cmp("add (edge)", m, f, &bad);
        fe_sub(m, am, bm); fiat_ck521r1_sub(f, fa, fb); cmp("sub (edge)", m, f, &bad);
        fe_mul(m, am, bm); fiat_ck521r1_mul(f, fa, fb); cmp("mul (edge)", m, f, &bad);
        fe_sqr(m, am);     fiat_ck521r1_square(f, fa);  cmp("sqr (edge)", m, f, &bad);
    }
    printf("%d random pairs and 16 edge-case pairs, 7 operations each: %s\n",
           N, bad ? "FAILED" : "every result identical to fiat-crypto");
    return bad != 0;
}
