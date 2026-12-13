#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Christian Kahlo / VX4.NET
# ck521r1 CM-Diskriminante D = 4p - t^2: Stufen 0-2 (+Selbsttest) und 4 (deterministisch).
# Werkzeuge: cypari2/PARI. Referenzlauf: cypari2 2.2.9, PARI 2.19.1, gmpy2 2.3.2.
import argparse, hashlib, json, os, sys, time
from cypari2 import Pari
pari = Pari(size=2**30)

SHA_D = "87d1707a692a04380847ec5450f38888f65a3d5129053c899279fed705a6ac6a"

def load_pn(params):
    j = json.load(open(params))
    return int(j["p"], 16), int(j["n"], 16)

def order_smallest_split(disc, N):
    l = int(pari("my(q=0); forprime(r=2,10^6, if(kronecker(%d,r)==1, q=r; break())); q" % disc))
    o = int(pari("g=qfbprimeform(%d,%d); id=qfbprimeform(%d,1); f=g; o=0; "
                 "for(k=1,%d, if(f==id,o=k;break()); f=qfbcomp(f,g)); o" % (disc, l, disc, N)))
    return l, o  # o==0 => order > N

def self_test():
    ok = True
    for d, h in [(-23,3),(-47,5),(-71,7),(-4000000007,61969)]:
        _, o = order_smallest_split(d, max(2*h, 100))
        hc = int(pari.qfbclassno(d))
        r = (o == h and hc == h); ok &= r
        print("  self-test d=%d: order=%d qfbclassno=%d (soll %d) %s" % (d,o,hc,h,"OK" if r else "FAIL"))
    if not ok: sys.exit("Stufe-2-Selbsttest FEHLGESCHLAGEN")
    print("  Stufe-2-Selbsttest: BESTANDEN")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--params", default="../../params/ck521r1.json")
    ap.add_argument("--trial-bits", type=int, default=32)
    ap.add_argument("--ideal-N", type=int, default=10**7)
    ap.add_argument("--cert", default="cm_cert.json")
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--stage4", action="store_true", help="read cert factors, run Cl(D_K) test if fully factored")
    a = ap.parse_args()

    p, n = load_pn(a.params)
    t = p + 1 - n
    D = 4*p - t*t
    disc = t*t - 4*p            # = -D (Ordnung Z[pi])
    dec = str(D)

    # ---- Stufe 0 ----
    assert D.bit_length()==523 and len(dec)==158 and D%8==3, "B0 Formkontrolle"
    assert hashlib.sha256(dec.encode()).hexdigest()==SHA_D, "B0 SHA-256 mismatch -> ABBRUCH"
    assert pari.issquare(pari(D))==0 and pari.ispower(pari(D))==0, "D Quadrat/Potenz"
    print("Stufe 0: OK (523 bit, 158 Stellen, D mod 8=3, SHA-256 ok, kein Quadrat/Potenz)")

    cert = {}
    if os.path.exists(a.cert):
        cert = json.load(open(a.cert))

    if a.stage4:
        return stage4(cert, disc, D, a)

    if a.self_test:
        self_test()

    # ---- Stufe 1: Probedivision bis L = 2^trial_bits ----
    L = 1 << a.trial_bits
    t0 = time.time()
    sm = int(pari("my(r=0); forprime(l=2,%d, if(%d %% l==0, r=l; break())); r" % (L, D)))
    dt = time.time()-t0
    if sm == 0:
        print("Stufe 1: OK kein Primfaktor < 2^%d => |D_K| > 2^%d  (%.1fs)" % (a.trial_bits, a.trial_bits, dt))
        print("         S2 (Watkins 2004): h(O_K) > 100")
    else:
        print("Stufe 1: Primfaktor %d gefunden (%.1fs) -- Kofaktor weiter zerlegen (cm_ecm.py)" % (sm, dt))

    # ---- Stufe 2: Ideal-Ordnung in Cl(disc=-D) ----
    if a.self_test: pass
    l, o = order_smallest_split(disc, a.ideal_N)
    print("Stufe 2: kleinste split-l (Kronecker(-D,l)=+1) = %d" % l)
    if o == 0:
        print("         Ordnung der Primform > %d  =>  S3 (Beweis): h(Z[pi]) > %d" % (a.ideal_N, a.ideal_N))
    else:
        print("         Ordnung = %d (<= N)" % o)

    cert.update({
        "curve_tag": "ck521r1-20261210T2300Z",
        "p": hex(p), "n": hex(n), "t": str(t), "D": str(D), "D_hex": hex(D),
        "D_bits": D.bit_length(), "D_sha256": SHA_D,
        "trial_bound": hex(L), "trial_bits": a.trial_bits, "stage1_smallest_factor": sm,
        "factors": cert.get("factors", []),
        "cofactor": cert.get("cofactor", str(D)),
        "ideal_l": l, "ideal_N": a.ideal_N,
        "S1": {"claim": "|D_K| > 2^%d" % a.trial_bits, "level": "Beweis" if sm==0 else "offen"},
        "S2": {"claim": "h(O_K) > 100 (Watkins 2004)", "level": "Beweis" if sm==0 else "offen"},
        "S3": {"claim": "h(Z[pi]) > %d" % a.ideal_N, "level": "Beweis" if o==0 else "order=%d"%o},
        "tools": {"cypari2": "2.2.9", "PARI": str(pari.version())},
    })
    json.dump(cert, open(a.cert, "w"), indent=2)
    print("\n%s geschrieben." % a.cert)

def stage4(cert, disc, D, a):
    # nur bei vollstaendiger Faktorisierung: D_K exakt, Ideal-Ordnungstest in Cl(D_K)
    factors = cert.get("factors", [])
    cof = int(cert.get("cofactor", str(D)))
    if cof != 1 and int(pari.isprime(pari(cof))) == 0:
        print("Stufe 4: Kofaktor noch nicht vollstaendig faktorisiert (%d bit) -> Ebene 2, kein S4." % cof.bit_length())
        return
    # squarefree part of D from factor list (exponents) + prime cofactor
    sqfree = 1
    for f in factors:
        pr, e = int(f["prime"]), int(f["exp"])
        if e % 2 == 1: sqfree *= pr
    if cof != 1: sqfree *= cof
    m = sqfree
    D_K = -m if (m % 4 == 3) else -4*m   # fundamental discriminant of Q(sqrt(-m))
    l, o = order_smallest_split(D_K, a.ideal_N)
    print("Stufe 4: D_K = %d (squarefree part), split-l=%d" % (D_K, l))
    if o == 0:
        print("         S4 (Beweis): h(O_K) > %d  (RFC 5639, 2.1 Nr. 3)" % a.ideal_N)
    else:
        print("         h(O_K) order = %d" % o)
    cert["S4"] = {"D_K": D_K, "claim": "h(O_K) > %d" % a.ideal_N, "level": "Beweis" if o==0 else "order=%d"%o}
    json.dump(cert, open(a.cert, "w"), indent=2)

if __name__ == "__main__":
    main()
