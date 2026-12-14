#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
curvegen521.py — rigide / verifiably-random Primfeld-Kurven (Brainpool-artig, kurze
Weierstrass y^2 = x^3 + A x + B ueber GF(p)) fuer Secure Elements mit bis zu 521-Bit-ECC.

PATCHES gegenueber der vorigen Fassung (diese Datei):
  (1) EARLY-ABORT bei der Punktzaehlung: ellsea(E, flag=1) bricht ab, sobald ein kleiner
      Faktor der Kurvenordnung gefunden ist, und gibt dann 0 zurueck. Da die Kofaktor-1-
      Bedingung fast alle Kandidaten verwirft, ist der haeufige Reject-Pfad damit um ein
      Vielfaches billiger als ellcard. Das rigide Ergebnis bleibt identisch: eine Kurve mit
      PRIMER Ordnung hat keinen kleinen Faktor, wird also nie faelschlich abgebrochen.
  (2) SEED-PRAEFIX + KONSTANTE KOMBINIERBAR (--abprefix): volle Freiheit
        nur String-Seed          : --abseed S
        nur Konstante            : --ab-constant {pi,e,sqrt2}
        Praefix + Konstante      : --abprefix "CK521A1" --ab-constant pi
        Praefix + String-Seed    : --abprefix "CK521A1" --abseed S
      Der kombinierte Seed ist  praefix_bytes || 0x00 || basis_seed  (0x00 als Trenner).
      Der Praefix bindet den Kurvennamen/UTC-Stempel an die Kurve und trennt die Domaenen
      sauber (jeder Praefix erzeugt eine eigene, nicht uebertragbare Ableitung).
  (3) A = -3 FESTSETZEN (--a-minus3): nur B wird aus dem Seed abgeleitet (Label "B"), A = p-3.
      Viele Weierstrass-Beschleuniger (u. a. NXP-Secure-Elements) sind auf A = -3 optimiert;
      a = -3 ist bei NIST und Brainpool die Konvention. Rigiditaet bleibt gewahrt: A ist
      fest und oeffentlich, B weiterhin verifiably-random; die Auswahl bleibt erster Treffer.
  (4) ISO-ZU-(-3)-KOMPATIBILITAET (--require-iso-neg3): A bleibt verifiably-random, aber es
      werden nur Kurven zugelassen, deren A sich ueber F_p isomorph auf A~=-3 abbilden laesst
      (A/(-3) ist 4. Potenz mod p; fuer p=3 mod4 == quadratischer Rest). Das ist genau die
      Eigenschaft, die RFC 5639 fuer jedes bpXXXr1 sicherstellt, damit das A=-3-Gegenstueck
      bpXXXt1 existiert: Hardware/Stacks, die intern r1->t1 umrechnen, um den A=-3-Doubling-
      Speedup zu holen, brauchen diese Eigenschaft, sonst bricht die Umrechnung. Der Filter
      sitzt als A-only-O(1)-Test ganz vorne (kostet KEINE SEA-Counts), halbiert aber die
      Kandidatenrate (~doppelt so viele Indizes bis zum ersten Treffer). Default AUS; wenn
      gesetzt, VOR dem Lauf festschreiben -- nicht nachtraeglich an einen laufenden Scan
      haengen, das wuerde die Index-Determinismus-/Erste-Treffer-Semantik brechen.

RIGIDITAETS-HINWEISE
  - Welcher Modus (p-smallest vs. verifiably-random-p; a-minus3 vs. A aus Seed; welche
    Konstante; welcher Praefix) verwendet wird, ist Teil der oeffentlichen Spezifikation und
    VOR dem Lauf festzuschreiben. Mehrere Modi durchprobieren und den schoensten nehmen waere
    genau das Grinding, gegen das die festen Schwellen und der Erste-Treffer-Ansatz schuetzen.
  - p = 2^520 + 783 (kleinste Primzahl >= 2^520 mit p = 3 mod 4) ist eine duenn besetzte Zahl.
    Fuer das ECDLP ueber GF(p) ist kein Angriff bekannt, der von dieser Form profitiert (die
    Solinas/SNFS-Analogie betrifft die Faktorisierung eines Moduls, nicht die Punktgruppe).
    Wer die Form dennoch meiden will, nimmt verifiably-random-p (ohne --p-smallest). Das ist
    eine bewusste, zu dokumentierende Entscheidung, kein Automatismus.

