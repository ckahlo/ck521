#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Christian Kahlo / VX4.NET
# ck521r1 Stufe 3: ECM auf dem Kofaktor von D = 4p - t^2. Treibt GMP-ECM (`ecm`).
# FORTSETZBAR: ueberspringt im Log schon erledigte Kurven. SELBST-STOPP vor Reboot
# per --max-wall-hours (laufende Kurven werden fertig, dann sauberer Ausstieg).
# Heisse Schleife in `ecm`. Nicht im Cloud-Container (kein `ecm`).
import argparse, json, os, re, subprocess, sys, time, random, collections
from concurrent.futures import ThreadPoolExecutor
from cypari2 import Pari
pari = Pari(size=2**30)

STAGES = [("t30",250000,513),("t35",1000000,1071),("t40",3000000,2753),
          ("t45",11000000,5208),("t50",43000000,8704)]

def run_one_curve(ncof, B1):
    sigma = random.randint(6, 2**31)
    t0 = time.time()
    out = subprocess.run(["ecm","-q","-sigma",str(sigma),"-c","1",str(B1)],
                         input=str(ncof).encode(), stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL).stdout.decode()
    dt = time.time()-t0
    fac = None
    for tok in re.findall(r"\d{2,}", out):
        g = int(tok)
        if 1 < g < ncof and ncof % g == 0: fac = g; break
    return fac, sigma, dt

def done_counts(logpath):
    c = collections.Counter()
    if os.path.exists(logpath):
        for line in open(logpath):
            try: c[json.loads(line)["stage"]] += 1
            except Exception: pass
    return c

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cert", default="cm_cert.json")
    ap.add_argument("--log", default="cm_ecm.jsonl")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    ap.add_argument("--max-core-hours", type=float, default=120.0)
    ap.add_argument("--max-wall-hours", type=float, default=None,
                    help="vor Reboot sauber stoppen; Rest beim naechsten Lauf fortsetzen")
    ap.add_argument("--t50", action="store_true")
    a = ap.parse_args()
    if subprocess.run(["which","ecm"], stdout=subprocess.DEVNULL).returncode != 0:
        sys.exit("`ecm` (GMP-ECM) nicht gefunden.")

    cert = json.load(open(a.cert))
    cof = int(cert.get("cofactor", cert["D"]))
    factors = {int(f["prime"]): int(f["exp"]) for f in cert.get("factors", [])}
    log = open(a.log, "a")
    done = done_counts(a.log)
    t_start = time.time()
    trial_bits = cert.get("trial_bits", 32)

    def save():
        cert["factors"] = [{"prime":str(p),"exp":e} for p,e in sorted(factors.items())]
        cert["cofactor"] = str(cof); cert["cofactor_bits"] = cof.bit_length()
        cert["cofactor_prime"] = (cof==1) or bool(int(pari.isprime(pari(cof))))
        odd = 1
        for p,e in factors.items():
            if e % 2: odd *= p
        cert["S1"] = {"claim":"|D_K| >= 2^%d * %d" % (trial_bits, odd), "level":"Beweis"}
        json.dump(cert, open(a.cert,"w"), indent=2)

    def time_up():
        return a.max_wall_hours is not None and (time.time()-t_start) > a.max_wall_hours*3600

    stages = STAGES if a.t50 else STAGES[:-1]
    spent_ch = 0.0
    for name, B1, curves in stages:
        if cof == 1 or int(pari.isprime(pari(cof))):
            print("Kofaktor vollstaendig (prim/1) -> ECM fertig."); break
        d0 = done.get(name, 0)
        if d0 >= curves:
            print("[%s] schon erledigt (%d/%d Kurven im Log) -> ueberspringe." % (name,d0,curves)); continue
        # eine Kurve messen (nur wenn Stufe neu), Budget pruefen
        fac=None
        if d0 == 0:
            fac, sg, dt = run_one_curve(cof, B1)
            log.write(json.dumps({"stage":name,"B1":B1,"sigma":sg,"dur":dt,"result":str(fac) if fac else None})+"\n"); log.flush()
            d0 += 1
            est = curves*dt/3600.0
            print("[%s] B1=%d: %.2fs/Kurve -> ~%.1f Kernstunden fuer %d Kurven" % (name,B1,dt,est,curves))
            if spent_ch + est > a.max_core_hours:
                print("   passt nicht ins Kernstunden-Budget -> Stop."); break
            spent_ch += est
        # Rest gechunkt, zwischen den Chunks Deadline pruefen
        while d0 < curves and not fac:
            if time_up():
                print("[%s] Wall-Zeit erreicht bei %d/%d -> sauberer Stop, naechster Lauf setzt fort." % (name,d0,curves))
                save(); log.close(); return
            batch = min(a.jobs, curves-d0)
            with ThreadPoolExecutor(max_workers=a.jobs) as ex:
                for f2,sg,d2 in ex.map(lambda _: run_one_curve(cof,B1), range(batch)):
                    log.write(json.dumps({"stage":name,"B1":B1,"sigma":sg,"dur":d2,"result":str(f2) if f2 else None})+"\n")
                    d0 += 1
                    if f2 and not fac: fac=f2
            log.flush()
        if fac:
            print("[%s] FAKTOR:" % name, fac)
            fl = [fac] if int(pari.isprime(pari(fac))) else [int(x) for x in pari.factor(pari(fac))[0]]
            for pr in fl:
                e=0
                while cof % pr == 0: cof//=pr; e+=1
                factors[pr]=factors.get(pr,0)+e
                print("   prim %d (Exp %d), Kofaktor jetzt %d bit" % (pr,e,cof.bit_length()))
            save()
    save(); log.close()
    if cof==1 or int(pari.isprime(pari(cof))):
        print("\nKofaktor vollstaendig -> python3 cm_disc.py --stage4")
    else:
        print("\nRest-Kofaktor zusammengesetzt, %d bit. Ebene 2 (kein S4). Erneuter Lauf setzt fort." % cof.bit_length())

if __name__ == "__main__":
    main()
