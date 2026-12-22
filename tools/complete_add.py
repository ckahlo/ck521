#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
complete_add.py - prueft die vollstaendige projektive Additionsformel von
Renes, Costello und Batina (EUROCRYPT 2016, Algorithmus 1, allgemeines a) fuer
y^2 = x^3 + a*x + b und zeigt, dass sie auf ck521r1 fuer ALLE Punktpaare gilt:
keine Sonderfaelle fuer Verdopplung, Inverses oder den Punkt im Unendlichen.

Nur Python-Standardbibliothek. Gerechnet wird exakt mit Polynomen ueber Z in
a, b, X1, Y1, Z1, X2, Y2, Z2; Kongruenzen modulo der Kurvengleichungen werden
durch die Ersetzung y_i^2 -> x_i^3 + a*x_i + b entschieden (Normalform).

Was geprueft wird (jede Zeile ist unten ein Check):
  K0  Das Geradeaus-Programm (40 Schritte) berechnet genau die geschlossenen
      Formeln X3, Y3, Z3.
  K1  X3, Y3, Z3 sind bihomogen vom Grad (2, 2) und symmetrisch in P, Q.
  K2  P, Q affin, x1 != x2:  d^2*X3 = Nx*Z3 und d^3*Y3 = Ny*Z3 mit der
      Sehnenregel (Nx/d^2, Ny/d^3), d = x2 - x1; und Z3 = c * (Zaehler der
      y-Koordinate von P - Q).  Also: Z3 = 0 genau dann, wenn P - Q Ordnung 2 hat.
  K3  P = Q affin: dieselben Gleichungen mit der Tangentenregel, und
      Z3 = 8*y1^3.
  K4  Q = -P affin: X3 = Z3 = 0 und Y3 = c' * (Zaehler der y-Koordinate von 2P).
  K5  Q = O = (0 : 1 : 0):  (X3, Y3, Z3) = Y1 * (X1, Y1, Z1); ebenso fuer P = O.

