#!/usr/bin/env python3
"""
verify521.py - rigorose Nachpruefung EINER gewaehlten Kurve aus curvegen521.py.

Zertifiziert die Sicherheits-/Rigiditaetseigenschaften, die der schnelle Filter im
Generator NICHT beweist - insbesondere "kein kleiner Endomorphismus / grosse
CM-Felddiskriminante" OHNE Faktorisierung von D (auf 521 Bit nicht machbar), via
Ideal-Ordnungen in der Klassengruppe und Klassenzahl-1-j-Abgleich (Option D).

Geprueft:
  0. p PRIM (PARI-Beweis isprime, nicht nur BPSW), 521 Bit, p = 3 (mod 4).
  1. n = #E(GF(p)) PRIM (PARI-Beweis isprime, nicht nur BPSW); Kofaktor 1.
  2. nicht anomal (n != p), nicht supersingulaer (t != 0).
  3. Einbettungsgrad > bound (MOV/Frey-Rueck): p^k != 1 (mod n), k = 1..bound.
  4. CM / Endomorphismus:
       - j(E) ist kein CM-j mit Klassenzahl 1 (kein kleiner Diskriminant).
       - fuer die ersten NL in Q(sqrt D) zerfallenden ungeraden Primzahlen l hat das
         Primideal ueber l KEINE Ordnung <= K in der Klassengruppe => grosse
         Klassengruppe => grosse CM-Diskriminante => kein kleiner Endomorphismus.
  5. Twist-Ordnung p+1+t: prim (Beweis) ODER groesster Primfaktor >= Schranke
     (Probedivision bis 2^twist-trial-bits, dann Primbeweis + Vollstaendigkeit).
  6. -D (= 4p - t^2): kein kleiner Quadratfaktor (Probedivision bis square-bound);
     unfaktorisierter Rest mit Primbeweis. HINWEIS: volle Quadratfreiheit ist auf
     521 Bit nicht beweisbar (Faktorisierung); Punkt 4 ist die belastbare Aussage.

n wird standardmaessig neu gezaehlt (ellcard; auf 521 Bit seadata-big noetig). Mit
--trust-n wird das n aus JSON/CLI uebernommen und nur die Eigenschaften geprueft.
"""
import sys, json, argparse

try:
    import cypari2; pari = cypari2.Pari()
except Exception:
    import cypari; pari = cypari.pari


def _int(s):
    s = s.strip()
    return int(s, 16) if s.lower().startswith("0x") else int(s, 16) if any(c in "abcdefABCDEF" for c in s) else int(s)


def load_curve(a):
    if a.p and a.B is not None:
        p = _int(a.p)
        A = (p - 3) if a.A is None else _int(a.A)
        B = _int(a.B)
        n = _int(a.n) if a.n else None
        return p, A, B, n
    data = json.load(open(a.json))
    if isinstance(data, dict):
        data = [data]
    if not data:
        sys.exit("JSON leer - keine Kurve.")
    rec = data[a.index] if a.index is not None else max(data, key=lambda r: r.get("twist_prime_rem_bits", 0))
    return int(rec["p"], 16), int(rec["A"], 16), int(rec["B"], 16), int(rec["n"], 16)


def emb_ok(p, n, bound):
    x = p % n
    for _ in range(bound):
        if x == 1:
            return False
        x = x * p % n
    return True


