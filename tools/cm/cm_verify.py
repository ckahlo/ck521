#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Christian Kahlo / VX4.NET
# ck521r1 B4: prueft cm_cert.json unabhaengig neu. Kein ECM noetig. Laufzeit Minuten.
import argparse, hashlib, json, sys, time
from cypari2 import Pari
pari = Pari(size=2**30)
SHA_D = "87d1707a692a04380847ec5450f38888f65a3d5129053c899279fed705a6ac6a"

def order_smallest_split(disc, N):
    l = int(pari("my(q=0); forprime(r=2,10^6, if(kronecker(%d,r)==1, q=r; break())); q" % disc))
    o = int(pari("g=qfbprimeform(%d,%d); id=qfbprimeform(%d,1); f=g; o=0; "
                 "for(k=1,%d, if(f==id,o=k;break()); f=qfbcomp(f,g)); o" % (disc, l, disc, N)))
    return l, o

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--params", default="../../params/ck521r1.json")
    ap.add_argument("--cert", default="cm_cert.json")
    ap.add_argument("--recheck-trial", action="store_true")
    a = ap.parse_args(); ok = True
    j = json.load(open(a.params)); p = int(j["p"],16); n = int(j["n"],16)
    cert = json.load(open(a.cert))
    t = p+1-n; D = 4*p - t*t; disc = t*t - 4*p

    # 1. D aus p,n neu bilden + Pruefsumme
    c1 = (str(D)==cert["D"] and hashlib.sha256(str(D).encode()).hexdigest()==SHA_D); ok&=c1
    print("D aus p,n + SHA-256:            %s" % ("OK" if c1 else "FAIL"))

    # 2. Produkt der Faktoren * Kofaktor == D
    prod = 1
    for f in cert.get("factors", []):
        prod *= int(f["prime"])**int(f["exp"])
    prod *= int(cert.get("cofactor", str(D)))
    c2 = (prod == D); ok&=c2
    print("prod(Faktoren^Exp)*Kofaktor==D: %s" % ("OK" if c2 else "FAIL"))

    # 3. Primbeweise wiederholen (Faktoren + Kofaktor falls prim markiert)
    c3 = True
    for f in cert.get("factors", []):
        if not int(pari.isprime(pari(int(f["prime"])))): c3=False
    cof = int(cert.get("cofactor", str(D)))
    if cert.get("cofactor_prime") and cof>1:
        if not int(pari.isprime(pari(cof))): c3=False
    ok&=c3
    print("Primbeweise (APR-CL) wiederholt: %s" % ("OK" if c3 else "FAIL"))

    # 4. Ideal-Ordnungstest Stufe 2 (und 4 falls D_K vorhanden)
    l,o = order_smallest_split(disc, cert.get("ideal_N",10**7))
    c4 = (l==cert.get("ideal_l") and (o==0))  # order > N reproduziert
    ok&=c4
    print("Stufe-2 Ideal-Ordnung > N:       %s (l=%d)" % ("OK" if c4 else "FAIL", l))
    if "S4" in cert:
        D_K = int(cert["S4"]["D_K"]); l4,o4 = order_smallest_split(D_K, cert.get("ideal_N",10**7))
        c4b = (o4==0); ok&=c4b
        print("Stufe-4 Ideal-Ordnung > N:       %s (D_K=%d)" % ("OK" if c4b else "FAIL", D_K))

    # 5. Probedivision optional neu
    if a.recheck_trial:
        L = int(cert.get("trial_bound","0x100000000"),16)
        t0=time.time(); sm=int(pari("my(r=0); forprime(l=2,%d, if(%d %% l==0,r=l;break())); r"%(L,D)))
        dt=time.time()-t0; c5=(sm==cert.get("stage1_smallest_factor",0)); ok&=c5
        print("Probedivision bis 2^? neu:       %s (kleinster=%d, %.1fs)" % ("OK" if c5 else "FAIL", sm, dt))

    print("\nZERTIFIKAT:", "KONSISTENT" if ok else "INKONSISTENT")
    sys.exit(0 if ok else 1)

if __name__ == "__main__":
    main()
