#!/usr/bin/env python3
"""Generate the headers for one limb width from params/ck521r1.json.

SPDX-License-Identifier: Apache-2.0

    python3 gen_constants.py --bits 64 --out ../x86_64
    python3 gen_constants.py --bits 32 --out ../arm32

Writes into the output directory:
    ck521r1_params.h     limb type, FE_LIMBS, Montgomery constants, curve constants
    ck521r1_scalar.h     constants mod n and the KAT values of the specification
    ck521r1_tv.h         field test values with expected results
    ck521r1_ptvectors.h  scalar-multiplication vectors, 30 of them

Everything is derived here: the Montgomery constants from p and n, the KAT
scalars by the rule the specification states (and compared against
test-vectors/ck521r1-kat.json), the test values from a fixed SHA-512 seed. The
curve is checked on the way: p and n prime, p = n = 3 (mod 4), G on the curve,
n*G = O, n > p.
"""
import argparse, hashlib, json, os, random, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
PARAMS = os.path.join(ROOT, "params", "ck521r1.json")
KATFILE = os.path.join(ROOT, "test-vectors", "ck521r1-kat.json")
LABEL = "minimal-b"
MSG = b"ck521 functional test vector"
SEED = b"ck521r1 implementation test values v1"


def miller_rabin(m, rounds=64):
    if m < 2:
        return False
    for q in (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37):
        if m % q == 0:
            return m == q
    d, s = m - 1, 0
    while d % 2 == 0:
        d //= 2
        s += 1
    rng = random.Random(20261224)
    for _ in range(rounds):
        a = rng.randrange(2, m - 1)
        x = pow(a, d, m)
        if x in (1, m - 1):
            continue
        for _ in range(s - 1):
            x = x * x % m
            if x == m - 1:
                break
        else:
            return False
    return True


def padd(p, A, P, Q):
    if P is None:
        return Q
    if Q is None:
        return P
    x1, y1 = P
    x2, y2 = Q
    if x1 == x2:
        if (y1 + y2) % p == 0:
            return None
        lam = (3 * x1 * x1 + A) * pow(2 * y1, p - 2, p) % p
    else:
        lam = (y2 - y1) * pow(x2 - x1, p - 2, p) % p
    x3 = (lam * lam - x1 - x2) % p
    return (x3, (lam * (x1 - x3) - y1) % p)


def pmul(p, A, k, P):
    """Jacobian double-and-add with one inversion at the end; test-vector speed."""
    if k % (p + 1) == 0 and k == 0:
        return None
    X1, Y1, Z1 = P[0], P[1], 1
    Rx = Ry = Rz = None
    for bit in bin(k)[2:]:
        if Rz is not None:
            # doubling (X1,Y1,Z1) -> (X3,Y3,Z3), general a
            XX = Rx * Rx % p; YY = Ry * Ry % p; YYYY = YY * YY % p; ZZ = Rz * Rz % p
            S = 2 * ((Rx + YY) ** 2 - XX - YYYY) % p
            M = (3 * XX + A * ZZ * ZZ) % p
            T = (M * M - 2 * S) % p
            Y3 = (M * (S - T) - 8 * YYYY) % p
            Z3 = ((Ry + Rz) ** 2 - YY - ZZ) % p
            Rx, Ry, Rz = T, Y3, Z3
        if bit == "1":
            if Rz is None:
                Rx, Ry, Rz = X1, Y1, 1
            elif Rz == 0:
                Rx, Ry, Rz = X1, Y1, 1
            else:
                # mixed addition with (X1, Y1, 1)
                Z1Z1 = Rz * Rz % p
                U2 = X1 * Z1Z1 % p
                S2 = Y1 * Rz * Z1Z1 % p
                H = (U2 - Rx) % p
                r = 2 * (S2 - Ry) % p
                if H == 0:
                    if r == 0:
                        # doubling of the affine point
                        lam = (3 * X1 * X1 + A) * pow(2 * Y1, p - 2, p) % p
                        x3 = (lam * lam - 2 * X1) % p
                        Rx, Ry, Rz = x3, (lam * (X1 - x3) - Y1) % p, 1
                    else:
                        Rx, Ry, Rz = 0, 1, 0
                    continue
                I = (2 * H) ** 2 % p
                J = H * I % p
                V = Rx * I % p
                X3 = (r * r - J - 2 * V) % p
                Y3 = (r * (V - X3) - 2 * Ry * J) % p
                Z3 = ((Rz + H) ** 2 - Z1Z1 - H * H) % p
                Rx, Ry, Rz = X3, Y3, Z3
    if Rz is None or Rz == 0:
        return None
    zi = pow(Rz, p - 2, p)
    return (Rx * zi * zi % p, Ry * zi * zi * zi % p)