Folgerung (Charakteristik != 2, 3; c, c' Einheiten):
  Hat E(F_p) keinen Punkt der Ordnung 2, so ist y != 0 fuer jeden affinen Punkt,
  und P - Q bzw. 2P haben nie die Ordnung 2. Dann liefert die Formel fuer jedes
  Paar P, Q aus E(F_p) einen von (0, 0, 0) verschiedenen Vektor, der P + Q
  darstellt. Fuer ck521r1 ist #E(F_p) = n eine ungerade Primzahl (order_proof.py),
  also gibt es keinen Punkt der Ordnung 2.

Der Selbsttest (--self-test) rechnet zusaetzlich alle Kurven ueber kleinen
Primkoerpern vollstaendig durch: die Formel versagt genau bei den Paaren, fuer
die P - Q die Ordnung 2 hat, und stimmt sonst mit der Sehnen-/Tangentenregel
ueberein.

Beispiel:
  python3 complete_add.py --self-test
"""
import argparse
import json
import os
import sys

VARS = ("a", "b", "X1", "Y1", "Z1", "X2", "Y2", "Z2")
IDX = {v: i for i, v in enumerate(VARS)}
NV = len(VARS)


# --- exakte Polynome ueber Z: {Exponententupel: Koeffizient} -----------------

class P:
    __slots__ = ("t",)

    def __init__(self, terms=None):
        self.t = {k: v for k, v in (terms or {}).items() if v}

    @staticmethod
    def var(name):
        e = [0] * NV
        e[IDX[name]] = 1
        return P({tuple(e): 1})

    @staticmethod
    def const(c):
        return P({(0,) * NV: c})

    def __add__(self, o):
        o = o if isinstance(o, P) else P.const(o)
        r = dict(self.t)
        for k, v in o.t.items():
            r[k] = r.get(k, 0) + v
        return P(r)

    __radd__ = __add__

    def __neg__(self):
        return P({k: -v for k, v in self.t.items()})

    def __sub__(self, o):
        return self + (-(o if isinstance(o, P) else P.const(o)))

    def __rsub__(self, o):
        return P.const(o) - self

    def __mul__(self, o):
        o = o if isinstance(o, P) else P.const(o)
        r = {}
        for k1, v1 in self.t.items():
            for k2, v2 in o.t.items():
                k = tuple(x + y for x, y in zip(k1, k2))
                r[k] = r.get(k, 0) + v1 * v2
        return P(r)

    __rmul__ = __mul__

    def __pow__(self, n):
        r = P.const(1)
        for _ in range(n):
            r = r * self
        return r

    def is_zero(self):
        return not self.t

    def __eq__(self, o):
        return (self - o).is_zero()

    def subs(self, mapping):
        """Ersetzt Variablen durch Polynome (gleichzeitig)."""
        r = P()
        for k, v in self.t.items():
            term = P.const(v)
            for i, e in enumerate(k):
                if e:
                    base = mapping.get(VARS[i])
                    term = term * ((base if base is not None else P.var(VARS[i])) ** e)
            r = r + term
        return r

    def degree_in(self, names):
        ids = [IDX[n] for n in names]
        return {sum(k[i] for i in ids) for k in self.t}


a, b, X1, Y1, Z1, X2, Y2, Z2 = (P.var(v) for v in VARS)


def nf(f):
    """Normalform modulo y1^2 = x1^3 + a*x1 + b und y2^2 = x2^3 + a*x2 + b
    (fuer affine Punkte: Z1 = Z2 = 1 ist dann bereits eingesetzt)."""
    rhs = {IDX["Y1"]: X1 ** 3 + a * X1 + b, IDX["Y2"]: X2 ** 3 + a * X2 + b}
    while True:
        changed = False
        out = P()
        for k, v in f.t.items():
            hit = next((i for i in rhs if k[i] >= 2), None)
            if hit is None:
                out = out + P({k: v})
            else:
                e = list(k)
                e[hit] -= 2
                out = out + P({tuple(e): v}) * rhs[hit]
                changed = True
        f = out
        if not changed:
            return f


# --- die Formel --------------------------------------------------------------

def rcb_closed(x1, y1, z1, x2, y2, z2, a, b3):
    """Geschlossene Formeln (Renes-Costello-Batina 2016, Abschnitt 3.1)."""
    u = x1 * z2 + x2 * z1
    x3 = (x1 * y2 + x2 * y1) * (y1 * y2 - a * u - b3 * z1 * z2) \
        - (y1 * z2 + y2 * z1) * (a * x1 * x2 + b3 * u - a * a * z1 * z2)
    y3 = (3 * x1 * x2 + a * z1 * z2) * (a * x1 * x2 + b3 * u - a * a * z1 * z2) \
        + (y1 * y2 + a * u + b3 * z1 * z2) * (y1 * y2 - a * u - b3 * z1 * z2)
    z3 = (y1 * z2 + y2 * z1) * (y1 * y2 + a * u + b3 * z1 * z2) \
        + (x1 * y2 + x2 * y1) * (3 * x1 * x2 + a * z1 * z2)
    return x3, y3, z3


def rcb_add(x1, y1, z1, x2, y2, z2, a, b3):
    """Algorithmus 1 (Renes-Costello-Batina 2016): 12 M + 3 m_a + 2 m_3b + 23 a.
    Funktioniert mit jedem Ring-Typ (Polynome, ganze Zahlen mod p)."""
    t0 = x1 * x2
    t1 = y1 * y2
    t2 = z1 * z2
    t3 = x1 + y1
    t4 = x2 + y2
    t3 = t3 * t4
    t4 = t0 + t1
    t3 = t3 - t4
    t4 = x1 + z1
    t5 = x2 + z2
    t4 = t4 * t5
    t5 = t0 + t2
    t4 = t4 - t5
    t5 = y1 + z1
    x3 = y2 + z2
    t5 = t5 * x3
    x3 = t1 + t2
    t5 = t5 - x3
    z3 = a * t4
    x3 = b3 * t2
    z3 = x3 + z3
    x3 = t1 - z3
    z3 = t1 + z3
    y3 = x3 * z3
    t1 = t0 + t0
    t1 = t1 + t0
    t2 = a * t2
    t4 = b3 * t4
    t1 = t1 + t2
    t2 = t0 - t2
    t2 = a * t2
    t4 = t4 + t2
    t0 = t1 * t4
    y3 = y3 + t0
    t0 = t5 * t4
    x3 = t3 * x3
    x3 = x3 - t0
    t0 = t3 * t1
    z3 = t5 * z3
    z3 = z3 + t0
    return x3, y3, z3


# --- symbolische Checks ------------------------------------------------------

def proportional(f, g):
    """Sucht eine ganze Zahl c != 0 mit f = c*g (als Polynome); sonst None."""
    if f.is_zero() or g.is_zero():
        return None
    k = next(iter(g.t))
    if k not in f.t or f.t[k] % g.t[k]:
        return None
    c = f.t[k] // g.t[k]
    return c if (f - c * g).is_zero() else None


def symbolic_checks(chk):
    b3 = 3 * b
    X3, Y3, Z3 = rcb_add(X1, Y1, Z1, X2, Y2, Z2, a, b3)
    cX, cY, cZ = rcb_closed(X1, Y1, Z1, X2, Y2, Z2, a, b3)
    chk("K0 Geradeaus-Programm = geschlossene Formeln", X3 == cX and Y3 == cY and Z3 == cZ,
        "%d / %d / %d Terme" % (len(X3.t), len(Y3.t), len(Z3.t)))

    bihom = all(f.degree_in(("X1", "Y1", "Z1")) == {2} and f.degree_in(("X2", "Y2", "Z2")) == {2}
                for f in (X3, Y3, Z3))
    swap = {"X1": X2, "Y1": Y2, "Z1": Z2, "X2": X1, "Y2": Y1, "Z2": Z1}
    sym = all(f.subs(swap) == f for f in (X3, Y3, Z3))
    chk("K1 bihomogen vom Grad (2, 2) und symmetrisch in P, Q", bihom and sym)

    consts = {}
    one = P.const(1)

    # K2: P, Q affin, x1 != x2
    aff = {"Z1": one, "Z2": one}
    x3, y3, z3 = (f.subs(aff) for f in (X3, Y3, Z3))
    d = X2 - X1
    lam = Y2 - Y1                      # Steigung = lam / d
    nx = lam * lam - (X1 + X2) * d * d
    ny = lam * (X1 * d * d - nx) - Y1 * d ** 3
    lamD = -Y2 - Y1                    # P - Q = P + (x2, -y2)
    nxD = lamD * lamD - (X1 + X2) * d * d
    nyD = lamD * (X1 * d * d - nxD) - Y1 * d ** 3
    ok = nf(d * d * x3 - nx * z3).is_zero() and nf(d ** 3 * y3 - ny * z3).is_zero()
    c = proportional(nf(z3), nf(nyD))
    consts["c (K2)"] = c
    chk("K2 Sehnenregel: d^2*X3 = Nx*Z3, d^3*Y3 = Ny*Z3; Z3 = c * Zaehler(y(P - Q))",
        ok and c is not None, "c = %s" % c)

    # K3: Verdopplung
    dbl = {"Z1": one, "Z2": one, "X2": X1, "Y2": Y1}
    x3, y3, z3 = (f.subs(dbl) for f in (X3, Y3, Z3))
    dd = 2 * Y1
    lam2 = 3 * X1 * X1 + a
    nx2 = lam2 * lam2 - 2 * X1 * dd * dd
    ny2 = lam2 * (X1 * dd * dd - nx2) - Y1 * dd ** 3
    ok = nf(dd * dd * x3 - nx2 * z3).is_zero() and nf(dd ** 3 * y3 - ny2 * z3).is_zero()
    c3 = proportional(nf(z3), nf(Y1 ** 3))
    consts["Z3/y1^3 (K3)"] = c3
    chk("K3 Tangentenregel: (2y)^2*X3 = Nx*Z3, (2y)^3*Y3 = Ny*Z3; Z3 = 8*y1^3",
        ok and c3 == 8, "Z3 = %s * y1^3" % c3)

    # K4: Q = -P
    neg = {"Z1": one, "Z2": one, "X2": X1, "Y2": -Y1}
    x3, y3, z3 = (f.subs(neg) for f in (X3, Y3, Z3))
    c4 = proportional(nf(y3), nf(ny2))
    consts["c' (K4)"] = c4
    chk("K4 Q = -P: X3 = Z3 = 0, Y3 = c' * Zaehler(y(2P))",
        nf(x3).is_zero() and nf(z3).is_zero() and c4 is not None, "c' = %s" % c4)

    # K5: neutrales Element O = (0 : 1 : 0)
    zero = P.const(0)
    q_inf = {"X2": zero, "Y2": one, "Z2": zero}
    p_inf = {"X1": zero, "Y1": one, "Z1": zero}
    r1 = [f.subs(q_inf) for f in (X3, Y3, Z3)]
    r2 = [f.subs(p_inf) for f in (X3, Y3, Z3)]
    chk("K5 P + O = Y1*(X1, Y1, Z1) und O + Q = Y2*(X2, Y2, Z2)",
        r1 == [X1 * Y1, Y1 * Y1, Z1 * Y1] and r2 == [X2 * Y2, Y2 * Y2, Z2 * Y2])
    return consts


# --- vollstaendige Suche ueber kleine Koerper --------------------------------

def exhaustive(q):
    """Alle Kurven und alle projektiven Punktpaare ueber F_q.
    Rueckgabe: (Kurven, Kurven ohne 2-Torsion, Paare, Ausnahmen, Fehler)."""
    curves = odd = pairs = exceptional = errors = 0
    for A in range(q):
        for B in range(q):
            if (4 * A ** 3 + 27 * B * B) % q == 0:
                continue
            curves += 1
            pts = [None] + [(x, y) for x in range(q) for y in range(q)
                            if (y * y - x ** 3 - A * x - B) % q == 0]

            def add(Pt, Qt):
                if Pt is None:
                    return Qt
                if Qt is None:
                    return Pt
                (x1, y1), (x2, y2) = Pt, Qt
                if x1 == x2:
                    if (y1 + y2) % q == 0:
                        return None
                    lam = (3 * x1 * x1 + A) * pow(2 * y1, -1, q) % q
                else:
                    lam = (y2 - y1) * pow(x2 - x1, -1, q) % q
                x3 = (lam * lam - x1 - x2) % q
                return (x3, (lam * (x1 - x3) - y1) % q)

            has2 = any(pt is not None and pt[1] == 0 for pt in pts)
            odd += not has2
            for i, Pt in enumerate(pts):
                for j, Qt in enumerate(pts):
                    pairs += 1
                    # projektive Vertreter mit verschiedenen Skalierungen
                    s1, s2 = 1 + (i % (q - 1)), 1 + (j % (q - 1))
                    p1 = (0, s1, 0) if Pt is None else (Pt[0] * s1 % q, Pt[1] * s1 % q, s1)
                    p2 = (0, s2, 0) if Qt is None else (Qt[0] * s2 % q, Qt[1] * s2 % q, s2)
                    x3, y3, z3 = (v % q for v in rcb_add(*p1, *p2, A, 3 * B % q))
                    negQ = None if Qt is None else (Qt[0], (-Qt[1]) % q)
                    D = add(Pt, negQ)
                    order2 = D is not None and D[1] == 0
                    if (x3, y3, z3) == (0, 0, 0):
                        exceptional += 1
                        errors += not order2
                        continue
                    errors += order2
                    S = add(Pt, Qt)
                    if S is None:
                        errors += not (x3 == 0 and z3 == 0 and y3 != 0)
                    else:
                        errors += z3 == 0 or (x3 - S[0] * z3) % q != 0 or (y3 - S[1] * z3) % q != 0
                    if not has2 and (x3, y3, z3) == (0, 0, 0):
                        errors += 1
    return curves, odd, pairs, exceptional, errors


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description="Vollstaendigkeit der RCB-Additionsformel fuer ck521r1.")
    ap.add_argument("--params", default=os.path.join(here, "..", "params", "ck521r1.json"))
    ap.add_argument("--self-test", action="store_true", help="zusaetzlich vollstaendige Suche ueber kleine Koerper")
    args = ap.parse_args()

    state = {"ok": True}

    def chk(label, cond, extra=""):
        state["ok"] = state["ok"] and bool(cond)
        print("[%s] %s%s" % ("OK  " if cond else "FAIL", label, ("  -- " + extra) if extra else ""))

    consts = symbolic_checks(chk)

    j = json.load(open(args.params))
    p, n = int(j["p"], 16), int(j["n"], 16)
    A, B = int(j["a"], 16), int(j["b"], 16)
    Gx, Gy = int(j["gx"], 16), int(j["gy"], 16)
    units = all(v is not None and v % p != 0 for v in consts.values())
    chk("ck521r1: p > 3 und die Konstanten %s sind Einheiten mod p"
        % ", ".join("%s = %s" % kv for kv in consts.items()), p > 3 and p % 2 == 1 and p % 3 != 0 and units)
    chk("ck521r1: n ungerade (mit #E = n aus order_proof.py: kein Punkt der Ordnung 2)", n % 2 == 1)

    # Stichprobe auf der echten Kurve: 2G, 3G = 2G + G, G + (-G), G + O
    def aff(Pt):
        x, y, z = Pt
        zi = pow(z, -1, p)
        return (x * zi % p, y * zi % p)
    b3 = 3 * B % p
    G = (Gx, Gy, 1)
    G2 = tuple(v % p for v in rcb_add(*G, *G, A, b3))
    G3 = tuple(v % p for v in rcb_add(*G2, *G, A, b3))
    lam = (3 * Gx * Gx + A) * pow(2 * Gy, -1, p) % p
    x2 = (lam * lam - 2 * Gx) % p
    y2 = (lam * (Gx - x2) - Gy) % p
    lam = (Gy - y2) * pow(Gx - x2, -1, p) % p
    x3 = (lam * lam - x2 - Gx) % p
    y3 = (lam * (x2 - x3) - y2) % p
    inv = tuple(v % p for v in rcb_add(*G, Gx, (-Gy) % p, 1, A, b3))
    idn = tuple(v % p for v in rcb_add(*G, 0, 1, 0, A, b3))
    chk("ck521r1: 2G, 3G, G + (-G) = O und G + O = G mit der Formel",
        aff(G2) == (x2, y2) and aff(G3) == (x3, y3) and inv[0] == 0 and inv[2] == 0 and inv[1] != 0
        and aff(idn) == (Gx, Gy))

    chk("=> die Formel ist auf ck521r1 vollstaendig (alle Paare aus E(F_p), keine Ausnahmen)", state["ok"])

    if args.self_test:
        print("\n# Selbsttest: alle Kurven und Punktpaare ueber kleinen Koerpern")
        for q in (5, 7, 11, 13):
            curves, odd, pairs, exc, err = exhaustive(q)
            chk("F_%d: %d Kurven (%d ohne 2-Torsion), %d Paare, %d Ausnahmen, alle genau bei Ordnung(P - Q) = 2"
                % (q, curves, odd, pairs, exc), err == 0, "" if err == 0 else "%d Fehler" % err)

    print()
    print("ERGEBNIS:", "ALLE PRUEFUNGEN BESTANDEN" if state["ok"] else "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN")
    sys.exit(0 if state["ok"] else 1)


if __name__ == "__main__":
    main()
