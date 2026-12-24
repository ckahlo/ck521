#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "ck521r1_params.h"
#include "ck521r1_tv.h"

void fe_add(limb_t *, const limb_t *, const limb_t *);
void fe_sub(limb_t *, const limb_t *, const limb_t *);
void fe_mul(limb_t *, const limb_t *, const limb_t *);
void fe_mul_cios(limb_t *, const limb_t *, const limb_t *);
void fe_sqr(limb_t *, const limb_t *);
void fe_inv(limb_t *, const limb_t *);
void fe_to_mont(limb_t *, const limb_t *);
void fe_from_mont(limb_t *, const limb_t *);
int  fe_eq(const limb_t *, const limb_t *);

static int fails = 0;
static void check(const char *what, int i, const limb_t *got, const limb_t *want)
{
    if (!fe_eq(got, want)) {
        fails++;
        printf("  FAIL %s[%d]\n", what, i);
    }
}

/* Portable timer: wall-clock ns. The figures are therefore ns, not ns;
 * the ratios (S/M, addition/M, inversion in M) are what matters. On x86 the
 * cycle-exact breakdown is ../x86_64/bench.c. */
#include <time.h>
static inline uint64_t rdtsc(void)
{ struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec*1000000000ull + t.tv_nsec; }

#define REPS 400
#define INNER 300

/* The minimum, not the median: interference can only lengthen a
 * measurement, never shorten it. The first tenth of the runs is
 * discarded as warm-up. */
static double bench1n(void (*f)(limb_t *, const limb_t *), limb_t *r,
                      const limb_t *a, int reps, int inner)
{
    uint64_t best = ~(uint64_t)0;
    for (int k = 0; k < reps; k++) {
        uint64_t t0 = rdtsc();
        for (int j = 0; j < inner; j++) f(r, a);
        uint64_t d = rdtsc() - t0;
        if (k >= reps / 10 && d < best) best = d;
    }
    return (double)best / inner;
}

static double bench1(void (*f)(limb_t *, const limb_t *), limb_t *r, const limb_t *a)
{
    return bench1n(f, r, a, REPS, INNER);
}

static double bench2(void (*f)(limb_t *, const limb_t *, const limb_t *),
                     limb_t *r, const limb_t *a, const limb_t *b)
{
    uint64_t best = ~(uint64_t)0;
    for (int k = 0; k < REPS; k++) {
        uint64_t t0 = rdtsc();
        for (int j = 0; j < INNER; j++) f(r, a, b);
        uint64_t d = rdtsc() - t0;
        if (k >= REPS / 10 && d < best) best = d;
    }
    return (double)best / INNER;
}

