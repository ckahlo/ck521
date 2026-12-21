#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
order_proof.py - beweist #E(F_p) = n fuer ck521r1 OHNE Punktzaehlung (kein SEA,
kein seadata) und prueft die ECPP-Primzahlzertifikate fuer p, n und die
Twist-Ordnung. Nur Python-Standardbibliothek, nur exakte Ganzzahlarithmetik.

Ergaenzt verify521.py: dessen `--trust-n` uebernimmt n ungeprueft, das Nachzaehlen
braucht PARI + seadata-big. Hier wird #E = n aus wenigen pruefbaren Fakten gefolgert.

Beweis der Gruppenordnung
  Voraussetzungen (jede ist unten ein eigener Check):
    (a) p prim, p > 3;
    (b) E: y^2 = x^3 + A*x + B ueber F_p ist nicht singulaer;
    (c) G = (Gx, Gy) erfuellt die Kurvengleichung (affin, also G != O);
    (d) n prim;
    (e) n*G = O;
    (f) 2n > p + 1 + 2*sqrt(p), exakt als (2n - p - 1)^2 > 4p mit 2n > p + 1.
  Folgerung: aus (c),(d),(e) hat G genau die Ordnung n, also n | #E. Nach Hasse
  ist #E <= p + 1 + 2*sqrt(p) < 2n wegen (f); das einzige positive Vielfache von
  n unterhalb von 2n ist n selbst. Also #E = n, Kofaktor h = 1, Spur
  t = p + 1 - n, und der quadratische Twist hat die Ordnung #E' = p + 1 + t.
  Zusaetzlich wird #E' unabhaengig davon mit demselben Argument auf dem Twist
  selbst bewiesen (fuer p = 3 mod 4 ist E': y^2 = x^3 + A*x - B).

Primalitaet (ECPP: Goldwasser-Kilian / Atkin-Morain)
  Ein Zertifikat ist eine Kette von Schritten [N, t, s, a, [x, y]] (PARI-Format,
  `primecert`). Mit m = N + 1 - t, q = m / s, b = y^2 - x^3 - a*x (mod N) und
  P = (x, y) wird je Schritt geprueft:
    gcd(N, 6) = 1;  t^2 < 4N;  s | m;  q > (N^(1/4) + 1)^2 (exakt);
    gcd(4a^3 + 27b^2, N) = 1;  s*P ist ein affiner Punkt;  q*(s*P) = O.
  Gerechnet wird affin mod N, und jede Inversion verlangt eine Einheit mod N;
  damit gilt jedes Zwischenergebnis gleichzeitig modulo jedes Primteilers von N.
  Ist q prim, so ist N prim: fuer jeden Primteiler l von N hat s*P mod l die
  Ordnung q, also q <= #E(F_l) <= (sqrt(l) + 1)^2. Waere N zusammengesetzt, gaebe
  es l <= sqrt(N) und damit q <= (N^(1/4) + 1)^2 - Widerspruch.
  Das q eines Schritts ist das N des naechsten. Das letzte q ist < 2^64 und wird
  mit Miller-Rabin zu den Basen 2..37 entschieden; das ist fuer alle N < 2^64
  deterministisch (die Basen genuegen bis ueber 3 * 10^23).

Zertifikate erzeugen: ecpp_cert.py (braucht PARI). Zum PRUEFEN braucht es PARI nicht.

Beispiel:
  python3 order_proof.py
  python3 order_proof.py --params ../params/ck521r1.json --certs ../params/ck521r1-ecpp.json --self-test
"""
import argparse
import copy
import json
import math
import os
import sys

MR_BASES = (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37)
LIMIT64 = 1 << 64


class Invalid(Exception):
    """Eine Bedingung des Beweises bzw. Zertifikats ist verletzt."""


# --- Primzahltest unterhalb 2^64 (deterministisch) --------------------------

def is_prime_64(n):
    if n >= LIMIT64:
        raise ValueError("is_prime_64 ist nur fuer n < 2^64 definiert")
    if n < 2:
        return False
    for q in MR_BASES:
        if n % q == 0:
            return n == q
    d, r = n - 1, 0
    while d % 2 == 0:
        d //= 2
        r += 1
    for a in MR_BASES:
        x = pow(a, d, n)
        if x == 1 or x == n - 1:
            continue
        for _ in range(r - 1):
            x = x * x % n
            if x == n - 1:
                break
        else:
            return False
    return True


# --- Kurvenarithmetik mod N, affin, jede Inversion muss eine Einheit treffen --

def _inv(v, N):
    v %= N
    if math.gcd(v, N) != 1:
        raise Invalid("Nenner ist keine Einheit mod N")
    return pow(v, -1, N)


def ec_add(P, Q, a, N):
    """P + Q auf y^2 = x^3 + a*x + b mod N; None ist der Punkt im Unendlichen."""
    if P is None:
        return Q
    if Q is None:
        return P
    x1, y1 = P
    x2, y2 = Q
    if x1 == x2:
        if (y1 + y2) % N == 0:
            return None
        if y1 != y2:
            raise Invalid("x1 = x2, aber y1 != +-y2 mod N")
        lam = (3 * x1 * x1 + a) * _inv(2 * y1, N) % N
    else:
        lam = (y2 - y1) * _inv(x2 - x1, N) % N
    x3 = (lam * lam - x1 - x2) % N
    return (x3, (lam * (x1 - x3) - y1) % N)


def ec_mul(k, P, a, N):
    """k*P fuer k >= 0."""
    if k < 0:
        raise ValueError("k < 0")
    R = None
    while k:
        if k & 1:
            R = ec_add(R, P, a, N)
        k >>= 1
        if k:
            P = ec_add(P, P, a, N)
    return R


def on_curve(P, a, b, N):
    x, y = P
    return (y * y - (x * x * x + a * x + b)) % N == 0


# --- exakte Ungleichungen ----------------------------------------------------

def exceeds_gk_bound(q, N):
    """q > (N^(1/4) + 1)^2, exakt: aequivalent zu (sqrt(q) - 1)^4 > N."""
    if q <= 1:
        return False
    c = (q + 1) ** 2 + 4 * q - N
    return c > 0 and c * c > 16 * (q + 1) ** 2 * q


def above_hasse_half(n, p):
    """2n > p + 1 + 2*sqrt(p), exakt."""
    d = 2 * n - p - 1
    return d > 0 and d * d > 4 * p


# --- ECPP-Zertifikat pruefen -------------------------------------------------

def ecpp_step(N, t, s, a, x, y):
    """Ein Schritt: prueft alle Bedingungen und gibt q zurueck. Ist q prim, so ist
    N prim. Wirft Invalid, sobald eine Bedingung verletzt ist."""
    if N < 5 or math.gcd(N, 6) != 1:
        raise Invalid("gcd(N, 6) != 1")
    if t * t >= 4 * N:
        raise Invalid("t^2 >= 4N")
    m = N + 1 - t
    if s <= 0 or m % s != 0:
        raise Invalid("s teilt m nicht")
    q = m // s
    if not exceeds_gk_bound(q, N):
        raise Invalid("q <= (N^(1/4) + 1)^2")
    a %= N
    x %= N
    y %= N
    b = (y * y - x * x * x - a * x) % N
    if math.gcd((4 * pow(a, 3, N) + 27 * b * b) % N, N) != 1:
        raise Invalid("Kurve singulaer modulo eines Teilers von N")
    S = ec_mul(s, (x, y), a, N)
    if S is None:
        raise Invalid("s*P = O")
    if ec_mul(q, S, a, N) is not None:
        raise Invalid("m*P != O")
    return q


def ecpp_verify(N, steps):
    """Beweist N prim anhand der Kette `steps`; gibt die Schrittzahl zurueck.
    Wirft Invalid, sobald eine Bedingung verletzt ist."""
    if N < LIMIT64:
        if steps:
            raise Invalid("N < 2^64 braucht kein Zertifikat")
        if not is_prime_64(N):
            raise Invalid("N < 2^64 ist nicht prim")
        return 0
    if not steps:
        raise Invalid("kein Zertifikat vorhanden")
    cur = N
    for i, st in enumerate(steps, 1):
        try:
            Ni, t, s, a, (x, y) = st
        except (TypeError, ValueError):
            raise Invalid("Schritt %d: Format ist nicht [N, t, s, a, [x, y]]" % i)
        if Ni != cur:
            raise Invalid("Schritt %d: N passt nicht zur Kette" % i)
        try:
            cur = ecpp_step(Ni, t, s, a, x, y)
        except Invalid as e:
            raise Invalid("Schritt %d: %s" % (i, e))
    if cur >= LIMIT64:
        raise Invalid("Kette endet nicht unterhalb von 2^64")
    if not is_prime_64(cur):
        raise Invalid("letztes q ist nicht prim")
    return len(steps)


# --- Ein-/Ausgabe ------------------------------------------------------------

def to_int(v):
    if isinstance(v, bool):
        raise ValueError("bool ist keine Zahl")
    if isinstance(v, int):
        return v
    return int(str(v).strip(), 16)


def load_certs(path):
    data = json.load(open(path))
    certs = {}
    for label, c in data["certs"].items():
        steps = [[to_int(s[0]), to_int(s[1]), to_int(s[2]), to_int(s[3]),
                  [to_int(s[4][0]), to_int(s[4][1])]] for s in c["steps"]]
        certs[label] = (to_int(c["N"]), steps)
    return certs, data.get("generator", "?")


def self_test(certs):
    """Negativtests: der Pruefer muss falsche Eingaben ablehnen."""
    ok = True

    def expect(label, cond):
        nonlocal ok
        ok = ok and bool(cond)
        print("  [%s] %s" % ("OK  " if cond else "FAIL", label))

    primes = [2, 3, 37, 41, 2**31 - 1, 2**61 - 1, 2**64 - 59]
    comps = [0, 1, 4, 561, 37 * 41, 3215031751, 3825123056546413051, 2**64 - 1]
    expect("is_prime_64: bekannte Primzahlen", all(is_prime_64(v) for v in primes))
    expect("is_prime_64: bekannte Nichtprimzahlen (inkl. starker Pseudoprimzahlen)",
           not any(is_prime_64(v) for v in comps))
    expect("GK-Schranke exakt: N = 10^4 -> q = 121 nein, q = 122 ja",
           not exceeds_gk_bound(121, 10**4) and exceeds_gk_bound(122, 10**4))

    # Vollstaendige Suche ueber alle (t, s, a, x, y) zu kleinem N: gezaehlt werden die
    # akzeptierten Schritte mit primem q. Fuer zusammengesetztes N darf es keinen
    # geben (sonst waere der Pruefer unkorrekt); fuer primes N muss es welche geben
    # (Positivkontrolle: die Suche ist nicht leer).
    def accepted_steps(N):
        hits = 0
        for t in range(-2 * math.isqrt(N), 2 * math.isqrt(N) + 1):
            m = N + 1 - t
            for s in range(1, m + 1):
                if m % s or not is_prime_64(m // s):
                    continue
                for a in range(N):
                    for x in range(N):
                        for y in range(N):
                            try:
                                ecpp_step(N, t, s, a, x, y)
                                hits += 1
                            except Invalid:
                                pass
        return hits

    expect("N = 29 (prim): vollstaendige Suche findet gueltige Schritte", accepted_steps(29) > 0)
    for N in (25, 35):
        expect("N = %d (zusammengesetzt): kein Schritt mit primem q akzeptiert (vollstaendige Suche)" % N,
               accepted_steps(N) == 0)

    def rejected(N, steps):
        try:
            ecpp_verify(N, steps)
        except Invalid:
            return True
        return False

    # Manipulationen, die ein gueltiges Zertifikat sicher ungueltig machen (N, t, s).
    # Aenderungen an a, x, y waehlen eine andere Kurve und koennen wieder ein
    # gueltiges Zertifikat ergeben (etwa bei a = 0); sie sind daher kein Negativtest.
    for label, (N, steps) in sorted(certs.items()):
        bad = 0
        total = 0
        for idx in sorted({0, len(steps) // 2, len(steps) - 1}):
            for field in range(3):
                mut = copy.deepcopy(steps)
                mut[idx][field] += 1
                total += 1
                bad += rejected(N, mut)
        expect("%s: %d von %d Manipulationen an N, t, s abgelehnt" % (label, bad, total), bad == total)
        expect("%s: verkuerzte Kette abgelehnt" % label, rejected(N, steps[:-1]))
        expect("%s: Kette fuer N + 2 abgelehnt" % label, rejected(N + 2, steps))
    return ok


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description="Ordnungsbeweis #E = n ohne Punktzaehlung + ECPP-Pruefung.")
    ap.add_argument("--params", default=os.path.join(here, "..", "params", "ck521r1.json"))
    ap.add_argument("--certs", default=os.path.join(here, "..", "params", "ck521r1-ecpp.json"))
    ap.add_argument("--self-test", action="store_true", help="zusaetzlich Negativtests des Pruefers")
    a = ap.parse_args()

    j = json.load(open(a.params))
    p, A, B = to_int(j["p"]), to_int(j["a"]), to_int(j["b"])
    Gx, Gy, n = to_int(j["gx"]), to_int(j["gy"]), to_int(j["n"])
    certs, generator = load_certs(a.certs)

    state = {"ok": True}

    def chk(label, cond, extra=""):
        state["ok"] = state["ok"] and bool(cond)
        print("[%s] %s%s" % ("OK  " if cond else "FAIL", label, ("  -- " + extra) if extra else ""))
        return bool(cond)

    def prime_by_cert(label, name, N):
        if name not in certs:
            return chk("%s prim (ECPP-Zertifikat)" % label, False, "kein Zertifikat '%s'" % name)
        cN, steps = certs[name]
        if cN != N:
            return chk("%s prim (ECPP-Zertifikat)" % label, False, "Zertifikat gehoert zu einer anderen Zahl")
        try:
            k = ecpp_verify(N, steps)
        except Invalid as e:
            return chk("%s prim (ECPP-Zertifikat)" % label, False, str(e))
        return chk("%s prim (ECPP-Zertifikat)" % label, True, "%d Bit, %d Schritte" % (N.bit_length(), k))

    print("# Parameter:   %s" % os.path.relpath(a.params))
    print("# Zertifikate: %s  (%s)" % (os.path.relpath(a.certs), generator))

    # (a), (d): Primalitaet
    p_ok = prime_by_cert("(a) p", "p", p) and p > 3
    n_ok = prime_by_cert("(d) n", "n", n)
    if not p_ok:
        print("\nERGEBNIS: p ist nicht als prim bewiesen - Abbruch.")
        sys.exit(1)

    # (b), (c): Kurve und Punkt
    in_range = all(0 <= v < p for v in (A, B, Gx, Gy))
    chk("Parameter im Bereich 0 <= A, B, Gx, Gy < p", in_range)
    chk("(b) nicht singulaer (4A^3 + 27B^2 != 0 mod p)", (4 * pow(A, 3, p) + 27 * B * B) % p != 0)
    G = (Gx % p, Gy % p)
    g_ok = chk("(c) G liegt auf der Kurve (affin, G != O)", on_curve(G, A, B, p))

    # (e): n*G = O
    try:
        e_ok = chk("(e) n*G = O", g_ok and ec_mul(n, G, A, p) is None)
    except Invalid as e:
        e_ok = chk("(e) n*G = O", False, str(e))

    # (f): Hasse
    t = p + 1 - n
    f_ok = chk("(f) 2n > p + 1 + 2*sqrt(p)", above_hasse_half(n, p), "Spur t hat %d Bit" % abs(t).bit_length())

    order_ok = p_ok and n_ok and in_range and g_ok and e_ok and f_ok
    chk("=> #E(F_p) = n, Kofaktor h = 1", order_ok, "bewiesen ohne Punktzaehlung" if order_ok else "NICHT gefolgert")
    if "h" in j:
        chk("Parameterdatei: h = 1", to_int(j["h"]) == 1)

    # Twist
    nt = p + 1 + t
    t_ok = prime_by_cert("Twist-Ordnung p + 1 + t", "twist", nt)
    chk("=> #E' = p + 1 + t ist prim (Twist-Kofaktor 1)", order_ok and t_ok)
    if p % 4 == 3:
        # unabhaengig von #E + #E' = 2p + 2: dasselbe Argument direkt auf E': y^2 = x^3 + A*x - B
        x = 0
        while True:
            rhs = (x * x * x + A * x - B) % p
            y = pow(rhs, (p + 1) // 4, p)
            if rhs != 0 and y * y % p == rhs:
                break
            x += 1
        try:
            ann = ec_mul(nt, (x, y), A, p) is None
        except Invalid:
            ann = False
        chk("Twist unabhaengig: Punkt (x = %d) auf E', (p + 1 + t)*P' = O, 2n' > p + 1 + 2*sqrt(p)" % x,
            t_ok and ann and above_hasse_half(nt, p))
    else:
        print("[skip] unabhaengiger Twist-Check: nur fuer p = 3 (mod 4) implementiert")

    if a.self_test:
        print("\n# Selbsttest (Negativtests)")
        state["ok"] = self_test(certs) and state["ok"]

    print()
    print("ERGEBNIS:", "ALLE PRUEFUNGEN BESTANDEN" if state["ok"] else "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN")
    sys.exit(0 if state["ok"] else 1)


if __name__ == "__main__":
    main()
