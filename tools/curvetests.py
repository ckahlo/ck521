#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
curvetests.py — Funktionale Tests fuer kurze Weierstrass-Kurven (y^2 = x^3 + A*x + B mod p).

Zweck: Ergaenzt den strukturellen Zertifizierer verify521.py um *operative* Checks.
       verify521 beweist Struktur (n prim, nicht anomal/supersingulaer, Einbettungsgrad,
       Twist, #E = n). curvetests beweist, dass die Kurve als Gruppe fuer ECDH/ECDSA
       funktioniert und der angegebene Generator die erwartete Ordnung hat.

Checks:
  1. G liegt auf der Kurve
  2. n * G = O  (Ordnung des Generators teilt n; mit n prim => ord(G) = n)
  3. Punkt-Arithmetik-Sanity:  (n+1)*G = G,  (n-1)*G = -G,  2*G = G+G
  4. (optional, --count) Kofaktor via ellcard:  #E = n   (langsam bei 521 Bit!)
  5. ECDH-Roundtrip:  dA*(dB*G) = dB*(dA*G)
  6. ECDSA: r,s != 0; verify akzeptiert gueltige Signatur; verify lehnt manipulierte ab
  7. (optional, --kat) deterministische Vektoren zum Vergleich ueber Maschinen hinweg

Benoetigt: cypari2  (PARI/GP-Anbindung).

Beispiel:
  python3 curvetests.py \
    --p 1f84..8f8f --A b90c..f981 --B 2a2a2 --n 1f84..6703 --gx 0 --gy 8d49..3938 \
    --label minimal-b --kat

Hash fuer ECDSA: SHA-512 (512 Bit < 521 => keine Linkstrunkierung noetig).
Hinweis: Die KAT-Nonce ist deterministisch aus einem festen Seed abgeleitet (reproduzierbar),
         aber NICHT RFC 6979. Die Vektoren dienen dem Maschinenvergleich, nicht der Konformitaet.
"""
import argparse
import hashlib
import json
import secrets
import sys


def parse_int(s):
    """Hex (mit/ohne 0x) oder dezimal."""
    s = str(s).strip()
    if s.lower().startswith("0x"):
        return int(s, 16)
    # Default: Hex, wie in den Kurvendefinitionen ueblich.
    try:
        return int(s, 16)
    except ValueError:
        return int(s, 10)


def sha512_int(msg: bytes) -> int:
    return int.from_bytes(hashlib.sha512(msg).digest(), "big")


class Curve:
    def __init__(self, pari, p, A, B, n, Gx, Gy):
        self.pari = pari
        self.p, self.A, self.B, self.n = p, A, B, n
        self.E = pari.ellinit([A, B], p)
        self.G = pari([Gx, Gy])

    # --- Gruppenoperationen ---
    def mul(self, P, k):
        return self.pari.ellmul(self.E, P, int(k))

    def add(self, P, Q):
        return self.pari.elladd(self.E, P, Q)

    def neg(self, P):
        return self.pari.ellneg(self.E, P)

    def on_curve(self, P) -> bool:
        return bool(self.pari.ellisoncurve(self.E, P))

    # --- Punkt-Vergleich (numerisch, nicht per String!) ---
    def is_inf(self, P) -> bool:
        return str(P) == "[0]"

    def xy(self, P):
        if self.is_inf(P):
            return None
        return (int(self.pari.component(P, 1)), int(self.pari.component(P, 2)))

    def eq(self, P, Q) -> bool:
        ip, iq = self.is_inf(P), self.is_inf(Q)
        if ip or iq:
            return ip and iq
        return self.xy(P) == self.xy(Q)


# --- ECDSA (kurze Weierstrass, SEC1-Stil) ---
def ecdsa_sign(cv: Curve, d: int, msg: bytes, k: int):
    n = cv.n
    e = sha512_int(msg) % n
    R = cv.mul(cv.G, k)
    r = cv.xy(R)[0] % n
    if r == 0:
        raise ValueError("r == 0 (anderes k waehlen)")
    s = (pow(k, -1, n) * (e + r * d)) % n
    if s == 0:
        raise ValueError("s == 0 (anderes k waehlen)")
    return r, s


def ecdsa_verify(cv: Curve, Q, msg: bytes, r: int, s: int) -> bool:
    n = cv.n
    if not (1 <= r < n and 1 <= s < n):
        return False
    e = sha512_int(msg) % n
    w = pow(s, -1, n)
    u1 = (e * w) % n
    u2 = (r * w) % n
    X = cv.add(cv.mul(cv.G, u1), cv.mul(Q, u2))
    if cv.is_inf(X):
        return False
    return (cv.xy(X)[0] % n) == r


def det_scalar(cv: Curve, tag: bytes) -> int:
    """Deterministischer Skalar in [1, n-1] aus festem Seed (reproduzierbar)."""
    return (sha512_int(b"CK-KAT/" + tag) % (cv.n - 1)) + 1


def run_tests(cv: Curve, label: str, do_count: bool, do_kat: bool):
    results = []

    def chk(name, ok):
        results.append((name, bool(ok)))
        print(f"  [{'PASS' if ok else 'FAIL'}] {name}")

    print(f"== Funktionale Tests: {label} ==")
    print(f"   p  Bits: {cv.p.bit_length()}   n Bits: {cv.n.bit_length()}")

    # 1. G auf Kurve
    chk("G liegt auf der Kurve", cv.on_curve(cv.G))

    # 2. n*G = O
    chk("n*G = O (Ordnung teilt n)", cv.is_inf(cv.mul(cv.G, cv.n)))

    # 3. Punkt-Arithmetik
    chk("(n+1)*G = G", cv.eq(cv.mul(cv.G, cv.n + 1), cv.G))
    chk("(n-1)*G = -G", cv.eq(cv.mul(cv.G, cv.n - 1), cv.neg(cv.G)))
    chk("2*G = G+G", cv.eq(cv.mul(cv.G, 2), cv.add(cv.G, cv.G)))

    # 4. Kofaktor (optional, langsam)
    if do_count:
        card = int(cv.pari.ellcard(cv.E))
        chk(f"Kofaktor 1: #E = n", card == cv.n)
    else:
        print("  [skip] Kofaktor-Check (#E=n) uebersprungen -- via verify521 / --count")

    # 5. ECDH
    dA = secrets.randbelow(cv.n - 1) + 1
    dB = secrets.randbelow(cv.n - 1) + 1
    QA = cv.mul(cv.G, dA)
    QB = cv.mul(cv.G, dB)
    sAB = cv.mul(QB, dA)
    sBA = cv.mul(QA, dB)
    chk("ECDH-Roundtrip (dA*QB = dB*QA)", cv.eq(sAB, sBA) and not cv.is_inf(sAB))

    # 6. ECDSA
    d = secrets.randbelow(cv.n - 1) + 1
    Q = cv.mul(cv.G, d)
    msg = b"ck521 functional test vector"
    k = secrets.randbelow(cv.n - 1) + 1
    r, s = ecdsa_sign(cv, d, msg, k)
    chk("ECDSA: r,s != 0", r != 0 and s != 0)
    chk("ECDSA: verify akzeptiert gueltige Signatur", ecdsa_verify(cv, Q, msg, r, s))
    chk("ECDSA: verify lehnt manipulierte Nachricht ab",
        not ecdsa_verify(cv, Q, msg + b"!", r, s))

    # 7. KAT (optional, deterministisch)
    if do_kat:
        print("-- Deterministische KAT-Vektoren (SHA-512; Nonce aus festem Seed, NICHT RFC6979) --")
        dk = det_scalar(cv, b"d/" + label.encode())
        kk = det_scalar(cv, b"k/" + label.encode())
        Qk = cv.mul(cv.G, dk)
        rk, sk = ecdsa_sign(cv, dk, msg, kk)
        ok_kat = ecdsa_verify(cv, Qk, msg, rk, sk)
        # ECDH-KAT
        ek = det_scalar(cv, b"ecdh-a/" + label.encode())
        fk = det_scalar(cv, b"ecdh-b/" + label.encode())
        shared = cv.mul(cv.mul(cv.G, fk), ek)
        kat = {
            "label": label,
            "msg_utf8": msg.decode(),
            "ecdsa_d": hex(dk),
            "ecdsa_Qx": hex(cv.xy(Qk)[0]),
            "ecdsa_Qy": hex(cv.xy(Qk)[1]),
            "ecdsa_k": hex(kk),
            "ecdsa_r": hex(rk),
            "ecdsa_s": hex(sk),
            "ecdh_shared_x": hex(cv.xy(shared)[0]),
        }
        print(json.dumps(kat, indent=2))
        chk("KAT: ECDSA verify der deterministischen Signatur", ok_kat)

    passed = sum(1 for _, ok in results if ok)
    total = len(results)
    print(f"== Ergebnis {label}: {passed}/{total} bestanden "
          f"=> {'ALLE NOMINAL' if passed == total else 'FEHLGESCHLAGEN'} ==")
    return passed == total


def load_curve_from_json(pari, path, index):
    with open(path, "r") as f:
        data = json.load(f)
    rec = data[index] if isinstance(data, list) else data
    def pick(*names):
        for nm in names:
            if nm in rec:
                return rec[nm]
        raise KeyError(f"keines von {names} im JSON-Record")
    p = parse_int(pick("p"))
    A = parse_int(pick("A", "a"))
    B = parse_int(pick("B", "b"))
    n = parse_int(pick("n", "order"))
    Gx = parse_int(pick("Gx", "gx"))
    Gy = parse_int(pick("Gy", "gy"))
    return Curve(pari, p, A, B, n, Gx, Gy)


def main():
    ap = argparse.ArgumentParser(description="Funktionale ECDH/ECDSA-Tests fuer kurze Weierstrass-Kurven.")
    ap.add_argument("--p"); ap.add_argument("--A"); ap.add_argument("--B")
    ap.add_argument("--n"); ap.add_argument("--gx"); ap.add_argument("--gy")
    ap.add_argument("--json", help="JSON mit Kurvendefinition(en)")
    ap.add_argument("--index", type=int, default=0, help="Index bei JSON-Liste")
    ap.add_argument("--label", default="curve")
    ap.add_argument("--count", action="store_true", help="Kofaktor via ellcard pruefen (langsam!)")
    ap.add_argument("--kat", action="store_true", help="deterministische KAT-Vektoren ausgeben")
    ap.add_argument("--mem-gb", type=float, default=1.0, help="PARI-Stack-Obergrenze in GB")
    args = ap.parse_args()

    import cypari2
    pari = cypari2.Pari()
    pari.allocatemem(1 << 28, int(args.mem_gb * (1 << 30)), silent=True)

    if args.json:
        cv = load_curve_from_json(pari, args.json, args.index)
    else:
        missing = [k for k in ("p", "A", "B", "n", "gx", "gy") if getattr(args, k) is None]
        if missing:
            ap.error(f"fehlende Parameter: {missing} (oder --json nutzen)")
        cv = Curve(pari, parse_int(args.p), parse_int(args.A), parse_int(args.B),
                   parse_int(args.n), parse_int(args.gx), parse_int(args.gy))

    ok = run_tests(cv, args.label, args.count, args.kat)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
