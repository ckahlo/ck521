/* ck521r1 -- checks this implementation against the repository's own
 * vectors in ../../test-vectors/ck521r1-kat.json.
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * impl/README.md requires that every implementation reproduce the base
 * point G from (p, A, B) and pass these vectors. Covered here: the key
 * pair, ECDSA signing with the given nonce, verification, eight negative
 * cases, four range-check isolating negative cases,
 * cases, and ECDH from both sides. The two ECDH private scalars are not
 * listed in the JSON file but are derived by the rule the specification
 * states, which also reproduces d and k.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "ck521r1_params.h"
#include "ck521r1_scalar.h"
#define L_ FE_LIMBS
void fe_to_mont(limb_t*,const limb_t*);
void fe_from_mont(limb_t*,const limb_t*);
void fe_mul_cios(limb_t*,const limb_t*,const limb_t*);
void fe_add(limb_t*,const limb_t*,const limb_t*);
int  fe_eq(const limb_t*,const limb_t*);
void pt_mul(limb_t*,limb_t*,const limb_t*,const limb_t*,const limb_t*);
int  ecdsa_sign(limb_t*,limb_t*,const limb_t*,const limb_t*,const limb_t*);
int  ecdsa_verify(const limb_t*,const limb_t*,const limb_t*,const limb_t*,const limb_t*);
int  ecdh(limb_t*,const limb_t*,const limb_t*,const limb_t*);
extern int pt_exceptions;

static int fails = 0;
static void t(const char *what, int ok)
{ printf("  %-52s %s\n", what, ok ? "pass" : "FAIL"); if (!ok) fails++; }

static void mulG(limb_t *x, limb_t *y, const limb_t *k)
{
    limb_t gx[L_], gy[L_], rx[L_], ry[L_];
    memcpy(gx, FE_GX, (L_*sizeof(limb_t))); memcpy(gy, FE_GY, (L_*sizeof(limb_t)));
    pt_mul(rx, ry, k, gx, gy);
    fe_from_mont(x, rx); fe_from_mont(y, ry);
}

int main(void)
{
    limb_t x[L_], y[L_], rr[L_], ss[L_], s1[L_], s2[L_];

    printf("=== Curve equation ===\n");
    { limb_t l[L_], r[L_], tt[L_];
      fe_mul_cios(l, FE_GY, FE_GY);
      fe_mul_cios(tt, FE_GX, FE_GX); fe_mul_cios(r, tt, FE_GX);
      fe_mul_cios(tt, FE_A, FE_GX); fe_add(r, r, tt); fe_add(r, r, FE_B);
      t("G satisfies y^2 = x^3 + A x + B", fe_eq(l, r)); }

    printf("\n=== Key pair ===\n");
    mulG(x, y, KAT_D);
    t("[d]G equals ecdsa_Qx", fe_eq(x, KAT_QX));
    t("[d]G equals ecdsa_Qy", fe_eq(y, KAT_QY));

    printf("\n=== ECDSA, signing with the given nonce ===\n");
    t("ecdsa_sign returns a signature", ecdsa_sign(rr, ss, KAT_E, KAT_D, KAT_K));
    t("r equals ecdsa_r", fe_eq(rr, KAT_R));
    t("s equals ecdsa_s", fe_eq(ss, KAT_S));

    printf("\n=== ECDSA, verification ===\n");
    t("the valid signature is accepted",
      ecdsa_verify(KAT_E, KAT_R, KAT_S, KAT_QX, KAT_QY) == 1);

    printf("\n=== Negative cases: each one must be rejected ===\n");
    { limb_t m[L_];
      memcpy(m, KAT_E, (L_*sizeof(limb_t))); m[0] ^= 1;
      t("altered message (one bit of e)",
        ecdsa_verify(m, KAT_R, KAT_S, KAT_QX, KAT_QY) == 0);
      memcpy(m, KAT_R, (L_*sizeof(limb_t))); m[0] ^= 1;
      t("altered r", ecdsa_verify(KAT_E, m, KAT_S, KAT_QX, KAT_QY) == 0);
      memcpy(m, KAT_S, (L_*sizeof(limb_t))); m[0] ^= 1;
      t("altered s", ecdsa_verify(KAT_E, KAT_R, m, KAT_QX, KAT_QY) == 0);
      memcpy(m, KAT_QX, (L_*sizeof(limb_t))); m[0] ^= 1;
      t("wrong public point", ecdsa_verify(KAT_E, KAT_R, KAT_S, m, KAT_QY) == 0);
      limb_t z[L_]; memset(z, 0, sizeof z);
      t("r = 0", ecdsa_verify(KAT_E, z, KAT_S, KAT_QX, KAT_QY) == 0);
      t("s = 0", ecdsa_verify(KAT_E, KAT_R, z, KAT_QX, KAT_QY) == 0);
      t("r = n", ecdsa_verify(KAT_E, SC_N, KAT_S, KAT_QX, KAT_QY) == 0);
      t("s = n", ecdsa_verify(KAT_E, KAT_R, SC_N, KAT_QX, KAT_QY) == 0);
    }

    printf("\n=== Negative cases that isolate the coordinate range check ===\n");
    /* (p + 1, G_y) and (G_x, p + G_y) reduce to G modulo p, so an
     * implementation that reduces instead of rejecting accepts a point that
     * is on the curve. Only the range check x, y < p catches these. */
    { limb_t gx[L_], gy[L_], xb[L_], yb[L_], s[L_]; limb_t c;
      fe_from_mont(gx, FE_GX); fe_from_mont(gy, FE_GY);      /* G in plain form: (1, Y) */
      c = 1; for (int i = 0; i < L_; i++) { limb_t v = FE_P[i] + c; c = (v < c); xb[i] = v; }
      c = 0; for (int i = 0; i < L_; i++) { limb_t v = FE_P[i] + gy[i] + c; c = (v < FE_P[i]) || (c && v == FE_P[i]); yb[i] = v; }
      t("ECDH peer G itself accepted (control)", ecdh(s, KAT_DHA, gx, gy) == 1);
      t("ECDH peer (p + 1, G_y) rejected",   ecdh(s, KAT_DHA, xb, gy) == 0);
      t("ECDSA key (p + 1, G_y) rejected",   ecdsa_verify(KAT_E, KAT_R, KAT_S, xb, gy) == 0);
      t("ECDH peer (G_x, p + G_y) rejected", ecdh(s, KAT_DHA, gx, yb) == 0);
      t("ECDSA key (G_x, p + G_y) rejected", ecdsa_verify(KAT_E, KAT_R, KAT_S, gx, yb) == 0);
    }

    printf("\n=== ECDH ===\n");
    mulG(x, y, KAT_DHA);
    t("[ecdh-a]G equals the derived point A", fe_eq(x, KAT_DHAX) && fe_eq(y, KAT_DHAY));
    mulG(x, y, KAT_DHB);
    t("[ecdh-b]G equals the derived point B", fe_eq(x, KAT_DHBX) && fe_eq(y, KAT_DHBY));
    ecdh(s1, KAT_DHA, KAT_DHBX, KAT_DHBY);
    ecdh(s2, KAT_DHB, KAT_DHAX, KAT_DHAY);
    t("both sides agree on the secret", fe_eq(s1, s2));
    t("equals ecdh_shared_x", fe_eq(s1, KAT_DHX));

    printf("\nWatchdog (exceptional case R = +-T): %d\n", pt_exceptions);
    if (fails) { printf("\n%d checks failed.\n", fails); return 1; }
    printf("\nAll checks against ck521r1-kat.json pass.\n");
    return 0;
}
