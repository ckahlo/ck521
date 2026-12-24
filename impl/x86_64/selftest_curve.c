#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "ck521r1_params.h"
#include "ck521r1_ptvectors.h"

#define L_ FE_LIMBS
void fe_to_mont(uint64_t *, const uint64_t *);
void fe_from_mont(uint64_t *, const uint64_t *);
int  fe_eq(const uint64_t *, const uint64_t *);
void pt_mul(uint64_t *, uint64_t *, const uint64_t *, const uint64_t *, const uint64_t *);
int  recode(int8_t *, const uint64_t *);
extern int pt_exceptions;

static inline uint64_t rdtsc(void){uint32_t l,h;__asm__ __volatile__("lfence\n\trdtsc":"=a"(l),"=d"(h));return((uint64_t)h<<32)|l;}

int main(void)
{
    int fails = 0;
    printf("=== Scalar multiplication against %d test vectors ===\n", KAT_N);
    for (int i = 0; i < KAT_N; i++) {
        uint64_t pxm[L_], pym[L_], qx[L_], qy[L_], ox[L_], oy[L_];
        fe_to_mont(pxm, KAT[i].px);
        fe_to_mont(pym, KAT[i].py);
        pt_mul(qx, qy, KAT[i].k, pxm, pym);
        fe_from_mont(ox, qx);
        fe_from_mont(oy, qy);
        if (!fe_eq(ox, KAT[i].qx) || !fe_eq(oy, KAT[i].qy)) {
            fails++;
            printf("  FAIL at vector %d\n", i);
        }
    }
    if (fails) { printf("  %d of %d wrong\n", fails, KAT_N); return 1; }
    printf("  all %d correct (scalars 1, 2, 3, 15, 16, 17, (n-1)/2, n-2, n-1\n", KAT_N);
    printf("  and six random ones, two base points each)\n");
    printf("  exceptional case R = +-T encountered: %d times\n", pt_exceptions);

    /* How many windows and additions does the recoding produce? */
    { /* Recoding as in pt_mul: K = k, or n - k for even k. */
      uint64_t kk[L_]; memcpy(kk, KAT[KAT_N-1].k, L_*8); kk[0] |= 1;
      int8_t dg[200]; int m = recode(dg, kk);
      int odd = 1; for (int i=0;i<m;i++) if ((dg[i] & 1) == 0) odd = 0;
      printf("\n  recoding: %d digits, all odd: %s\n", m, odd ? "yes" : "no");
      printf("  hence %d additions and %d doublings per scalar multiplication\n", m, 4*(m-1));
    }

    /* --- measurement --- */
    uint64_t pxm[L_], pym[L_], qx[L_], qy[L_];
    fe_to_mont(pxm, KAT[0].px);
    fe_to_mont(pym, KAT[0].py);
    const uint64_t *k = KAT[KAT_N-1].k;

    uint64_t best = ~(uint64_t)0;
    for (int r = 0; r < 200; r++) {
        uint64_t t0 = rdtsc();
        pt_mul(qx, qy, k, pxm, pym);
        uint64_t d = rdtsc() - t0;
        if (r >= 20 && d < best) best = d;
    }
    struct timespec s0, s1;
    const int NR = 2000;
    clock_gettime(CLOCK_MONOTONIC, &s0);
    for (int r = 0; r < NR; r++) pt_mul(qx, qy, k, pxm, pym);
    clock_gettime(CLOCK_MONOTONIC, &s1);
    double secs = (s1.tv_sec-s0.tv_sec) + 1e-9*(s1.tv_nsec-s0.tv_nsec);

    printf("\n=== Variable base: a complete [k]P ===\n");
    printf("  best minimum   : %8llu cycles\n", (unsigned long long)best);
    printf("  mean of %d    : %8.0f cycles, %.1f us\n", NR, (double)best, secs*1e6/NR);
    printf("  throughput     : %8.0f operations per second\n", NR/secs);
    return 0;
}
