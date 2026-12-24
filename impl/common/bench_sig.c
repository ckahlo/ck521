#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "ck521r1_params.h"
#include "ck521r1_scalar.h"
#define L_ FE_LIMBS
int ecdsa_sign(limb_t*,limb_t*,const limb_t*,const limb_t*,const limb_t*);
int ecdsa_verify(const limb_t*,const limb_t*,const limb_t*,const limb_t*,const limb_t*);
int ecdh(limb_t*,const limb_t*,const limb_t*,const limb_t*);
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e9+t.tv_nsec;}
int main(void){ limb_t r[L_],s[L_],x[L_]; double t0,b;
  b=1e30; for(int i=0;i<40;i++){t0=now(); ecdsa_sign(r,s,KAT_E,KAT_D,KAT_K); double d=now()-t0; if(d<b)b=d;} printf("  ecdsa_sign   %8.1f us\n",b/1e3);
  b=1e30; for(int i=0;i<40;i++){t0=now(); int ok=ecdsa_verify(KAT_E,KAT_R,KAT_S,KAT_QX,KAT_QY); double d=now()-t0; if(d<b)b=d; if(!ok)printf("VERIFY FAILED\n");} printf("  ecdsa_verify %8.1f us\n",b/1e3);
  b=1e30; for(int i=0;i<40;i++){t0=now(); ecdh(x,KAT_DHA,KAT_DHBX,KAT_DHBY); double d=now()-t0; if(d<b)b=d;} printf("  ecdh         %8.1f us\n",b/1e3);
  return 0; }