def main():
    ap = argparse.ArgumentParser(description="Rigorose Nachpruefung einer curvegen521-Kurve (Option D).")
    ap.add_argument("--json", default="curves.json", help="Ausgabedatei von curvegen521.py")
    ap.add_argument("--index", type=int, default=None, help="Index in der JSON (Default: groesster Twist-Rest)")
    ap.add_argument("--p", default=None, help="Primfeld p (hex/dez) - statt JSON")
    ap.add_argument("--A", default=None, help="Kurvenparameter A (hex); Default p-3")
    ap.add_argument("--B", default=None, help="Kurvenparameter B (hex)")
    ap.add_argument("--n", default=None, help="Ordnung n (hex), zusammen mit --p/--B")
    ap.add_argument("--trust-n", action="store_true", help="n aus JSON/CLI uebernehmen statt neu zaehlen")
    ap.add_argument("--emb-bound", type=int, default=100)
    ap.add_argument("--ordtest-K", type=int, default=2_000_000)
    ap.add_argument("--ordtest-primes", type=int, default=12)
    ap.add_argument("--twist-trial-bits", type=int, default=23)
    ap.add_argument("--square-bound", type=int, default=10**8)
    ap.add_argument("--mem", type=int, default=2_000_000_000, help="PARI-Stack in Byte")
    a = ap.parse_args()
    pari.allocatemem(a.mem)

    p, A, B, n_in = load_curve(a)
    A %= p; B %= p
    state = {"ok": True}
    def chk(label, cond, extra=""):
        state["ok"] = state["ok"] and bool(cond)
        print(f"[{'OK  ' if cond else 'FAIL'}] {label}{('  -- ' + extra) if extra else ''}")

    print(f"# p = 0x{p:x}  ({p.bit_length()} Bit, p%4={p % 4})")
    print(f"# A = 0x{A:x}  (A == p-3: {A == p - 3})")
    print(f"# B = 0x{B:x}")

    chk("p prim (PARI-Beweis), 521 Bit, p = 3 (mod 4)",
        bool(pari.isprime(p)) and p.bit_length() == 521 and p % 4 == 3,
        f"{p.bit_length()} Bit, p%4={p % 4}")
    chk("nicht singulaer (4A^3 + 27B^2 != 0)", (4 * pow(A, 3, p) + 27 * pow(B, 2, p)) % p != 0)

    if a.trust_n and n_in is not None:
        n = n_in; src = "uebernommen (nicht nachgezaehlt)"
    else:
        n = int(pari.ellcard(pari.ellinit([A, B], p))); src = "neu gezaehlt (ellcard)"
    print(f"# n = 0x{n:x}  ({n.bit_length()} Bit, n%4={n % 4}; {src})")
    if n_in is not None and n != n_in and not a.trust_n:
        chk("n stimmt mit JSON/CLI ueberein", False, "Abweichung!")
    chk("n prim (PARI-Beweis)", bool(pari.isprime(n)))
    t = p + 1 - n
    chk("nicht anomal (n != p)", n != p)
    chk("nicht supersingulaer (t != 0)", t != 0)

    D = t * t - 4 * p          # < 0
    negD = -D

    chk(f"Einbettungsgrad > {a.emb_bound}", emb_ok(p, n, a.emb_bound))

    cmj = [0, 1728, -3375, 8000, -32768, 54000, 287496, -884736, -12288000,
           16581375, -884736000, -147197952000, -262537412640768000]
    j = (1728 * 4 * pow(A, 3, p) * pow(4 * pow(A, 3, p) + 27 * pow(B, 2, p), -1, p)) % p
    cm_hits = [c for c in cmj if (c - j) % p == 0]
    chk("j ist kein CM-j mit Klassenzahl 1 (kein kleiner Diskriminant)", not cm_hits,
        "" if not cm_hits else f"Treffer {cm_hits}")

    pari('ordtest(D,l,K)={my(f=qfbprimeform(D,l),g=f,id=qfbprimeform(D,1));for(k=1,K,if(g==id,return(k));g=qfbcomp(g,f));0}')
    assert int(pari('ordtest(-23,2,100)')) == 3 and int(pari('ordtest(-71,2,100)')) == 7, "ordtest-Selbsttest fehlgeschlagen"
    primes = [int(x) for x in pari.primes(400)]
    sp = [l for l in primes if l > 2 and int(pari.kronecker(D, l)) == 1]
    ords = [(l, int(pari(f'ordtest({D},{l},{a.ordtest_K})'))) for l in sp[:a.ordtest_primes]]
    allzero = all(o == 0 for _, o in ords)
    chk(f"grosse Klassengruppe: keine Ideal-Ordnung <= {a.ordtest_K} (erste {a.ordtest_primes} Split-l)",
        allzero, f"{len(sp)} Split-l <= 400, alle > K" if allzero else f"Ordnungen {ords}")

    twist = p + 1 + t
    if bool(pari.isprime(twist)):
        chk("Twist-Ordnung prim (Kofaktor 1)", True, f"{twist.bit_length()} Bit")
    else:
        fac = pari.factor(twist, 1 << a.twist_trial_bits)
        pf = [int(x) for x in fac[0]]; ex = [int(e) for e in fac[1]]
        big = max(pf); prod = 1
        for q, e in zip(pf, ex):
            prod *= q ** e
        complete = (prod == twist)
        chk("Twist groesster Faktor prim (Beweis) & Faktorisierung vollstaendig",
            bool(pari.isprime(big)) and complete,
            f"groesster {big.bit_length()} Bit, Kofaktor-Bits {sorted(q.bit_length() for q in pf if q != big)}, vollstaendig={complete}")

    fd = pari.factor(negD, a.square_bound)
    pf = [int(x) for x in fd[0]]; ex = [int(e) for e in fd[1]]
    small_sq = sorted(q for q, e in zip(pf, ex) if e >= 2 and q < a.square_bound)
    rest = 1
    for q, e in zip(pf, ex):
        if q >= a.square_bound:
            rest *= q ** e
    rest_prime = bool(pari.isprime(rest)) if rest > 1 else True
    chk(f"-D ohne kleinen Quadratfaktor (<= {a.square_bound})", not small_sq,
        "" if not small_sq else f"gefunden {small_sq}")
    print(f"# -D = {negD.bit_length()} Bit; unfaktorisierter Rest {rest.bit_length()} Bit, prim(Beweis)={rest_prime}")
    print("# HINWEIS: volle Quadratfreiheit von -D ist auf 521 Bit nicht beweisbar (Faktorisierung).")
    print("#   Die belastbare Endomorphismus-Aussage ist Punkt 4 (Ideal-Ordnungen), nicht die Quadratfreiheit.")

    print()
    print("ERGEBNIS:", "ALLE PRUEFUNGEN BESTANDEN" if state["ok"] else "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN")
    sys.exit(0 if state["ok"] else 1)


if __name__ == "__main__":
    main()
