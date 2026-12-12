/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 Christian Kahlo / VX4.NET */
/* ck521r1 F_p arithmetic, ARM64/AArch64 reference (9 x 64-bit limbs, R = 2^576). */
/* Portable C: the (unsigned __int128) products lower to MUL + UMULH on AArch64, */
/* accumulation to ADDS/ADCS. Montgomery (schoolbook multiply + reduction).       */
/* Build/test on host or target: gcc -O2 -o fp521_arm64 fp521_arm64.c && ./fp521_arm64 */
#include <stdio.h>
#include <stdint.h>
typedef uint64_t u64; typedef unsigned __int128 u128;
#define N 9
static const u64 Q[N]={0x123b0110dfe27093ULL,0xa0c01e36e9ed9561ULL,0x8098cbac3914837dULL,0x3185e6b00df6f5a9ULL,0x87abec58b968f166ULL,0x126661bf39f1817dULL,0x93802560ef38c4a5ULL,0x0b67b58c9bdac314ULL,0x00000000000001f3ULL};
static const u64 QINV=0x019b3c14b70bd265ULL;
static const u64 R2[N]={0xe0d91b7adabfec89ULL,0x3706e1342a7e74e9ULL,0x66ae9bbf679068d2ULL,0x072ba706549f586eULL,0xa3fc7f7ae6de4b0dULL,0x5fd17b7fe6df8538ULL,0xc695a9e347df1ce3ULL,0x37a1786acfc7a1afULL,0x00000000000001b3ULL};
static const u64 ONEm[N]={0x5c3a350d782038b2ULL,0xaa2cb2094812ff67ULL,0x6e5653635ed70fe3ULL,0x3f589882f1b05289ULL,0x69ccf72c2c7bc24bULL,0xb59c038b3266e6a8ULL,0x1b632db7d48f8846ULL,0x5c255d96357d5d41ULL,0x0000000000000085ULL};
static const u64 Ac[N]={0xb14124aa7087407dULL,0x575b8e8003d44e8aULL,0x81b4fc7ef094c2aaULL,0xd25c96a4b5189faaULL,0xa6868e192c1933c4ULL,0x54b0cf0356517000ULL,0x4c7abcf6e4fa0499ULL,0x628fa68412b8610fULL,0x0000000000000096ULL}, Bc[N]={0x000000000000bfdeULL,0x0000000000000000ULL,0x0000000000000000ULL,0x0000000000000000ULL,0x0000000000000000ULL,0x0000000000000000ULL,0x0000000000000000ULL,0x0000000000000000ULL,0x0000000000000000ULL}, GYc[N]={0xea9a75fff5a3f32cULL,0x869501ef8bc66ff8ULL,0x15946b3834d38dfaULL,0xfa973dce277c6979ULL,0xa153c839beadc7d4ULL,0xde75319832d9331dULL,0xc0227cdbe57430f3ULL,0x7ceca85e629ff0f9ULL,0x0000000000000079ULL};
static const u64 ONEn[N]={1,0,0,0,0,0,0,0,0};
static const u64 EXPinv[N]={0x123b0110dfe27091ULL,0xa0c01e36e9ed9561ULL,0x8098cbac3914837dULL,0x3185e6b00df6f5a9ULL,0x87abec58b968f166ULL,0x126661bf39f1817dULL,0x93802560ef38c4a5ULL,0x0b67b58c9bdac314ULL,0x00000000000001f3ULL}, EXPsqrt[N]={0x448ec04437f89c25ULL,0x6830078dba7b6558ULL,0x602632eb0e4520dfULL,0x8c6179ac037dbd6aULL,0x61eafb162e5a3c59ULL,0x4499986fce7c605fULL,0x24e009583bce3129ULL,0xc2d9ed6326f6b0c5ULL,0x000000000000007cULL};
static int geq(const u64*a,const u64*b){for(int i=N-1;i>=0;i--)if(a[i]!=b[i])return a[i]>b[i];return 1;}
static void csub(u64*a){if(geq(a,Q)){u64 br=0;for(int i=0;i<N;i++){u128 d=(u128)a[i]-Q[i]-br;a[i]=(u64)d;br=(d>>127)&1;}}}
static void fadd(u64*r,const u64*a,const u64*b){u64 c=0;for(int i=0;i<N;i++){u128 s=(u128)a[i]+b[i]+c;r[i]=(u64)s;c=(u64)(s>>64);}csub(r);}
static void fsub(u64*r,const u64*a,const u64*b){u64 br=0;for(int i=0;i<N;i++){u128 d=(u128)a[i]-b[i]-br;r[i]=(u64)d;br=(d>>127)&1;}if(br){u64 c=0;for(int i=0;i<N;i++){u128 s=(u128)r[i]+Q[i]+c;r[i]=(u64)s;c=(u64)(s>>64);}}}
static void mmul(u64*r,const u64*a,const u64*b){
  u64 T[2*N+2]={0};
  for(int i=0;i<N;i++){u64 c=0;for(int j=0;j<N;j++){u128 s=(u128)a[i]*b[j]+T[i+j]+c;T[i+j]=(u64)s;c=(u64)(s>>64);}u128 s=(u128)T[i+N]+c;T[i+N]=(u64)s;T[i+N+1]+=(u64)(s>>64);}
  for(int i=0;i<N;i++){u64 m=(u64)((u128)T[i]*QINV);u64 c=0;for(int j=0;j<N;j++){u128 s=(u128)m*Q[j]+T[i+j]+c;T[i+j]=(u64)s;c=(u64)(s>>64);}int k=i+N;while(c){u128 s=(u128)T[k]+c;T[k]=(u64)s;c=(u64)(s>>64);k++;}}
  for(int i=0;i<N;i++) r[i]=T[N+i];
  csub(r);
}
static void cpy(u64*r,const u64*a){for(int i=0;i<N;i++)r[i]=a[i];}
static void toM(u64*r,const u64*a){mmul(r,a,R2);} static void frM(u64*r,const u64*a){mmul(r,a,ONEn);}
static void powm(u64*r,const u64*base,const u64*e){u64 t[N];cpy(t,ONEm);for(int b=520;b>=0;b--){mmul(t,t,t);if((e[b>>6]>>(b&63))&1)mmul(t,t,base);}cpy(r,t);}
static int eq(const u64*a,const u64*b){for(int i=0;i<N;i++)if(a[i]!=b[i])return 0;return 1;}
int main(){
  int ok=1;
  u64 x[N]={0xdeadbeef12345678ULL,7,0,0,0,0,0,0,0},xm[N],xb[N];
  toM(xm,x);frM(xb,xm); ok&=eq(xb,x); printf("toM/frM round-trip:        %s\n",eq(xb,x)?"OK":"FAIL");
  u64 a7[N]={7},a11[N]={11},e77[N]={77},m7[N],m11[N],pr[N],prn[N];
  toM(m7,a7);toM(m11,a11);mmul(pr,m7,m11);frM(prn,pr); ok&=eq(prn,e77); printf("montmul 7*11==77:          %s\n",eq(prn,e77)?"OK":"FAIL");
  u64 one_n[N]={1},qm1[N],qm1m[N],sq[N],sqn[N]; fsub(qm1,Q,one_n); toM(qm1m,qm1);mmul(sq,qm1m,qm1m);frM(sqn,sq); ok&=eq(sqn,one_n); printf("(p-1)^2 == 1:              %s\n",eq(sqn,one_n)?"OK":"FAIL");
  u64 am[N],ainv[N],chk[N]; toM(am,a7); powm(ainv,am,EXPinv); mmul(chk,am,ainv); ok&=eq(chk,ONEm); printf("a * a^(p-2) == 1:          %s\n",eq(chk,ONEm)?"OK":"FAIL");
  u64 Am[N],Bm[N],rhs[N],t1[N]; toM(Am,Ac);toM(Bm,Bc); fadd(t1,ONEm,Am); fadd(rhs,t1,Bm);
  u64 y[N],y2[N]; powm(y,rhs,EXPsqrt); mmul(y2,y,y); ok&=eq(y2,rhs); printf("y^2 == 1+A+B (on curve):   %s\n",eq(y2,rhs)?"OK":"FAIL");
  u64 yn[N],negyn[N],cy[N]; frM(yn,y); fsub(negyn,Q,yn); if(yn[0]&1){cpy(cy,negyn);}else{cpy(cy,yn);} ok&=eq(cy,GYc); printf("canonical even y == Gy:    %s\n",eq(cy,GYc)?"OK":"FAIL");
  printf("\n%s\n", ok?"ALL CHECKS PASSED":"FAILURE"); return ok?0:1;
}
