/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 Christian Kahlo / VX4.NET */
/* ck521r1 F_p arithmetic, ARM32 / ARMv7 reference (17 x 32-bit limbs, R = 2^544). */
/* Portable C; the 32x32+acc inner step is exactly what ARMv7 UMAAL implements    */
/* (umull/umaal in asm). Montgomery (schoolbook multiply + reduction).            */
/* Build/test on host or target: gcc -O2 -o fp521_arm32 fp521_arm32.c && ./fp521_arm32 */
#include <stdio.h>
#include <stdint.h>
typedef uint32_t u32; typedef uint64_t u64;
#define N 17
static const u32 Q[N]={0xdfe27093U,0x123b0110U,0xe9ed9561U,0xa0c01e36U,0x3914837dU,0x8098cbacU,0x0df6f5a9U,0x3185e6b0U,0xb968f166U,0x87abec58U,0x39f1817dU,0x126661bfU,0xef38c4a5U,0x93802560U,0x9bdac314U,0x0b67b58cU,0x000001f3U};
static const u32 QINV=0xb70bd265U;
static const u32 R2[N]={0xb0e4e175U,0xe235c204U,0xa6cb52d1U,0x3344ae9eU,0x2bc5e3dcU,0xf765ae4eU,0x43606737U,0x563120a5U,0x4f03eff7U,0xd6b278deU,0x5454026dU,0x2a2c1ffdU,0x6fefe703U,0x80cd8f9dU,0xcef30fd5U,0x4cce4831U,0x0000013aU};
static const u32 ONEm[N]={0x7094473cU,0x4e615013U,0x49da36bfU,0xff246799U,0xcad027caU,0x6ef8c881U,0xcda5d8bcU,0xca0d77ddU,0x48dfbbf4U,0xd561e84cU,0x73065d39U,0xd30c6c60U,0x766696ceU,0xb9536c32U,0x6300dc5aU,0x37373aa9U,0x000000fbU};
static const u32 Ac[N]={0x7087407dU,0xb14124aaU,0x03d44e8aU,0x575b8e80U,0xf094c2aaU,0x81b4fc7eU,0xb5189faaU,0xd25c96a4U,0x2c1933c4U,0xa6868e19U,0x56517000U,0x54b0cf03U,0xe4fa0499U,0x4c7abcf6U,0x12b8610fU,0x628fa684U,0x00000096U};
static const u32 Bc[N]={0x0000bfdeU,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U,0x00000000U};
static const u32 GYc[N]={0xf5a3f32cU,0xea9a75ffU,0x8bc66ff8U,0x869501efU,0x34d38dfaU,0x15946b38U,0x277c6979U,0xfa973dceU,0xbeadc7d4U,0xa153c839U,0x32d9331dU,0xde753198U,0xe57430f3U,0xc0227cdbU,0x629ff0f9U,0x7ceca85eU,0x00000079U};
static const u32 ONEn[N]={1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
static const u32 EXPinv[N]={0xdfe27091U,0x123b0110U,0xe9ed9561U,0xa0c01e36U,0x3914837dU,0x8098cbacU,0x0df6f5a9U,0x3185e6b0U,0xb968f166U,0x87abec58U,0x39f1817dU,0x126661bfU,0xef38c4a5U,0x93802560U,0x9bdac314U,0x0b67b58cU,0x000001f3U};
static const u32 EXPsqrt[N]={0x37f89c25U,0x448ec044U,0xba7b6558U,0x6830078dU,0x0e4520dfU,0x602632ebU,0x037dbd6aU,0x8c6179acU,0x2e5a3c59U,0x61eafb16U,0xce7c605fU,0x4499986fU,0x3bce3129U,0x24e00958U,0x26f6b0c5U,0xc2d9ed63U,0x0000007cU};
static int geq(const u32*a,const u32*b){for(int i=N-1;i>=0;i--)if(a[i]!=b[i])return a[i]>b[i];return 1;}
static void csub(u32*a){if(geq(a,Q)){u64 br=0;for(int i=0;i<N;i++){u64 d=(u64)a[i]-Q[i]-br;a[i]=(u32)d;br=(d>>63)&1;}}}
static void fadd(u32*r,const u32*a,const u32*b){u64 c=0;for(int i=0;i<N;i++){u64 s=(u64)a[i]+b[i]+c;r[i]=(u32)s;c=s>>32;}csub(r);}
static void fsub(u32*r,const u32*a,const u32*b){u64 br=0;for(int i=0;i<N;i++){u64 d=(u64)a[i]-b[i]-br;r[i]=(u32)d;br=(d>>63)&1;}if(br){u64 c=0;for(int i=0;i<N;i++){u64 s=(u64)r[i]+Q[i]+c;r[i]=(u32)s;c=s>>32;}}}
static void mmul(u32*r,const u32*a,const u32*b){
  u32 T[2*N+2]={0};
  for(int i=0;i<N;i++){u32 c=0;for(int j=0;j<N;j++){u64 s=(u64)a[i]*b[j]+T[i+j]+c;T[i+j]=(u32)s;c=(u32)(s>>32);}u64 s=(u64)T[i+N]+c;T[i+N]=(u32)s;T[i+N+1]+=(u32)(s>>32);}
  for(int i=0;i<N;i++){u32 m=(u32)((u64)T[i]*QINV);u32 c=0;for(int j=0;j<N;j++){u64 s=(u64)m*Q[j]+T[i+j]+c;T[i+j]=(u32)s;c=(u32)(s>>32);}int k=i+N;while(c){u64 s=(u64)T[k]+c;T[k]=(u32)s;c=(u32)(s>>32);k++;}}
  for(int i=0;i<N;i++) r[i]=T[N+i];
  csub(r);
}
static void cpy(u32*r,const u32*a){for(int i=0;i<N;i++)r[i]=a[i];}
static void toM(u32*r,const u32*a){mmul(r,a,R2);} static void frM(u32*r,const u32*a){mmul(r,a,ONEn);}
static void powm(u32*r,const u32*base,const u32*e){u32 t[N];cpy(t,ONEm);for(int b=520;b>=0;b--){mmul(t,t,t);if((e[b>>5]>>(b&31))&1)mmul(t,t,base);}cpy(r,t);}
static int eq(const u32*a,const u32*b){for(int i=0;i<N;i++)if(a[i]!=b[i])return 0;return 1;}
int main(){
  int ok=1;
  u32 x[N]={0x12345678U,7,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},xm[N],xb[N];
  toM(xm,x);frM(xb,xm); ok&=eq(xb,x); printf("toM/frM round-trip:        %s\n",eq(xb,x)?"OK":"FAIL");
  u32 a7[N]={7},a11[N]={11},e77[N]={77},m7[N],m11[N],pr[N],prn[N];
  toM(m7,a7);toM(m11,a11);mmul(pr,m7,m11);frM(prn,pr); ok&=eq(prn,e77); printf("montmul 7*11==77:          %s\n",eq(prn,e77)?"OK":"FAIL");
  u32 one_n[N]={1},qm1[N],qm1m[N],sq[N],sqn[N]; fsub(qm1,Q,one_n); toM(qm1m,qm1);mmul(sq,qm1m,qm1m);frM(sqn,sq); ok&=eq(sqn,one_n); printf("(p-1)^2 == 1:              %s\n",eq(sqn,one_n)?"OK":"FAIL");
  u32 am[N],ainv[N],chk[N]; toM(am,a7); powm(ainv,am,EXPinv); mmul(chk,am,ainv); ok&=eq(chk,ONEm); printf("a * a^(p-2) == 1:          %s\n",eq(chk,ONEm)?"OK":"FAIL");
  u32 Am[N],Bm[N],rhs[N],t1[N]; toM(Am,Ac);toM(Bm,Bc); fadd(t1,ONEm,Am); fadd(rhs,t1,Bm);
  u32 y[N],y2[N]; powm(y,rhs,EXPsqrt); mmul(y2,y,y); ok&=eq(y2,rhs); printf("y^2 == 1+A+B (on curve):   %s\n",eq(y2,rhs)?"OK":"FAIL");
  u32 yn[N],negyn[N],cy[N]; frM(yn,y); fsub(negyn,Q,yn); if(yn[0]&1){cpy(cy,negyn);}else{cpy(cy,yn);} ok&=eq(cy,GYc); printf("canonical even y == Gy:    %s\n",eq(cy,GYc)?"OK":"FAIL");
  printf("\n%s\n", ok?"ALL CHECKS PASSED":"FAILURE"); return ok?0:1;
}
