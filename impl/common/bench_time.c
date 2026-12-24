/* Portable timing harness: wall-clock ns instead of rdtsc, for aarch64. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "ck521r1_params.h"
#include "ck521r1_ptvectors.h"

#define L_ FE_LIMBS
#define WBITS 4
#define TABN (1 << (WBITS-1))
typedef struct { limb_t X[L_], N[L_], Z[L_], L[L_]; } pt_t;
typedef struct { limb_t x[L_], n[L_]; } aff_t;
void fe_to_mont(limb_t*,const limb_t*);
void fe_add(limb_t*,const limb_t*,const limb_t*);
void fe_sub(limb_t*,const limb_t*,const limb_t*);
void fe_mul(limb_t*,const limb_t*,const limb_t*);
void fe_sqr(limb_t*,const limb_t*);
void fe_mul_cios(limb_t*,const limb_t*,const limb_t*);
void fe_inv(limb_t*,const limb_t*);
void pt_dbl(pt_t*,const pt_t*);
void pt_madd(pt_t*,const pt_t*,const aff_t*);
void pt_table(aff_t*,limb_t*,limb_t*,const limb_t*,const limb_t*);
void pt_mul(limb_t*,limb_t*,const limb_t*,const limb_t*,const limb_t*);
int  recode(int8_t*,const limb_t*);

static double now_ns(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1e9 + t.tv_nsec; }

/* minimum over REPS batches of INNER operations, first tenth discarded */
#define MIN_NS(reps, inner, body) ({ double _b = 1e30; \
  for (int _r=0;_r<(reps);_r++){ double _t=now_ns(); for(int _j=0;_j<(inner);_j++){ body; } \
  double _d=now_ns()-_t; if(_r>=(reps)/10 && _d<_b) _b=_d; } _b/(inner); })

int main(void)
{
    limb_t a[L_], b[L_], r[L_], qx[L_], qy[L_];
    fe_to_mont(a, KAT[0].px); fe_to_mont(b, KAT[0].py);

    double t_add  = MIN_NS(400, 2000, fe_add(r,a,b));
    double t_sub  = MIN_NS(400, 2000, fe_sub(r,a,b));
    double t_sos  = MIN_NS(400,  500, fe_mul(r,a,b));
    double t_cios = MIN_NS(400,  500, fe_mul_cios(r,a,b));
    double t_sqr  = MIN_NS(400,  500, fe_sqr(r,a));
    double t_sqm  = MIN_NS(400,  500, fe_mul_cios(r,a,a));
    double t_inv  = MIN_NS(60,     2, fe_inv(r,a));
    double M = t_cios, S = t_sqr < t_sqm ? t_sqr : t_sqm;

    printf("Field operations, ns per call (minimum of 400 batches)\n");
    printf("  addition            %8.2f   %6.3f M\n", t_add,  t_add/M);
    printf("  subtraction         %8.2f   %6.3f M\n", t_sub,  t_sub/M);
    printf("  multiplication SOS  %8.2f   %6.3f M\n", t_sos,  t_sos/M);
    printf("  multiplication CIOS %8.2f   %6.3f M   <- M\n", t_cios, 1.0);
    printf("  squaring, dedicated %8.2f   %6.3f M\n", t_sqr,  t_sqr/M);
    printf("  squaring as a*a     %8.2f   %6.3f M\n", t_sqm,  t_sqm/M);
    printf("  inversion           %8.0f   %6.0f M\n", t_inv,  t_inv/M);
    printf("  S/M = %.3f  (S = the cheaper of the two)\n\n", S/M);

    /* curve layer */
    aff_t tab[TABN]; limb_t zc_[L_], ai_[L_];
    double t_tab = MIN_NS(200, 20, pt_table(tab,zc_,ai_,a,b));
    pt_mul(qx,qy,KAT[KAT_N-1].k,a,b);            /* prime the accumulator */
    pt_t P; memcpy(P.X,tab[0].x,(L_*sizeof(limb_t))); memcpy(P.N,tab[0].n,(L_*sizeof(limb_t)));
    memcpy(P.Z,FE_ONE,(L_*sizeof(limb_t))); memcpy(P.L,FE_ONE,(L_*sizeof(limb_t)));
    pt_t Q; pt_dbl(&Q,&P);                        /* valid L from a real doubling */
    double t_dbl  = MIN_NS(300, 200, pt_dbl(&Q,&Q));
    double t_madd = MIN_NS(300, 200, pt_madd(&Q,&Q,&tab[0]));
    double t_mul  = MIN_NS(200,   5, pt_mul(qx,qy,KAT[KAT_N-1].k,a,b));

    int8_t dg[200]; limb_t odd[L_];
    memcpy(odd,KAT[KAT_N-1].k,(L_*sizeof(limb_t))); odd[0]|=1;
    int m = recode(dg,odd);

    printf("Curve layer\n");
    printf("  doubling            %8.1f   %6.2f M   (formula 4M+3S = %.1f M at S=M)\n",
           t_dbl, t_dbl/M, 7.0);
    printf("  mixed addition      %8.1f   %6.2f M   (formula 10M+3S = %.1f M at S=M)\n",
           t_madd, t_madd/M, 13.0);
    printf("  table, 8 points     %8.0f   %6.0f M\n", t_tab, t_tab/M);
    printf("  full [k]P           %8.0f ns = %.1f us   %6.0f M\n", t_mul, t_mul/1000.0, t_mul/M);
    printf("  %d digits -> %d additions, %d doublings\n", m, m, WBITS*(m-1));
    printf("  throughput          %8.0f scalar multiplications per second\n", 1e9/t_mul);
    return 0;
}