int main(void)
{
    limb_t xm[TV_N][FE_LIMBS], r[FE_LIMBS], want[FE_LIMBS];

    printf("=== Self-test ===\n");
    for (int i = 0; i < TV_N; i++) {
        fe_to_mont(xm[i], TV_X[i]);
        fe_from_mont(r, xm[i]);
        check("konversion", i, r, TV_X[i]);
    }
    for (int i = 0; i < TV_N; i++) {
        fe_add(r, TV_X[i], TV_X[(i + 1) % TV_N]); check("add", i, r, TV_ADD[i]);
        fe_sub(r, TV_X[i], TV_X[(i + 1) % TV_N]); check("sub", i, r, TV_SUB[i]);
    }
    for (int i = 0; i < TV_N; i++) {
        fe_mul(r, xm[i], xm[(i + 1) % TV_N]);      fe_from_mont(r, r); check("mul(SOS)",  i, r, TV_MUL[i]);
        fe_mul_cios(r, xm[i], xm[(i + 1) % TV_N]); fe_from_mont(r, r); check("mul(CIOS)", i, r, TV_MUL[i]);
        fe_sqr(r, xm[i]);                          fe_from_mont(r, r); check("sqr",       i, r, TV_SQR[i]);
        fe_inv(r, xm[i]);                          fe_from_mont(r, r); check("inv",       i, r, TV_INV[i]);
    }
    {
        limb_t zero[FE_LIMBS] = {0}, one_std[FE_LIMBS] = {1}, pm1[FE_LIMBS], pm1m[FE_LIMBS], inv[FE_LIMBS];
        for (int i = 1; i < FE_LIMBS; i++) one_std[i] = 0;
        memcpy(pm1, FE_P, sizeof(pm1)); pm1[0] -= 1;

        fe_add(r, pm1, one_std);  check("edge: (p-1)+1 = 0", 0, r, zero);
        fe_sub(r, zero, one_std); check("edge: 0-1 = p-1",   0, r, pm1);
        fe_add(r, pm1, pm1);
        memcpy(want, FE_P, sizeof(want)); want[0] -= 2;
        check("edge: 2(p-1) = p-2", 0, r, want);

        fe_to_mont(pm1m, pm1);
        fe_mul(r, pm1m, pm1m);      fe_from_mont(r, r); check("edge: (p-1)^2 = 1",        0, r, one_std);
        fe_mul_cios(r, pm1m, pm1m); fe_from_mont(r, r); check("edge: (p-1)^2 = 1 (CIOS)", 0, r, one_std);
        fe_sqr(r, pm1m);            fe_from_mont(r, r); check("edge: sqr(p-1) = 1",       0, r, one_std);
        fe_inv(inv, xm[0]);
        fe_mul(r, xm[0], inv);      fe_from_mont(r, r); check("edge: a*a^-1 = 1",          0, r, one_std);
    }
    if (fails == 0) printf("  all comparisons pass\n");
    else { printf("  %d mismatches\n", fails); return 1; }

    printf("\n=== ns per operation (minimum of %d runs of %d each) ===\n", REPS, INNER);
    double t_add  = bench2(fe_add, r, xm[0], xm[1]);
    double t_sub  = bench2(fe_sub, r, xm[0], xm[1]);
    double t_sos  = bench2(fe_mul, r, xm[0], xm[1]);
    double t_cios = bench2(fe_mul_cios, r, xm[0], xm[1]);
    double t_sqr  = bench1(fe_sqr, r, xm[0]);
    double t_inv  = bench1n(fe_inv, r, xm[0], 60, 2);
    double t_sqr_as_mul = bench2(fe_mul_cios, r, xm[0], xm[0]);

    printf("  addition        %8.1f\n", t_add);
    printf("  subtraction     %8.1f\n", t_sub);
    printf("  multiplication  %8.1f   (separated reduction)\n", t_sos);
    printf("  multiplication  %8.1f   (CIOS, interleaved)\n", t_cios);
    printf("  squaring        %8.1f   (dedicated symmetric routine)\n", t_sqr);
    printf("  square as a*a   %8.1f   (CIOS)\n", t_sqr_as_mul);
    printf("  inversion       %8.1f\n", t_inv);

    double M = t_cios < t_sos ? t_cios : t_sos;
    double S = t_sqr < t_sqr_as_mul ? t_sqr : t_sqr_as_mul;
    printf("\n  M = %.1f ns, S = %.1f ns (%s)\n", M, S,
           t_sqr < t_sqr_as_mul ? "dedicated routine" : "a*a through CIOS");
    printf("  S/M = %.3f\n", S / M);
    printf("  Addition/M = %.3f\n", t_add / M);
    printf("  inversion = %.0f M\n", t_inv / M);

    double d_tan = 4 * M + 3 * S, d_gen = 2 * M + 8 * S;
    printf("\n  doubling, tangent form (4M+3S): %8.0f ns\n", d_tan);
    printf("  doubling, generic      (2M+8S): %8.0f ns\n", d_gen);
    printf("  saving: %.1f %%\n", 100.0 * (1.0 - d_tan / d_gen));

    /* Projection to the scalar multiplication from the counted
     * operations: fixed base 833 M + 387 S + 1 I. */
    double fixed = 833 * M + 387 * S + t_inv;
    printf("\n  fixed base [k]G (833M + 387S + 1I): %.0f ns\n", fixed);
    return 0;
}
