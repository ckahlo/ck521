#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "ck521r1_params.h"
#include "ck521r1_ptvectors.h"
/* x86-64 only: cycle-exact via rdtsc. The portable variant is ../common/bench_time.c. */
#define L_ FE_LIMBS
#define WBITS 4
#define TABN (1 << (WBITS-1))
typedef struct { limb_t X[L_], N[L_], Z[L_], L[L_]; } pt_t;
typedef struct { limb_t x[L_], n[L_]; } aff_t;
void fe_to_mont(limb_t*,const limb_t*);
void fe_mul_cios(limb_t*,const limb_t*,const limb_t*);
void fe_inv(limb_t*,const limb_t*);
void pt_dbl(pt_t*,const pt_t*);
void pt_madd(pt_t*,const pt_t*,const aff_t*);
void pt_table(aff_t*,limb_t*,limb_t*,const limb_t*,const limb_t*);
void pt_mul(limb_t*,limb_t*,const limb_t*,const limb_t*,const limb_t*);
int  recode(int8_t*,const limb_t*);
static inline uint64_t rd(void){uint32_t l,h;__asm__ __volatile__("lfence\n\trdtsc":"=a"(l),"=d"(h));return((uint64_t)h<<32)|l;}

#define MIN_OF(reps, inner, body) ({ uint64_t _b = ~(uint64_t)0; \
  for (int _r=0;_r<(reps);_r++){ uint64_t _t=rd(); for(int _j=0;_j<(inner);_j++){ body; } \
  uint64_t _d=rd()-_t; if(_r>=(reps)/10 && _d<_b) _b=_d; } (double)_b/(inner); })

int main(void){
    limb_t pxm[L_], pym[L_], qx[L_], qy[L_];
    fe_to_mont(pxm, KAT[0].px); fe_to_mont(pym, KAT[0].py);

    /* digit statistics on an odd scalar */
    limb_t odd[L_]; memcpy(odd, KAT[KAT_N-1].k, (L_*sizeof(limb_t))); odd[0] |= 1;
    int8_t dg[200]; int m = recode(dg, odd);
    int allodd = 1, mx = 0;
    for (int i=0;i<m;i++){ if(!(dg[i]&1)) allodd=0; int a = dg[i]<0?-dg[i]:dg[i]; if(a>mx) mx=a; }
    printf("Recoding of an odd 521-bit scalar:\n");
    printf("  %d digits, all odd: %s, largest magnitude %d\n", m, allodd?"yes":"no", mx);
    printf("  -> %d additions and %d doublings per scalar multiplication\n\n", m, WBITS*(m-1));

    double M = MIN_OF(300, 300, fe_mul_cios(qx,pxm,pym));
    printf("Baseline: field multiplication M = %.1f cycles\n\n", M);

    aff_t tab[TABN]; limb_t zc_[L_], ai_[L_];
    double t_tab = MIN_OF(300, 20, pt_table(tab,zc_,ai_,pxm,pym));
    double t_inv = MIN_OF(60, 2, fe_inv(qx,pxm));

    pt_t R; memcpy(R.X,tab[0].x,(L_*sizeof(limb_t))); memcpy(R.N,tab[0].n,(L_*sizeof(limb_t))); memcpy(R.Z,FE_ONE,(L_*sizeof(limb_t)));
    
    /* Run pt_mul once so the accumulator starts from a valid L. */
    pt_mul(qx,qy,odd,pxm,pym);
    memcpy(R.X,tab[0].x,(L_*sizeof(limb_t))); memcpy(R.N,tab[0].n,(L_*sizeof(limb_t))); memcpy(R.Z,FE_ONE,(L_*sizeof(limb_t)));
    { limb_t t1[L_]; fe_mul_cios(t1,R.X,R.X);
      limb_t t2[L_]; for(int i=0;i<L_;i++) t2[i]=t1[i];
      /* L = 3X^2 + a  — ueber die Feldaddition der Bibliothek */
      extern void fe_add(limb_t*,const limb_t*,const limb_t*);
      fe_add(t2,t1,t1); fe_add(t2,t2,t1); fe_add(R.L,t2,FE_A); }

    double t_dbl  = MIN_OF(400, 200, pt_dbl(&R,&R));
    memcpy(R.Z,FE_ONE,(L_*sizeof(limb_t)));
    double t_madd = MIN_OF(400, 200, pt_madd(&R,&R,&tab[1]));

    double t_mul = MIN_OF(200, 1, pt_mul(qx,qy,odd,pxm,pym));
    struct timespec s0,s1; const int NR=3000;
    clock_gettime(CLOCK_MONOTONIC,&s0);
    for(int r=0;r<NR;r++) pt_mul(qx,qy,odd,pxm,pym);
    clock_gettime(CLOCK_MONOTONIC,&s1);
    double secs=(s1.tv_sec-s0.tv_sec)+1e-9*(s1.tv_nsec-s0.tv_nsec);

    printf("Building blocks, in cycles and in field multiplications:\n");
    printf("  doubling        %9.0f   = %5.1f M   (formula: 7 M at S=M)\n", t_dbl, t_dbl/M);
    printf("  mixed addition  %9.0f   = %5.1f M   (formula: 13 M at S=M)\n", t_madd, t_madd/M);
    printf("  inversion       %9.0f   = %5.0f M\n", t_inv, t_inv/M);
    printf("  table build     %9.0f   = %5.0f M   (8 points, one inversion)\n", t_tab, t_tab/M);

    double teil = WBITS*(m-1)*t_dbl + m*t_madd + t_tab + t_inv;
    printf("\nComposed from the building blocks: %.0f cycles\n", teil);
    printf("Measured as a whole               : %.0f cycles, %.1f us\n", t_mul, secs*1e6/NR);
    printf("Difference (selection, copying, recoding): %.1f %%\n", 100.0*(t_mul-teil)/t_mul);

    double anteil_dbl = WBITS*(m-1)*t_dbl/t_mul, anteil_madd = m*t_madd/t_mul;
    printf("\nWhere the time goes:\n");
    printf("  doublings      %5.1f %%\n", 100*anteil_dbl);
    printf("  additions      %5.1f %%\n", 100*anteil_madd);
    printf("  table          %5.1f %%\n", 100*t_tab/t_mul);
    printf("  inversion      %5.1f %%\n", 100*t_inv/t_mul);
    double mults = WBITS*(m-1)*7 + m*13 + (t_tab+t_inv)/M;
    printf("\n  field multiplications alone: about %.0f, %.0f cycles, %.0f %% of the total\n",
           mults, mults*M, 100*mults*M/t_mul);
    printf("  throughput: %.0f scalar multiplications per second\n", NR/secs);
    return 0;
}
