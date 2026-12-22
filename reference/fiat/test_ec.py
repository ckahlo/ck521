#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
test_ec.py - Test der Referenz-Punktarithmetik ck521r1_ec.c (vollstaendige
Addition nach Renes-Costello-Batina auf der fiat-crypto-Feldarithmetik) gegen
eine unabhaengige Python-Referenz (affine Sehnen-/Tangentenregel mit ganzen
Zahlen) und gegen die Known-Answer-Vektoren aus ../../test-vectors/.

Geprueft je Wortbreite (64 und 32 Bit):
  - Addition fuer Zufallspaare, auch mit projektiven Eingaben (Z != 1)
  - die Faelle ohne Sonderbehandlung: P + P, P + (-P), P + O, O + P, O + O
  - Skalarmultiplikation: 0, 1, 2, n - 1, n, n + 1, 2^520, 2^521 - 1, Zufall
  - Punktvalidierung: Koordinate >= p und Punkt neben der Kurve werden abgelehnt
  - KAT: Q = d*G (ECDSA-Schluesselpaar) und ECDH-Geheimnis; ECDH-Symmetrie

Benoetigt: Python 3 und einen C-Compiler (cc/gcc/clang).

Beispiel:
  python3 test_ec.py
  python3 test_ec.py --width 32 --n 50