KONTRAKT-PRAEFIX / TIMESTAMP-REGEL (verbindlich -- nicht schlampern):
  --prefix = Name-Tag || "-" || UTC-Timestamp bindet p, A und B an EINE Kurvenidentitaet.
  Der Timestamp ist der UTC-Moment, in dem DIESER Lauf/Contract definiert wird
  ("ab jetzt soll diese Kurve existieren"). Fuer JEDEN neuen Kandidaten-/Contract-Lauf
  NEU setzen -- NIEMALS aus einem frueheren Lauf uebernehmen, sonst tragen zwei
  verschiedene Kurven denselben Identitaets-Tag (Kollision).
    Prototyp (String-Seed-p):   ck521r1-20261207T0010Z
    Aktueller Kandidatenlauf:   ck521r1-20261210T2300Z

AUFRUF (generisch, contract-konform: p und A aus EINEM Seed [Praefix+pi], B minimal, durchlaufend)
  python3 curvegen521.py --bits 521 \
      --prefix "ck521r1-20261210T2300Z" --constant pi \
      --b-minimal --twist-min-rem-bits 500 --emb-bound 100 --require-n3mod4 \
      --count 2000000 --workers 16 \
      --json curves.ck521_1.json --log curves.ck521_1.log --progress curves.ck521_1.progress.json
  Ohne --rigid laeuft es durch und verifiziert jeden Treffer automatisch (verify_curve,
  n wiederverwendet). Resume: gleicher Aufruf. Prototyp/Override nachbauen: --pseed "CK521-p".
HINWEIS LEISTUNG: 521-Bit-SEA braucht PARI mit pari-seadata und i. d. R. seadata-big fuer die
  seltenen Kandidaten, die den Early-Abort ueberstehen (volle Zaehlung). Ohne seadata-big ist
  dieser Pfad sehr langsam.