def parse_multiple(m):
    """integer multiples only, as the chain layouts use (no denominators)"""
    return int(m)


def write_comb(path, outdir, W, L, p, A, Gx, Gy, n, lit, tom, head):
    """ck521r1_comb.h: the tables of a chain layout in Montgomery affine form
    (x, 2y), and the step list the code follows. Only layouts the layout
    checker accepted on ck521r1 belong here; the file name records which."""
    d = json.load(open(path))
    assert d["recoding"]["kind"] == "odd", "only the odd recoding is implemented"
    digits = d["recoding"]["digits"]
    G = (Gx, Gy)
    # multiples of G by repeated doubling, cached
    cache = {}
    def mul(m):
        if m not in cache:
            cache[m] = pmul(p, A, m % n, G) if m % n else None
        return cache[m]
    tables = []
    for t in d["tables"]:
        top = parse_multiple(t["top"]); low = [parse_multiple(x) for x in t["low"]]
        ents = []
        for i in range(1 << len(low)):
            m = top + sum((l if (i >> j) & 1 else -l) for j, l in enumerate(low))
            P = mul(m)
            assert P is not None
            ents.append(P)
        tables.append(ents)
    # steps: lookups in order, with a doubling flag before the column's first lookup
    looks = []
    pending_dbl = 0
    for st in d["steps"]:
        if st[0] == "dbl": pending_dbl = 1
        elif st[0] == "look":
            tab, top, low = st[1], st[2], st[3]
            looks.append((pending_dbl, tab, -1 if top == "+" else int(top), [int(x) for x in low]))
            pending_dbl = 0
        elif st[0] == "add": pass
        else: raise SystemExit("step kind %r not supported" % st[0])
    maxlow = max(len(l) for _, _, _, l in looks)
    name = os.path.splitext(os.path.basename(path))[0]
    out = [head, "/* fixed-base comb, layout %s: %d tables, %d entries, %d lookups.\n" % (name, len(tables), sum(map(len, tables)), len(looks)),
           " * Accepted by the layout checker of Anthropic crypto-notes note 000002 on\n * ck521r1 with no exceptional scalar (impl/common/layouts/%s.json). */\n" % name,
           "#ifndef CK521R1_COMB_H\n#define CK521R1_COMB_H\n", '#include "ck521r1_params.h"\n\n',
           "#define COMB_NAME \"%s\"\n#define COMB_DIGITS %d\n#define COMB_TABLES %d\n#define COMB_LOOKUPS %d\n#define COMB_MAXLOW %d\n\n"
           % (name, digits, len(tables), len(looks), maxlow),
           "typedef struct { fe_t x, n; } comb_pt_t;           /* affine, Montgomery form, n = 2y */\n",
           "typedef struct { unsigned char dbl, tab, nlow; short top; short low[COMB_MAXLOW]; } comb_look_t;\n\n"]
    offs = [0]
    for ents in tables: offs.append(offs[-1] + len(ents))
    out.append("static const unsigned short COMB_OFFSET[COMB_TABLES + 1] = {%s};\n\n" % ", ".join(map(str, offs)))
    out.append("static const comb_pt_t COMB_TABLE[%d] = {\n" % offs[-1])
    rows = []
    for ents in tables:
        for (x, y) in ents:
            rows.append("  {%s,\n   %s}" % (lit(tom(x)), lit(tom(2 * y % p))))
    out.append(",\n".join(rows)); out.append("\n};\n\n")
    out.append("static const comb_look_t COMB_LOOK[COMB_LOOKUPS] = {\n")
    rows = []
    for dbl, tab, top, low in looks:
        lw = low + [-1] * (maxlow - len(low))
        rows.append("  {%d, %d, %d, %d, {%s}}" % (dbl, tab, len(low), top, ", ".join(map(str, lw))))
    out.append(",\n".join(rows)); out.append("\n};\n\n#endif\n")
    open(os.path.join(outdir, "ck521r1_comb.h"), "w").write("".join(out))
    print("comb %s: %d tables, %d entries (%d bytes at %d-bit limbs), %d lookups" %
          (name, len(tables), offs[-1], offs[-1] * 2 * L * (W // 8), W, len(looks)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bits", type=int, choices=(32, 64), required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--comb", help="layout JSON accepted by the layout checker; writes ck521r1_comb.h")
    args = ap.parse_args()
    W = args.bits
    L = (521 + W - 1) // W            # 9 or 17
    R = 1 << (L * W)                  # 2^576 or 2^544
    suffix = "ULL" if W == 64 else "U"
    ctype = "uint64_t" if W == 64 else "uint32_t"
    dtype = "__uint128_t" if W == 64 else "uint64_t"
    hexw = W // 4

    def limbs(x):
        return [(x >> (i * W)) & ((1 << W) - 1) for i in range(L)]

    def lit(x):
        return "{" + ", ".join("0x%0*x%s" % (hexw, v, suffix) for v in limbs(x)) + "}"

    with open(PARAMS) as f:
        j = json.load(f)
    g = lambda k: int(j[k], 16) if isinstance(j[k], str) else j[k]
    p, A, B, Gx, Gy, n = (g(k) for k in ("p", "a", "b", "gx", "gy", "n"))

    assert p.bit_length() == 521 and n.bit_length() == 521
    assert miller_rabin(p) and miller_rabin(n), "p or n is not prime"
    assert p % 4 == 3 and n % 4 == 3
    assert (Gy * Gy - (Gx ** 3 + A * Gx + B)) % p == 0, "G is not on the curve"
    assert pmul(p, A, n, (Gx, Gy)) is None, "n*G is not the point at infinity"
    assert p < n, "this code assumes n > p (r mod n is then a no-op)"

    qinv = (-pow(p, -1, 1 << W)) % (1 << W)
    ninv = (-pow(n, -1, 1 << W)) % (1 << W)
    spare_p = W - (p >> ((L - 1) * W)).bit_length()
    spare_n = W - (n >> ((L - 1) * W)).bit_length()
    assert spare_p >= 2 and spare_n >= 2, "the no-carry shortcut does not apply"

    tom = lambda x: x * R % p
    head = "/* ck521r1 -- generated by impl/common/gen_constants.py --bits %d; do not edit. */\n" % W
    out = [head,
           "#ifndef CK521R1_PARAMS_H\n#define CK521R1_PARAMS_H\n#include <stdint.h>\n\n",
           "#define LIMB_BITS %d\n#define FE_LIMBS %d\n" % (W, L),
           "#define QINV_NEG 0x%0*x%s\n" % (hexw, qinv, suffix),
           "#define LIMB_C(x) x##%s\n\n" % suffix,
           "typedef %s limb_t;\ntypedef %s dlimb_t;\ntypedef limb_t fe_t[FE_LIMBS];\n\n" % (ctype, dtype)]
    # signed-limb form of p for the safegcd inversion: SB = W - 2 bits per limb
    SB = W - 2
    SL = (523 + SB - 1) // SB
    pinv_sb = pow(p, -1, 1 << SB)
    out.append("/* for the safegcd inversion: p in %d limbs of %d bits, and p^-1 mod 2^%d */\n" % (SL, SB, SB))
    out.append("#define SG_BITS %d\n#define SG_LIMBS %d\n#define SG_PINV 0x%0*x%s\n" % (SB, SL, hexw, pinv_sb, suffix))
    out.append("static const limb_t SG_P[SG_LIMBS] = {%s};\n\n" % ", ".join("0x%0*x%s" % (hexw, (p >> (i * SB)) & ((1 << SB) - 1), suffix) for i in range(SL)))
    for nm, v in (("FE_P", p), ("FE_4P", 4 * p), ("FE_32P", 32 * p), ("FE_ONE", tom(1)), ("FE_R2", R * R % p),
                  ("FE_A", tom(A)), ("FE_B", tom(B)),
                  ("FE_GX", tom(Gx)), ("FE_GY", tom(Gy)),
                  ("FE_ORDER", n)):
        out.append("static const fe_t %s = %s;\n" % (nm, lit(v)))
    out.append("\n#endif\n")
    os.makedirs(args.out, exist_ok=True)
    open(os.path.join(args.out, "ck521r1_params.h"), "w").write("".join(out))

    # --- KAT scalars by the rule of the specification ---
    def scalar(role):
        h = hashlib.sha512(b"CK-KAT/" + role.encode() + b"/" + LABEL.encode()).digest()
        return int.from_bytes(h, "big") % (n - 1) + 1

    d, k = scalar("d"), scalar("k")
    ap_, bp_ = scalar("ecdh-a"), scalar("ecdh-b")
    e = int.from_bytes(hashlib.sha512(MSG).digest(), "big")
    G = (Gx, Gy)
    Q = pmul(p, A, d, G)
    Rp = pmul(p, A, k, G)
    r = Rp[0] % n
    s = pow(k, -1, n) * (e + r * d) % n
    Pa = pmul(p, A, ap_, G)
    Pb = pmul(p, A, bp_, G)
    dh = pmul(p, A, ap_, Pb)
    assert dh == pmul(p, A, bp_, Pa)

    if os.path.exists(KATFILE):
        with open(KATFILE) as f:
            kat = json.load(f)
        h = lambda key: int(kat[key], 16)
        for name, got, want in (("ecdsa_d", d, h("ecdsa_d")), ("ecdsa_k", k, h("ecdsa_k")),
                                ("ecdsa_Qx", Q[0], h("ecdsa_Qx")), ("ecdsa_Qy", Q[1], h("ecdsa_Qy")),
                                ("ecdsa_r", r, h("ecdsa_r")), ("ecdsa_s", s, h("ecdsa_s")),
                                ("ecdh_shared_x", dh[0], h("ecdh_shared_x"))):
            if got != want:
                sys.exit("derived %s does not match the KAT file" % name)
        print("all KAT values re-derived and matched")

    out = [head, "#ifndef CK521R1_SCALAR_H\n#define CK521R1_SCALAR_H\n",
           '#include "ck521r1_params.h"\n\n',
           "/* n > p, so an x-coordinate is always smaller than n. */\n",
           "#define SC_NINV 0x%0*x%s\n" % (hexw, ninv, suffix),
           "/* for the safegcd inversion mod n */\n#define SG_NINV 0x%0*x%s\n" % (hexw, pow(n, -1, 1 << SB), suffix),
           "static const limb_t SG_N[SG_LIMBS] = {%s};\n\n" % ", ".join("0x%0*x%s" % (hexw, (n >> (i * SB)) & ((1 << SB) - 1), suffix) for i in range(SL))]
    for nm, v in (("SC_N", n), ("SC_R2", R * R % n), ("SC_ONE", R % n),
                  ("KAT_D", d), ("KAT_K", k), ("KAT_E", e),
                  ("KAT_QX", Q[0]), ("KAT_QY", Q[1]), ("KAT_R", r), ("KAT_S", s),
                  ("KAT_DHA", ap_), ("KAT_DHB", bp_),
                  ("KAT_DHAX", Pa[0]), ("KAT_DHAY", Pa[1]),
                  ("KAT_DHBX", Pb[0]), ("KAT_DHBY", Pb[1]), ("KAT_DHX", dh[0])):
        out.append("static const fe_t %s = %s;\n" % (nm, lit(v)))
    out.append("\n#endif\n")
    open(os.path.join(args.out, "ck521r1_scalar.h"), "w").write("".join(out))

    # --- field test values from a fixed seed ---
    def draw(tag, i):
        h = hashlib.sha512(SEED + b"/" + tag + b"/" + str(i).encode()).digest()
        return int.from_bytes(h, "big") % p

    TVN = 8
    X = [draw(b"x", i) for i in range(TVN)]
    out = [head, "#ifndef CK521R1_TV_H\n#define CK521R1_TV_H\n",
           '#include "ck521r1_params.h"\n\n#define TV_N %d\n\n' % TVN]
    def table(nm, vals):
        out.append("static const fe_t %s[TV_N] = {\n" % nm)
        out.append(",\n".join("  " + lit(v) for v in vals))
        out.append("\n};\n\n")
    table("TV_X", X)
    table("TV_ADD", [(X[i] + X[(i + 1) % TVN]) % p for i in range(TVN)])
    table("TV_SUB", [(X[i] - X[(i + 1) % TVN]) % p for i in range(TVN)])
    table("TV_MUL", [(X[i] * X[(i + 1) % TVN]) % p for i in range(TVN)])
    table("TV_SQR", [(X[i] * X[i]) % p for i in range(TVN)])
    table("TV_INV", [pow(X[i], p - 2, p) for i in range(TVN)])
    out.append("#endif\n")
    open(os.path.join(args.out, "ck521r1_tv.h"), "w").write("".join(out))

    # --- scalar-multiplication vectors: 15 scalars on two base points ---
    scalars = [1, 2, 3, 15, 16, 17, (n - 1) // 2, n - 2, n - 1]
    scalars += [draw(b"k", i) % (n - 1) + 1 for i in range(6)]
    bases = [G, Q]                       # the generator and the KAT public key
    out = [head, "#ifndef CK521R1_PTVECTORS_H\n#define CK521R1_PTVECTORS_H\n",
           '#include "ck521r1_params.h"\n\n#define KAT_N %d\n\n' % (2 * len(scalars)),
           "typedef struct { fe_t k, px, py, qx, qy; } kat_t;\n\n",
           "static const kat_t KAT[KAT_N] = {\n"]
    rows = []
    for P in bases:
        for kk in scalars:
            Qk = pmul(p, A, kk, P)
            rows.append("  {%s,\n   %s,\n   %s,\n   %s,\n   %s}" %
                        (lit(kk), lit(P[0]), lit(P[1]), lit(Qk[0]), lit(Qk[1])))
    out.append(",\n".join(rows))
    out.append("\n};\n\n#endif\n")
    open(os.path.join(args.out, "ck521r1_ptvectors.h"), "w").write("".join(out))

    if args.comb:
        write_comb(args.comb, args.out, W, L, p, A, Gx, Gy, n, lit, tom, head)

    print("%d-bit limbs: %d limbs, R = 2^%d, spare bits in the top limb: p %d, n %d"
          % (W, L, L * W, spare_p, spare_n))
    print("-p^-1 mod 2^%d = 0x%0*x, -n^-1 = 0x%0*x" % (W, hexw, qinv, hexw, ninv))
    print("wrote ck521r1_params.h, ck521r1_scalar.h, ck521r1_tv.h, ck521r1_ptvectors.h to %s" % args.out)


if __name__ == "__main__":
    main()
