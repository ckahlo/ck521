#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
ecpp_cert.py - erzeugt ECPP-Primzahlzertifikate (Atkin-Morain, PARI `primecert`)
fuer die drei Primzahlen von ck521r1: p, n und die Twist-Ordnung p + 1 + t.

Ausgabe: JSON im PARI-Format, je Zahl eine Kette von Schritten
[N, t, s, a, [x, y]] (hex). Geprueft wird die Datei OHNE PARI mit order_proof.py.

ECPP ist randomisiert: ein neuer Lauf liefert im Allgemeinen andere, ebenso
gueltige Zertifikate. Massgeblich ist nur, dass order_proof.py sie akzeptiert.

Benoetigt: cypari2 (oder cypari).

Beispiel:
  python3 ecpp_cert.py --params ../params/ck521r1.json --out ../params/ck521r1-ecpp.json
"""
import argparse
import json
import sys

try:
    import cypari2
    pari = cypari2.Pari()
    BINDING = "cypari2 " + getattr(cypari2, "__version__", "?")
except Exception:
    import cypari
    pari = cypari.pari
    BINDING = "cypari " + getattr(cypari, "__version__", "?")


def cert_steps(N):
    """ECPP-Zertifikat fuer N als Liste [N, t, s, a, [x, y]] aus Python-ints."""
    if N < (1 << 64):
        sys.exit("N < 2^64: kein ECPP-Zertifikat noetig (und von PARI nicht erzeugt).")
    c = pari("primecert(%d)" % N)
    if str(c) == "0":
        sys.exit("primecert: N ist NICHT prim: 0x%x" % N)
    if not int(pari.primecertisvalid(c)):
        sys.exit("primecertisvalid lehnt das eigene Zertifikat ab (PARI-Fehler?).")
    steps = []
    for st in c:
        Ni, ti, si, ai = (int(st[k]) for k in range(4))
        x, y = int(st[4][0]), int(st[4][1])
        steps.append([Ni, ti, si, ai, [x, y]])
    return steps


def hx(v):
    return ("-0x%x" % -v) if v < 0 else ("0x%x" % v)


def main():
    ap = argparse.ArgumentParser(description="ECPP-Zertifikate fuer p, n und Twist-Ordnung erzeugen.")
    ap.add_argument("--params", default="../params/ck521r1.json")
    ap.add_argument("--out", default="../params/ck521r1-ecpp.json")
    ap.add_argument("--mem", type=int, default=1_000_000_000, help="PARI-Stack in Byte")
    a = ap.parse_args()
    try:
        pari.allocatemem(a.mem, a.mem, silent=True)
    except TypeError:
        pari.allocatemem(a.mem)

    j = json.load(open(a.params))
    p, n = int(j["p"], 16), int(j["n"], 16)
    t = p + 1 - n
    targets = [("p", p), ("n", n), ("twist", p + 1 + t)]

    version = ".".join(str(int(v)) for v in pari("version()"))
    out = {
        "name": j.get("name", ""),
        "tag": j.get("tag", ""),
        "kind": "ecpp-primality-certificates",
        "format": "PARI primecert: steps [N, t, s, a, [x, y]], hex; "
                  "m = N+1-t, q = m/s, b = y^2-x^3-a*x mod N; q is the next step's N, last q < 2^64",
        "generator": "PARI/GP %s primecert (%s)" % (version, BINDING),
        "certs": {},
    }
    for label, N in targets:
        steps = cert_steps(N)
        out["certs"][label] = {
            "N": hx(N),
            "steps": [[hx(s[0]), hx(s[1]), hx(s[2]), hx(s[3]), [hx(s[4][0]), hx(s[4][1])]] for s in steps],
        }
        print("%-5s %d Bit: %d Schritte" % (label, N.bit_length(), len(steps)))

    with open(a.out, "w") as f:
        json.dump(out, f, indent=1)
        f.write("\n")
    print("geschrieben:", a.out)


if __name__ == "__main__":
    main()