"""
import sys, json, os, time, hashlib, argparse
import multiprocessing as mp
import cypari2
from math import gcd
from gmpy2 import mpz, is_prime

# 256 MB initial je Prozess, bis 4 GB wachsend. Bei --workers N skaliert der Speicher ~N-fach.
pari = cypari2.Pari(); pari.allocatemem(1 << 28, 1 << 32, silent=True)

def h_int(seed, label, i, nbytes):
    out = b""; j = 0
    while len(out) < nbytes:
        out += hashlib.sha512(seed + label + i.to_bytes(8, "big") + j.to_bytes(4, "big")).digest()
        j += 1
    return int.from_bytes(out[:nbytes], "big")

def gen_prime(seed, bits):
    nbytes = (bits + 7) // 8
    i = 0
    while True:
        v = h_int(seed, b"P", i, nbytes)
        v |= (1 << (bits - 1))          # exakte Bitlaenge
        v = (v & ~3) | 3                # ungerade und = 3 (mod 4)
        if v.bit_length() == bits and is_prime(mpz(v)):
            return v
        i += 1

def gen_prime_smallest(bits):
    # Voll rigide: p = KLEINSTE Primzahl = 3 (mod 4) mit genau 'bits' Bit.
    v = (1 << (bits - 1)) + 3
    while not is_prime(mpz(v)):
        v += 4
    return v

def constant_seed(name, nbits=512):
    # nothing-up-my-sleeve: erste nbits Bit des Nachkomma-Anteils einer oeffentlichen Konstante.
    from gmpy2 import mpfr, const_pi, exp, sqrt, floor, get_context, mpz
    get_context().precision = nbits + 128
    c = {"pi": lambda: const_pi(),
         "e": lambda: exp(mpfr(1)),
         "sqrt2": lambda: sqrt(mpfr(2))}[name]()
    frac = c - floor(c)
    # exakte Integer-Rundung (round-half-up) statt Float-Artefakt:
    # C = round(frac * 2^nbits) = (floor(frac * 2^(nbits+1)) + 1) >> 1
    low = mpz(floor(frac * (mpfr(2) ** (nbits + 1))))
    v = int((low + 1) >> 1)
    return v.to_bytes((nbits + 7) // 8, "big")

def build_abseed(abprefix, ab_constant, abseed):
    # (2) Basis-Seed waehlen, optional Praefix davorsetzen (Trenner 0x00).
    if ab_constant != "none":
        base = constant_seed(ab_constant); basesrc = f"Konstante {ab_constant} (512 Nachkomma-Bit)"
    else:
        base = abseed.encode(); basesrc = f"String {abseed!r}"
    if abprefix:
        seed = abprefix.encode() + b"\x00" + base
        src = f"Praefix {abprefix!r} || 0x00 || {basesrc}"
    else:
        seed = base; src = basesrc
    return seed, src

def derive_AB(seed, i, p, a_minus3, a_fixed=None, b_minimal=False):
    # (3) A=-3 / A verifiably-random / A fest (--a-fixed);
    #     B verifiably-random aus dem Seed ODER minimal (B = i+1, also 1,2,3,...).
    nb = (p.bit_length() + 7) // 8 + 8
    B = (i + 1) if b_minimal else (h_int(seed, b"B", i, nb) % p)   # Minimal-B: B=0 ausgelassen
    if a_fixed is not None:
        A = a_fixed % p
    elif a_minus3:
        A = p - 3
    else:
        A = h_int(seed, b"A", i, nb) % p
    return A, B

def is_singular(A, B, p):
    return (4 * pow(A, 3, p) + 27 * pow(B, 2, p)) % p == 0

def iso_neg3_ok(A, p):
    # (4) Brainpool-Isomorphie-Kompatibilitaet: Laesst sich DIESE Kurve ueber F_p
    # isomorph auf eine Kurve mit A~ = -3 abbilden? Genau dann, wenn A/(-3) eine
    # VIERTE POTENZ mod p ist -- dann existiert u in F_p mit u^4 = A/(-3), und die
    # Abbildung (x,y) -> (u^2 x, u^3 y) liefert A~ = A/u^4 = -3, B~ = B/u^6.
    # Fuer p = 3 (mod 4) ist gcd(4,p-1)=2, d. h. "4. Potenz" == "quadratischer Rest".
    # Das ist exakt die Eigenschaft, die RFC 5639 fuer jedes bpXXXr1 sicherstellt,
    # damit das A=-3-Gegenstueck bpXXXt1 existiert. A=0 (g=0) wird verworfen.
    g = (A * pow(p - 3, p - 2, p)) % p           # A * (-3)^{-1} mod p
    return pow(g, (p - 1) // gcd(4, p - 1), p) == 1

def emb_ok(p, n, bound):
    x = p % n
    for _ in range(bound):
        if x == 1:
            return False
        x = (x * p) % n
    return True

# (1b) Twist-Schwelle OHNE Vollfaktorisierung: PARI's factor(n, bound) macht nur
# Probedivision bis 'bound' und laesst den grossen Rest unfaktorisiert stehen. Damit
# entfaellt der MPQS-/ECM-Versuch auf grosse zusammengesetzte Reste (Warnung
# "MPQS: number too big ... giving up" und viel verschwendete Zeit).
# Rigide korrekt, solange (bit(twist) - min_bits) <= TWIST_TRIAL_BITS: ein Primfaktor
# >= min_bits laesst nur einen Komplementaerfaktor < 2^TWIST_TRIAL_BITS, der durch die
# Probedivision abgestreift ist; der Rest ist dann genau dieser Primfaktor.
TWIST_TRIAL_BITS = 23
TWIST_TRIAL_BOUND = 1 << TWIST_TRIAL_BITS

# (1c) Diskriminanten-Check OHNE Vollfaktorisierung: -D = 4p - t^2 ist ~521 Bit und
# nicht faktorisierbar; pari.issquarefree(-D) wuerde genau das versuchen (ECM/MPQS,
# "number too big ... giving up"). Volle Quadratfreiheit ist bei dieser Groesse weder
# beweisbar noch noetig. Kryptographisch relevant ist nur ein KLEINER Konduktor (kleiner
# CM-Endomorphismus) -> Probedivision bis DISC_TRIAL_BOUND und ablehnen, wenn eine kleine
# Primzahl im Quadrat teilt. Ein grosser Quadratfaktor haette Konduktor >= Bound und ist
# unkritisch. NB: schwaecher als "quadratfrei" (grosse Konduktoren werden akzeptiert) -
# in der oeffentlichen Spezifikation entsprechend als "kein kleiner Quadratfaktor" fassen.
DISC_TRIAL_BOUND = 1 << 20

def twist_largest_prime(twist, min_bits):
    # schneller Pfad: Probedivision bis bound, dann Primtest des groessten Rests.
    gap = twist.bit_length() - min_bits
    if gap <= TWIST_TRIAL_BITS:
        fac = pari.factor(twist, TWIST_TRIAL_BOUND)
        facs = [int(x) for x in fac[0]]
        big = max(facs)
        if big.bit_length() < min_bits or not bool(pari.isprime(big)):
            return None
        small = {str(q): 1 for q in facs if q != big}
        return big, small, (big == twist)
    # Fallback fuer niedrige Schwellen: volle Faktorisierung (kann langsam/laut sein).
    fac = pari.factor(twist)
    primes = [int(x) for x in fac[0]]; exps = [int(x) for x in fac[1]]
    if not all(is_prime(mpz(q)) for q in primes):
        return None
    big = max(primes)
    small = {str(q): e for q, e in zip(primes, exps) if q != big}
    if big.bit_length() < min_bits:
        return None
    return big, small, (not small)

def verify_curve(rec, p, log, emb_bound=100, ordtest_K=2_000_000, ordtest_primes=12):
    # VOLLSTAENDIGE Nachpruefung EINES Kandidaten, inkl. CM-/Option-D-Check.
    # Alles aus p und dem BEREITS GEZAEHLTEN n (rec["n"]) rekonstruiert -- KEIN
    # erneutes SEA/ellcard. Setzt rec["verified"] und gibt den Gesamt-Status zurueck.
    A = int(rec["A"], 16); B = int(rec["B"], 16)
    n = int(rec["n"], 16)
    t = p + 1 - n
    twist = p + 1 + t
    negD = 4 * p - t * t          # = -D > 0 (Probedivision)
    D = t * t - 4 * p             # < 0 (fuer qfb/kronecker)
    ok = [True]
    def chk(label, cond, extra=""):
        ok[0] = ok[0] and bool(cond)
        log(f"#   [{'OK  ' if cond else 'FAIL'}] {label}" + (f"  -- {extra}" if extra else ""))
    log(f"# --- Nachpruefung Kandidat i={rec.get('ab_index')} (n wiederverwendet, NICHT neu gezaehlt) ---")
    # 1. nicht singulaer
    disc = (4 * pow(A, 3, p) + 27 * pow(B, 2, p)) % p
    chk("nicht singulaer (4A^3+27B^2 != 0)", disc != 0)
    # 2. n prim / nicht anomal / nicht supersingulaer
    chk("n prim (PARI-Beweis), Kofaktor 1", bool(pari.isprime(n)), f"{n.bit_length()} Bit, n%4={n % 4}")
    chk("nicht anomal (n != p)", n != p)
    chk("nicht supersingulaer (t != 0)", t != 0)
    # 3. Basispunkt auf der Kurve (n*G = O folgt aus primer Ordnung n=#E, Kofaktor 1)
    Gx = int(rec["Gx"], 16); Gy = int(rec["Gy"], 16)
    onc = pow(Gy, 2, p) == (pow(Gx, 3, p) + A * Gx + B) % p
    chk("G auf der Kurve (n*G=O folgt aus primer Ordnung, h=1)", onc)
    # 4. Einbettungsgrad
    chk(f"Einbettungsgrad > {emb_bound} (MOV/Frey-Rueck)", emb_ok(p, n, emb_bound))
    # 5. j kein CM-j mit Klassenzahl 1
    cmj = [0, 1728, -3375, 8000, -32768, 54000, 287496, -884736, -12288000,
           16581375, -884736000, -147197952000, -262537412640768000]
    if disc == 0:
        chk("j kein CM-j mit Klassenzahl 1", False, "singulaer")
    else:
        j = (1728 * 4 * pow(A, 3, p) * pow(disc, -1, p)) % p
        cm_hits = [c for c in cmj if (c - j) % p == 0]
        chk("j kein CM-j mit Klassenzahl 1", not cm_hits, "" if not cm_hits else f"Treffer {cm_hits}")
    # 6. Option D: keine kleine Ideal-Ordnung in der Klassengruppe -> grosse CM-Diskriminante
    pari('ordtest(D,l,K)={my(f=qfbprimeform(D,l),g=f,id=qfbprimeform(D,1));for(k=1,K,if(g==id,return(k));g=qfbcomp(g,f));0}')
    chk("ordtest-Selbsttest (-23->3, -71->7)",
        int(pari('ordtest(-23,2,100)')) == 3 and int(pari('ordtest(-71,2,100)')) == 7)
    primes = [int(x) for x in pari.primes(400)]
    sp = [l for l in primes if l > 2 and int(pari.kronecker(D, l)) == 1]
    ords = [(l, int(pari(f'ordtest({D},{l},{ordtest_K})'))) for l in sp[:ordtest_primes]]
    allzero = all(o == 0 for _, o in ords)
    chk(f"grosse Klassengruppe: keine Ideal-Ordnung <= {ordtest_K} (erste {ordtest_primes} Split-l)",
        allzero, f"{len(sp)} Split-l <= 400" if allzero else f"Ordnungen {ords}")
    # 7. Twist-Ordnung
    if bool(pari.isprime(twist)):
        chk("Twist-Ordnung prim (Kofaktor 1)", True, f"{twist.bit_length()} Bit")
    else:
        fac = pari.factor(twist, TWIST_TRIAL_BOUND)
        pf = [int(x) for x in fac[0]]; ex = [int(e) for e in fac[1]]
        big = max(pf); prod = 1
        for q, e in zip(pf, ex): prod *= q ** e
        chk("Twist groesster Faktor prim (Beweis) & Faktorisierung vollstaendig",
            bool(pari.isprime(big)) and prod == twist,
            f"groesster {big.bit_length()} Bit, Kofaktor-Bits {sorted(q.bit_length() for q in pf if q != big)}")
    # 8. -D ohne kleinen Quadratfaktor
    fac = pari.factor(negD, 10**8)                     # nur Probedivision -> kein MPQS
    pf = [int(x) for x in fac[0]]; ex = [int(e) for e in fac[1]]
    small_sq = sorted(q for q, e in zip(pf, ex) if e >= 2 and q < 10**8)
    rest = 1
    for q, e in zip(pf, ex):
        if q >= 10**8: rest *= q ** e
    rest_prime = bool(pari.isprime(rest)) if rest > 1 else True
    chk("-D ohne kleinen Quadratfaktor (<=1e8)", not small_sq, "" if not small_sq else f"gefunden {small_sq}")
    log(f"#   -D {negD.bit_length()} Bit, unfaktorisierter Rest {rest.bit_length()} Bit, prim(Beweis)={rest_prime}")
    log("#   HINWEIS: volle Quadratfreiheit von -D ist auf 521 Bit nicht beweisbar; die belastbare")
    log("#   CM-Aussage ist Option D (Ideal-Ordnungen, Punkt 6), nicht die Quadratfreiheit.")
    rec["verified"] = ok[0]
    log(f"#   ERGEBNIS Kandidat i={rec.get('ab_index')}: "
        + ("ALLE PRUEFUNGEN BESTANDEN" if ok[0] else "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN"))
    return ok[0]

def select_G(A, B, p):
    for x in range(0, 100000):
        rhs = (pow(x, 3, p) + A * x + B) % p
        if rhs == 0:
            continue
        if pow(rhs, (p - 1) // 2, p) == 1:
            y = pow(rhs, (p + 1) // 4, p)       # p = 3 (mod 4)
            if y & 1:
                y = p - y                       # kanonisch: LSB 0
            return x, y
    return None

def card_prime_earlyabort(A, B, p):
    # (1) Early-Abort: ellsea(E, 1) bricht bei kleinem Faktor ab und gibt 0 zurueck.
    # Rueckgabe: n (Ordnung) falls KEIN kleiner Faktor gefunden wurde, sonst None.
    E = pari.ellinit([A, B], p)
    card = pari.ellsea(E, 1)
    c = int(card)
    return c if c != 0 else None

def analyse(A, B, p, require_n3, emb_bound, twist_prime, twist_min_rem_bits, iso_neg3=False):
    if iso_neg3 and not iso_neg3_ok(A, p):        # (4) A-only, O(1) -> ganz vorne (billigster Reject)
        return None
    if is_singular(A, B, p):
        return None
    n = card_prime_earlyabort(A, B, p)            # (1) billiger Reject-Pfad
    if n is None:
        return None
    if not is_prime(mpz(n)):                      # Kofaktor h = 1 (voll bestaetigt)
        return None
    t = p + 1 - n
    if t == 0 or n == p:                          # supersingulaer / anomal
        return None
    negD = 4 * p - t * t
    fD = pari.factor(negD, DISC_TRIAL_BOUND)      # nur Probedivision -> kein MPQS
    if any(int(e) >= 2 for e in fD[1]):           # kleiner Quadratfaktor -> kleiner Konduktor
        return None
    if require_n3 and n % 4 != 3:
        return None
    if not emb_ok(p, n, emb_bound):               # grosser Einbettungsgrad / kein Pairing
        return None
    twist = p + 1 + t
    if twist_prime:
        if not is_prime(mpz(twist)):
            return None
        big_bits, small, tw_prime = twist.bit_length(), {}, True
    else:
        fl = twist_largest_prime(twist, twist_min_rem_bits)
        if fl is None:
            return None
        big, small, tw_prime = fl
        big_bits = big.bit_length()
    G = select_G(A, B, p)
    if G is None:
        return None
    return dict(A=hex(A), B=hex(B), n=hex(n), n_bits=n.bit_length(),
                p_mod4=p % 4, n_mod4=n % 4, absD_bits=negD.bit_length(),
                D_no_small_square=True, emb_gt=emb_bound, a_minus3=(A == p - 3),
                iso_to_neg3=iso_neg3_ok(A, p),
                twist_prime=tw_prime, twist_prime_rem_bits=big_bits,
                twist_small_factors=small, Gx=hex(G[0]), Gy=hex(G[1]))

_W = {}
def _winit(p, abseed, req, emb, twp, twm, am3, af, bm, iso):
    _W.update(p=p, abseed=abseed, req=req, emb=emb, twp=twp, twm=twm, am3=am3, af=af, bm=bm, iso=iso)

def _weval(i):
    A, B = derive_AB(_W["abseed"], i, _W["p"], _W["am3"], _W["af"], _W["bm"])
    return i, analyse(A, B, _W["p"], _W["req"], _W["emb"], _W["twp"], _W["twm"], _W["iso"])

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bits", type=int, default=521)
    ap.add_argument("--pseed", default=None,
                    help="OVERRIDE: eigener String-Seed nur fuer p (separater Lauf / mehrere Kurven). "
                         "Ohne Angabe wird p generisch aus dem AB-Seed (Praefix+Konstante, Label 'P') abgeleitet.")
    ap.add_argument("--seed", "--abseed", dest="abseed", default="demo-ab-seed",
                    help="Basis-String-Seed fuer die Ableitung (Alias: --abseed).")
    ap.add_argument("--prefix", "--abprefix", dest="abprefix", default="",
                    help="Gemeinsames Praefix = Name-Tag || '-' || UTC-Timestamp; bindet p, A und B an EINE "
                         "Identitaet. REGEL: Timestamp = Moment, in dem DIESER Lauf definiert wird; pro neuem "
                         "Kandidatenlauf NEU setzen, nie aus einem frueheren uebernehmen (sonst Tag-Kollision). "
                         "Aktuell: 'ck521r1-20261210T2300Z' (Prototyp war 'ck521r1-20261207T0010Z'). "
                         "Siehe Kontrakt-Praefix-Regel im Dateikopf. Alias: --abprefix.")
    ap.add_argument("--constant", "--ab-constant", dest="ab_constant",
                    choices=["none", "pi", "e", "sqrt2"], default="none",
                    help="nothing-up-my-sleeve Basis-Seed aus Nachkomma-Bits von pi/e/sqrt2 (Alias: --ab-constant)")
    ap.add_argument("--a-minus3", action="store_true",
                    help="(3) A = -3 festsetzen (nur B aus dem Seed); fuer A=-3-optimierte Hardware")
    ap.add_argument("--p-fixed", default=None,
                    help="festes p (hex) direkt vorgeben, ueberschreibt jede p-Erzeugung")
    ap.add_argument("--a-fixed", default=None,
                    help="festes A (hex) fuer alle Kandidaten (z. B. das A von CK521R1)")
    ap.add_argument("--b-minimal", action="store_true",
                    help="Minimal-B-Suche: B = Index+1 (1,2,3,...), B-Seed wird ignoriert")
    ap.add_argument("--inherit-from", default=None,
                    help="p und A aus einer bestehenden curves.json uebernehmen (kein Abtippen)")
    ap.add_argument("--inherit-index", type=int, default=None,
                    help="ab_index des zu erbenden Datensatzes (Default: hoechster twist_prime_rem_bits)")
    ap.add_argument("--count", type=int, default=100)
    ap.add_argument("--workers", type=int, default=1,
                    help="parallele PARI-Prozesse. Bei --rigid bleibt 'kleinstes i' korrekt.")
    ap.add_argument("--require-n3mod4", action="store_true")
    ap.add_argument("--emb-bound", type=int, default=100,
                    help="Einbettungsgrad muss > diesem Wert sein (Pairing-Schutz)")
    ap.add_argument("--twist-prime", action="store_true",
                    help="Twist-Ordnung p+1+t muss PRIM sein (h_twist=1, staerkste Twist-Sicherheit)")
    ap.add_argument("--twist-min-rem-bits", type=int, default=0,
                    help="statt --twist-prime: groesster Twist-Primfaktor mind. so viele Bit")
    ap.add_argument("--require-iso-neg3", action="store_true",
                    help="(4) nur Kurven zulassen, deren A ueber F_p isomorph auf A~=-3 abbildbar ist "
                         "(A/(-3) ist 4. Potenz mod p). Brainpool-Isomorphie-Kompatibilitaet wie r1<->t1. "
                         "A-only O(1)-Vorfilter, halbiert die Kandidatenrate, kostet KEINE SEA-Counts. "
                         "VOR dem Lauf festzuschreiben, nicht nachtraeglich an einen laufenden Scan haengen.")
    ap.add_argument("--rigid", action="store_true",
                    help="rigide, nicht grindbare Auswahl: ERSTER Kandidat, der alle Kriterien erfuellt")
    ap.add_argument("--p-smallest", action="store_true",
                    help="p voll rigide: kleinste Primzahl = 3 mod 4 mit --bits Bit (p-seed ignoriert)")
    ap.add_argument("--json", default="curves.json")
    ap.add_argument("--log", default="curves.log")
    ap.add_argument("--progress", default="curves.progress.json",
                    help="Checkpoint: hoechster Index, bis zu dem (einschliesslich) ALLE i "
                         "lueckenlos geprueft sind. Resume setzt dort fort, nicht bei 0.")
    ap.add_argument("--checkpoint-every", type=int, default=256,
                    help="Wasserstandsmarke alle N erledigten Indizes auf Platte schreiben.")
    ap.add_argument("--progress-every", type=int, default=500,
                    help="Heartbeat: alle N geprueften Indizes eine Fortschrittszeile (i, Rate, best). 0 = aus.")
    a = ap.parse_args()

    if a.inherit_from:
        _recs = json.load(open(a.inherit_from))
        if isinstance(_recs, dict): _recs = [_recs]
        if a.inherit_index is not None:
            _r = next(z for z in _recs if int(z.get("ab_index", -1)) == a.inherit_index)
        else:
            _r = max(_recs, key=lambda z: z.get("twist_prime_rem_bits", 0))
        a.p_fixed = _r["p"]; a.a_fixed = _r["A"]
        print(f"# geerbt aus {a.inherit_from}: ab_index={_r.get('ab_index')} -> p und A uebernommen")
    a_fixed = int(a.a_fixed, 16) if a.a_fixed else None

    abseed, absrc = build_abseed(a.abprefix, a.ab_constant, a.abseed)

    # p-Herkunft. Default GENERISCH: p aus demselben AB-Seed wie A (Praefix ‖ Konstante),
    # getrennt nur durchs Hash-Label 'P' in gen_prime -> p und A teilen eine Quelle,
    # B bleibt minimal. --p-fixed / --p-smallest / --pseed sind explizite OVERRIDES
    # fuer geerbte, voll-rigide bzw. separat geseedete p (mehrere Laeufe / Kurven).
    if a.p_fixed:
        p = int(a.p_fixed, 16)
        psrc = (f"geerbt aus {a.inherit_from}" if a.inherit_from else "fest vorgegeben (--p-fixed)")
    elif a.p_smallest:
        p = gen_prime_smallest(a.bits); psrc = "rigide (kleinste Primzahl =3mod4)"
    elif a.pseed is not None:
        p = gen_prime(a.pseed.encode(), a.bits); psrc = f"override: eigener p-Seed ({a.pseed!r})"
    else:
        p = gen_prime(abseed, a.bits); psrc = f"generisch: p aus AB-Seed ({absrc}), Label 'P'"

    data, done = [], set()
    if os.path.exists(a.json):
        data = json.load(open(a.json)); done = {r["ab_index"] for r in data}
    # Checkpoint: hoechster lueckenlos gepruefter Index (-1 = noch keiner).
    scanned_through = -1
    if os.path.exists(a.progress):
        try:
            scanned_through = int(json.load(open(a.progress)).get("scanned_through", -1))
        except Exception:
            scanned_through = -1
    def save_watermark(w):
        json.dump({"scanned_through": w, "p": f"0x{p:x}", "count": a.count},
                  open(a.progress, "w"))
    lf = open(a.log, "a", buffering=1)
    def log(s): print(s); lf.write(s + "\n")
    log(f"# curvegen bits={a.bits} p=3mod4={p % 4 == 3} p={psrc}")
    log(f"# p=0x{p:x}")
    amode = "fest (--a-fixed)" if a_fixed is not None else ("-3 fest" if a.a_minus3 else "aus Seed")
    bmode = "minimal (i+1)" if a.b_minimal else "aus Seed"
    log(f"# ab-seed={absrc} (0x{abseed.hex()[:16]}...) A={amode} B={bmode} "
        f"count={a.count} resume={len(done)}")
    mode = "rigide (erster Treffer)" if a.rigid else "Maximum-Suche"
    twmode = "twist-prime" if a.twist_prime else (f">= {a.twist_min_rem_bits}b" if a.twist_min_rem_bits else "nur protokolliert")
    log(f"# modus={mode} emb>{a.emb_bound} twist={twmode} n3mod4={a.require_n3mod4} "
        f"iso-neg3={a.require_iso_neg3} early-abort=an workers={a.workers}")
    log(f"# checkpoint: scanned_through={scanned_through} (resume ab i={scanned_through + 1})")
    state = {"best": max(data, key=lambda r: r["twist_prime_rem_bits"]) if data else None,
             "wm": scanned_through, "since": 0, "scanned": 0, "t0": time.time()}

    def handle(i, rec):
        if rec is None:
            return False
        rec["ab_index"] = i; rec["p"] = f"0x{p:x}"
        b = state["best"]; lead = ""
        if b is None or rec["twist_prime_rem_bits"] > b["twist_prime_rem_bits"]:
            state["best"] = rec; lead = "  <== neuer Twist-Spitzenreiter"
        log(f"i={i:5d} n={rec['n_bits']}b twistRem={rec['twist_prime_rem_bits']}b "
            f"twist_prim={rec['twist_prime']} n%4={rec['n_mod4']} |D|={rec['absD_bits']}b{lead}")
        verify_curve(rec, p, log, a.emb_bound)   # Auto-Verify pro Treffer (n wiederverwendet)
        data.append(rec); json.dump(data, open(a.json, "w"), indent=1)
        if a.rigid:
            log(f"# RIGIDE AUSWAHL (erster Treffer): i={i}")
            return True
        return False

    # Resume ab Wasserstand+1; bereits als Treffer protokollierte Indizes ausgelassen.
    start = scanned_through + 1
    todo = [i for i in range(start, a.count) if i not in done]

    def advance(i):
        # imap/seriell liefern aufsteigend -> jeder verarbeitete i ist der neue Wasserstand.
        state["wm"] = i; state["since"] += 1; state["scanned"] += 1
        if state["since"] >= a.checkpoint_every:
            save_watermark(i); state["since"] = 0
        if a.progress_every and state["scanned"] % a.progress_every == 0:
            el = time.time() - state["t0"]; rate = state["scanned"] / el if el > 0 else 0.0
            b = state["best"]
            bs = f"{b['twist_prime_rem_bits']}b@i={b['ab_index']}" if b else "-"
            log(f"# scan i={i} geprueft={state['scanned']} {rate:.0f}/s elapsed={el:.0f}s best={bs}")

    if a.workers > 1:
        ctx = mp.get_context("spawn")
        with ctx.Pool(a.workers, initializer=_winit,
                      initargs=(p, abseed, a.require_n3mod4, a.emb_bound,
                                a.twist_prime, a.twist_min_rem_bits, a.a_minus3,
                                a_fixed, a.b_minimal, a.require_iso_neg3)) as pool:
            for i, rec in pool.imap(_weval, todo, chunksize=16):   # geordnet -> rigide korrekt
                stop = handle(i, rec)
                advance(i)
                if stop:
                    save_watermark(i)
                    pool.terminate()
                    break
    else:
        for i in todo:
            A, B = derive_AB(abseed, i, p, a.a_minus3, a_fixed, a.b_minimal)
            stop = handle(i, analyse(A, B, p, a.require_n3mod4, a.emb_bound,
                                     a.twist_prime, a.twist_min_rem_bits, a.require_iso_neg3))
            advance(i)
            if stop:
                save_watermark(i)
                break
    # Wasserstand final sichern (deckt den Rest unterhalb --checkpoint-every ab).
    if state["wm"] >= start:
        save_watermark(state["wm"])

    best = state["best"]
    if best:
        log(f"# GEWAEHLT: i={best['ab_index']} twistRem={best['twist_prime_rem_bits']}b "
            f"twist_prim={best['twist_prime']} a_minus3={best.get('a_minus3')} n%4={best['n_mod4']}")
        log(f"#   A={best['A']}")
        log(f"#   B={best['B']}")
        log(f"#   Gx={best['Gx']}  Gy={best['Gy']}")
        verify_curve(best, p, log)
    lf.close()

if __name__ == "__main__":
    main()
