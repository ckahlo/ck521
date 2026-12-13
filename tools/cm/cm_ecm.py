#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Christian Kahlo / VX4.NET
# ck521r1 Stufe 3: ECM auf den (nach Probedivision verbliebenen) Kofaktor von D = 4p - t^2.
# Treibt das GMP-ECM-Binary `ecm` per subprocess, gestaffelt nach Zimmermann
# ("Optimal parameters for ECM", GMP-ECM 7). Budget in Kernstunden. Log append-only,
# fortsetzbar. Heisse Schleife in `ecm`, nicht in Python.
#
# NICHT im Cloud-Container lauffaehig (kein `ecm`). Nativ: `brew install gmp-ecm`
# (macOS) bzw. Distro-Paket; cypari2/gmpy2 im venv. Parsing der ecm-Ausgabe bitte
# einmal gegen deine ecm-Version pruefen (Formate variieren leicht).
import argparse, json, os, re, subprocess, sys, time, random
from concurrent.futures import ThreadPoolExecutor, as_completed
from cypari2 import Pari
pari = Pari(size=2**30)

STAGES = [  # (name, B1, curves)   Zimmermann / GMP-ECM 7
    ("t30", 250000,   513),
    ("t35", 1000000,  1071),
    ("t40", 3000000,  2753),
    ("t45", 11000000, 5208),
    ("t50", 43000000, 8704),
]
EST_CH = {"t30":1,"t35":2,"t40":15,"t45":95,"t50":580}  # grobe Schaetzung Kernstunden

def run_one_curve(ncof, B1):
    """Eine ECM-Kurve. Rueckgabe: (factor|None, sigma, dauer)."""
    sigma = random.randint(6, 2**31)
    t0 = time.time()
    # -q: quiet; -c 1: eine Kurve; -sigma: reproduzierbar; Zahl ueber stdin
    out = subprocess.run(["ecm", "-q", "-sigma", str(sigma), "-c", "1", str(B1)],
                         input=str(ncof).encode(), stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL).stdout.decode()
    dt = time.time() - t0
    fac = None
    for tok in re.findall(r"\d{2,}", out):
        g = int(tok)
        if 1 < g < ncof and ncof % g == 0:
            fac = g; break
    return fac, sigma, dt

def prove_and_split(fac, log):
    """Faktor per isprime beweisen; zusammengesetzt -> weiter zerlegen (rekursiv via PARI factor)."""
    if int(pari.isprime(pari(fac))):
        return [fac]
    prs = []
    for pe in pari.factor(pari(fac)):  # fallback-Zerlegung kleiner zusammengesetzter Funde
        pass
    F = pari.factor(pari(fac))
    primes = [int(F[0][i]) for i in range(len(F[0]))]
    for pr in primes:
        assert int(pari.isprime(pari(pr))), "Teilfaktor nicht prim"
    log.write(json.dumps({"event":"composite_factor_split","factor":str(fac),"primes":[str(x) for x in primes]})+"\n"); log.flush()
    return primes

def extract_exponent(prime, cof):
    e = 0
    while cof % prime == 0:
        cof //= prime; e += 1
    return e, cof

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cert", default="cm_cert.json")
    ap.add_argument("--log", default="cm_ecm.jsonl")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    ap.add_argument("--max-core-hours", type=float, default=120.0)
    ap.add_argument("--t50", action="store_true", help="auch t50 erlauben")
    a = ap.parse_args()

    if subprocess.run(["which","ecm"], stdout=subprocess.DEVNULL).returncode != 0:
        sys.exit("`ecm` (GMP-ECM) nicht gefunden. Installieren (brew install gmp-ecm) und erneut.")

    cert = json.load(open(a.cert))
    cof = int(cert.get("cofactor", cert["D"]))
    factors = {int(f["prime"]): int(f["exp"]) for f in cert.get("factors", [])}
    log = open(a.log, "a")

    def update_cert():
        cert["factors"] = [{"prime":str(p),"exp":e} for p,e in sorted(factors.items())]
        cert["cofactor"] = str(cof)
        cert["cofactor_bits"] = cof.bit_length()
        cert["cofactor_prime"] = bool(int(pari.isprime(pari(cof)))) if cof>1 else True
        # S1: |D_K| >= 2^trial * prod(primes with odd exp)
        odd = 1
        for p,e in factors.items():
            if e % 2 == 1: odd *= p
        cert["S1"] = {"claim":"|D_K| >= 2^%d * %d" % (cert.get('trial_bits',32) if isinstance(cert.get('trial_bits'),int) else 32, odd),
                      "odd_exp_product":str(odd),"level":"Beweis"}
        json.dump(cert, open(a.cert,"w"), indent=2)

    stages = STAGES if a.t50 else STAGES[:-1]
    spent = 0.0
    for name, B1, curves in stages:
        if cof == 1 or int(pari.isprime(pari(cof))):
            print("Kofaktor vollstaendig (prim oder 1) -> ECM beendet."); break
        # eine Kurve messen, Kernstunden hochrechnen
        fac, sigma, dt = run_one_curve(cof, B1)
        log.write(json.dumps({"stage":name,"B1":B1,"sigma":sigma,"dur":dt,"result":str(fac) if fac else None})+"\n"); log.flush()
        est_ch = curves * dt / 3600.0
        print("[%s] B1=%d: %.2fs/Kurve gemessen -> ~%.1f Kernstunden fuer %d Kurven (Schaetzung Tabelle: %s)"
              % (name, B1, dt, est_ch, curves, EST_CH[name]))
        if spent + est_ch > a.max_core_hours:
            print("   passt NICHT ins Restbudget (%.1f/%.1f Kernstunden) -> Stufe uebersprungen, Ende."
                  % (spent, a.max_core_hours)); break
        if fac is None:
            remaining = curves - 1
            done = 0
            with ThreadPoolExecutor(max_workers=a.jobs) as ex:
                futs = [ex.submit(run_one_curve, cof, B1) for _ in range(remaining)]
                for fu in as_completed(futs):
                    f2, sg, d2 = fu.result(); done += 1
                    log.write(json.dumps({"stage":name,"B1":B1,"sigma":sg,"dur":d2,"result":str(f2) if f2 else None})+"\n"); log.flush()
                    if f2: fac = f2; break
        spent += est_ch
        if fac:
            print("   FAKTOR gefunden:", fac)
            for pr in prove_and_split(fac, log):
                e, cof = extract_exponent(pr, cof)
                factors[pr] = factors.get(pr,0) + e
                print("     prim %d  (Exponent %d)  neuer Kofaktor: %d bit" % (pr, e, cof.bit_length()))
            update_cert()
            print("   S1 aktualisiert.")
    update_cert()
    if cof == 1:
        print("\nVollstaendig faktorisiert. Jetzt: python3 cm_disc.py --stage4")
    elif int(pari.isprime(pari(cof))):
        print("\nKofaktor ist prim (%d bit) -> D vollstaendig. python3 cm_disc.py --stage4" % cof.bit_length())
    else:
        print("\nRest-Kofaktor zusammengesetzt, %d bit. Erreichte Stufe oben. Das ist Ebene 2, kein Beweis." % cof.bit_length())

if __name__ == "__main__":
    main()
