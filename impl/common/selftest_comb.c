/* Fixed-base comb against the variable-base scalar multiplication on G:
 * the 15 scalars of the vectors (1, 2, 3, n-2, n-1 among them) and random ones. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "ck521r1_params.h"
#include "ck521r1_ptvectors.h"
#include "ck521r1_comb.h"
#define L_ FE_LIMBS
#define BYTES (L_*sizeof(limb_t))
void fe_to_mont(limb_t*,const limb_t*); void fe_from_mont(limb_t*,const limb_t*); int fe_eq(const limb_t*,const limb_t*);
void pt_mul(limb_t*,limb_t*,const limb_t*,const limb_t*,const limb_t*);
void pt_mul_fixed(limb_t*,limb_t*,const limb_t*);
static uint64_t s0=0x9e3779b97f4a7c15ULL,s1=0xbf58476d1ce4e5b9ULL;
static uint64_t rnd(void){uint64_t x=s0,y=s1;s0=y;x^=x<<23;s1=x^y^(x>>17)^(y>>26);return s1+y;}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e9+t.tv_nsec;}
int main(void)
{
    limb_t gx[L_], gy[L_]; memcpy(gx, FE_GX, BYTES); memcpy(gy, FE_GY, BYTES);
    int bad = 0, tested = 0;
    for (int i = 0; i < KAT_N; i++) {
        if (!fe_eq(KAT[i].px, (const limb_t*)KAT[0].px)) continue;   /* only vectors on G */
        limb_t ax[L_], ay[L_], bx[L_], by[L_], oa[L_], ob[L_];
        pt_mul(ax, ay, KAT[i].k, gx, gy);
        pt_mul_fixed(bx, by, KAT[i].k);
        fe_from_mont(oa, ax); fe_from_mont(ob, bx);
        if (!fe_eq(oa, ob) || !fe_eq(ay, by) || !fe_eq(oa, KAT[i].qx)) { bad++; printf("  FAIL vector %d\n", i); }
        tested++;
    }
    for (int i = 0; i < 300; i++) {
        limb_t k[L_], ax[L_], ay[L_], bx[L_], by[L_];
        for (int j = 0; j < L_; j++) k[j] = (limb_t)rnd();
        k[L_-1] &= (limb_t)((1u << (521 - (L_-1)*LIMB_BITS)) - 1);
        if (i < 2) { memset(k, 0, BYTES); k[0] = i + 1; }
        /* k below n and nonzero: the top limb mask makes k < 2^521; n > 2^520, so reduce once if needed */
        { int ge = 1, done = 0; for (int j = L_-1; j >= 0 && !done; j--) { if (k[j] < FE_ORDER[j]) { ge = 0; done = 1; } else if (k[j] > FE_ORDER[j]) done = 1; }
          if (ge) k[L_-1] >>= 1; }
        pt_mul(ax, ay, k, gx, gy);
        pt_mul_fixed(bx, by, k);
        if (!fe_eq(ax, bx) || !fe_eq(ay, by)) { bad++; if (bad < 4) printf("  FAIL random %d\n", i); }
        tested++;
    }
    printf("fixed base (%s) against variable base on G: %d scalars, %s\n", COMB_NAME, tested, bad ? "FAILED" : "all agree");

    limb_t k[L_], rx[L_], ry[L_]; memcpy(k, KAT[KAT_N-1].k, BYTES);
    double t0, tf = 1e30, tv = 1e30;
    for (int r = 0; r < 40; r++) { t0 = now(); for (int j = 0; j < 5; j++) pt_mul_fixed(rx, ry, k); double d = (now()-t0)/5; if (d < tf) tf = d; }
    for (int r = 0; r < 40; r++) { t0 = now(); for (int j = 0; j < 5; j++) pt_mul(rx, ry, k, gx, gy); double d = (now()-t0)/5; if (d < tv) tv = d; }
    printf("  [k]G fixed base  %8.1f us\n  [k]P variable    %8.1f us\n  ratio            %8.2f x\n", tf/1e3, tv/1e3, tv/tf);
    return bad != 0;
}