"""
import argparse
import ctypes
import hashlib
import json
import os
import random
import subprocess
import sys
import tempfile

NB = 66


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description="Test der Punktarithmetik ck521r1_ec.c.")
    ap.add_argument("--width", choices=["64", "32", "both"], default="both")
    ap.add_argument("--n", type=int, default=200, help="Anzahl Zufallsfaelle je Gruppe")
    ap.add_argument("--seed", type=int, default=521)
    ap.add_argument("--cc", default=os.environ.get("CC", "cc"))
    ap.add_argument("--params", default=os.path.join(here, "..", "..", "params", "ck521r1.json"))
    ap.add_argument("--kat", default=os.path.join(here, "..", "..", "test-vectors", "ck521r1-kat.json"))
    a = ap.parse_args()

    j = json.load(open(a.params))
    p, A, B, n = (int(j[k], 16) for k in ("p", "a", "b", "n"))
    G = (int(j["gx"], 16), int(j["gy"], 16))
    kat = json.load(open(a.kat))

    # --- Python-Referenz: affin, None = Punkt im Unendlichen -----------------
    def add(P, Q):
        if P is None:
            return Q
        if Q is None:
            return P
        (x1, y1), (x2, y2) = P, Q
        if x1 == x2:
            if (y1 + y2) % p == 0:
                return None
            lam = (3 * x1 * x1 + A) * pow(2 * y1, -1, p) % p
        else:
            lam = (y2 - y1) * pow(x2 - x1, -1, p) % p
        x3 = (lam * lam - x1 - x2) % p
        return (x3, (lam * (x1 - x3) - y1) % p)

    def mul(k, P):
        R = None
        while k:
            if k & 1:
                R = add(R, P)
            P = add(P, P)
            k >>= 1
        return R

    def neg(P):
        return None if P is None else (P[0], (-P[1]) % p)

    def le(v):
        return (ctypes.c_uint8 * NB)(*v.to_bytes(NB, "little"))

    ok_all = True
    for width in ([64, 32] if a.width == "both" else [int(a.width)]):
        state = {"ok": True}

        def chk(label, cond, extra=""):
            state["ok"] = state["ok"] and bool(cond)
            print("[%s] %s%s" % ("OK  " if cond else "FAIL", label, ("  -- " + extra) if extra else ""))

        print("# %d Bit" % width)
        with tempfile.TemporaryDirectory() as tmp:
            lib_path = os.path.join(tmp, "libck521ec%d.so" % width)
            r = subprocess.run([a.cc, "-O2", "-shared", "-fPIC", "-DCK521_WORD=%d" % width, "-o", lib_path,
                                os.path.join(here, "ck521r1_ec.c")], capture_output=True, text=True)
            if r.returncode != 0:
                sys.exit("Uebersetzen fehlgeschlagen:\n" + r.stderr[-3000:])
            lib = ctypes.CDLL(lib_path)
            psize = 3 * ((521 + width - 1) // width) * (width // 8)

            def new():
                return ctypes.create_string_buffer(psize)

            def c_from(P):
                """Python-Punkt -> C-Punkt (None -> Punkt im Unendlichen)."""
                r_ = new()
                if P is None:
                    lib.ck521r1_point_infinity(r_)
                else:
                    assert lib.ck521r1_point_from_affine(r_, le(P[0]), le(P[1])) == 1
                return r_

            def c_to(Pc):
                x, y = (ctypes.c_uint8 * NB)(), (ctypes.c_uint8 * NB)()
                if lib.ck521r1_point_to_affine(x, y, Pc) == 0:
                    return None
                return (int.from_bytes(bytes(x), "little"), int.from_bytes(bytes(y), "little"))

            def c_add(Pc, Qc):
                r_ = new()
                lib.ck521r1_point_add(r_, Pc, Qc)
                return r_

            def c_mul(k, Pc):
                r_ = new()
                lib.ck521r1_scalar_mul(r_, le(k), Pc)
                return r_

            rng = random.Random(a.seed + width)
            g = new()
            lib.ck521r1_point_generator(g)
            chk("Generator: affine Koordinaten = (Gx, Gy)", c_to(g) == G)

            pts = [mul(rng.randrange(1, n), G) for _ in range(a.n)]
            bad = sum(c_to(c_add(c_from(P), c_from(Q))) != add(P, Q) for P, Q in zip(pts, pts[1:] + pts[:1]))
            chk("Addition: %d Zufallspaare" % len(pts), bad == 0, "" if bad == 0 else "%d Abweichungen" % bad)

            # projektive Eingaben: Ergebnisse frueherer Additionen (Z != 1) weiterverwenden
            bad = 0
            acc_c, acc = c_from(pts[0]), pts[0]
            for P in pts[1:]:
                acc_c = c_add(acc_c, c_add(c_from(P), acc_c))      # acc = acc + (P + acc)
                acc = add(acc, add(P, acc))
                bad += c_to(acc_c) != acc
            chk("Addition mit projektiven Eingaben (Kette aus %d Schritten)" % (len(pts) - 1), bad == 0,
                "" if bad == 0 else "%d Abweichungen" % bad)

            sub = pts[:max(10, a.n // 4)]
            o = c_from(None)
            bad = sum(c_to(c_add(c_from(P), c_from(P))) != add(P, P) for P in sub)
            chk("P + P = 2P ohne Sonderfall (%d Punkte)" % len(sub), bad == 0)
            bad = sum(c_to(c_add(c_from(P), c_from(neg(P)))) is not None for P in sub)
            chk("P + (-P) = O (%d Punkte)" % len(sub), bad == 0)
            bad = sum(c_to(c_add(c_from(P), o)) != P or c_to(c_add(o, c_from(P))) != P for P in sub)
            chk("P + O = O + P = P (%d Punkte)" % len(sub), bad == 0)
            chk("O + O = O", c_to(c_add(o, o)) is None)

            ks = [0, 1, 2, 3, n - 1, n, n + 1, 1 << 520, (1 << 521) - 1, (n - 1) // 2, (n + 1) // 2]
            ks += [rng.randrange(1 << 521) for _ in range(max(10, a.n // 5))]
            bad = sum(c_to(c_mul(k, g)) != mul(k % n, G) for k in ks)
            chk("Skalarmultiplikation k*G: %d Werte (inkl. 0, n - 1, n, n + 1, 2^521 - 1)" % len(ks), bad == 0,
                "" if bad == 0 else "%d Abweichungen" % bad)
            bad = sum(c_to(c_mul(k, c_from(P))) != mul(k % n, P)
                      for k, P in zip(ks[-10:], pts[:10]))
            chk("Skalarmultiplikation k*P fuer Zufallspunkte (10 Werte)", bad == 0)

            # Validierung
            tmp_pt = new()
            Px, Py = pts[0]
            rej = [lib.ck521r1_point_from_affine(tmp_pt, le(x), le(y)) == 0 for x, y in
                   ((p, Py), (Px, p), (Px + p, Py) if Px + p < (1 << 528) else (p, Py), (Px, (Py + 1) % p),
                    ((Px + 1) % p, Py), ((1 << 528) - 1, Py), (0, 0))]
            chk("Punktvalidierung: Koordinate >= p und Punkte neben der Kurve abgelehnt (%d Faelle)" % len(rej),
                all(rej) and lib.ck521r1_point_from_affine(tmp_pt, le(Px), le(Py)) == 1)

            # KAT
            label = kat["label"].encode()

            def det_scalar(tag):
                return (int.from_bytes(hashlib.sha512(b"CK-KAT/" + tag).digest(), "big") % (n - 1)) + 1
            d = int(kat["ecdsa_d"], 16)
            chk("KAT: d*G = (ecdsa_Qx, ecdsa_Qy)",
                c_to(c_mul(d, g)) == (int(kat["ecdsa_Qx"], 16), int(kat["ecdsa_Qy"], 16)))
            ka, kb = det_scalar(b"ecdh-a/" + label), det_scalar(b"ecdh-b/" + label)
            Qa, Qb = c_to(c_mul(ka, g)), c_to(c_mul(kb, g))
            s1, s2 = (ctypes.c_uint8 * NB)(), (ctypes.c_uint8 * NB)()
            r1 = lib.ck521r1_ecdh(s1, le(ka), le(Qb[0]), le(Qb[1]))
            r2 = lib.ck521r1_ecdh(s2, le(kb), le(Qa[0]), le(Qa[1]))
            chk("KAT: ECDH-Geheimnis = ecdh_shared_x, in beiden Richtungen",
                r1 == 1 and r2 == 1 and bytes(s1) == bytes(s2)
                and int.from_bytes(bytes(s1), "little") == int(kat["ecdh_shared_x"], 16))
            chk("ECDH lehnt ungueltigen Gegenpunkt und k = n (Ergebnis O) ab",
                lib.ck521r1_ecdh(s1, le(ka), le(Qb[0]), le((Qb[1] + 1) % p)) == 0
                and lib.ck521r1_ecdh(s1, le(n), le(Qb[0]), le(Qb[1])) == 0)
        ok_all = ok_all and state["ok"]
        print()

    print("ERGEBNIS:", "ALLE PRUEFUNGEN BESTANDEN" if ok_all else "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN")
    sys.exit(0 if ok_all else 1)


if __name__ == "__main__":
    main()
