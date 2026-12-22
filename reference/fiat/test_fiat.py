#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
test_fiat.py - Differentialtest der von fiat-crypto erzeugten Feldarithmetik fuer
ck521r1 (ck521r1_64.c und ck521r1_32.c) gegen Python-Ganzzahlen.

Die erzeugte C-Datei wird unveraendert per #include in einen kleinen Wrapper
gezogen, als Shared Library uebersetzt und ueber ctypes aufgerufen. Geprueft wird
jede erzeugte Funktion gegen ihre Spezifikation aus dem Funktionskommentar:

  add, sub, opp                 Restklassen mod p
  mul, square                   a*b*R^-1 mod p (Montgomery-Produkt)
  to_montgomery, from_montgomery
  nonzero, selectznz
  to_bytes, from_bytes          66 Oktette, little-endian
  set_one, msat                 R mod p bzw. p (saturiert, ein Limb mehr)
  divstep, divstep_precomp      ueber die Inversion nach dem Schema aus
                                fiat-crypto inversion/c/inversion_template.c

Zusaetzlich: die Montgomery-Konstanten m', R, R^2 aus dem Draft-Anhang, und der
Basispunkt (Gy^2 = Gx^3 + A*Gx + B) nur mit den erzeugten Funktionen gerechnet.

Ein Differentialtest ist kein Beweis; er faengt Fehler in der Kette NACH der
bewiesenen Pipeline ab (Ausgabe als C-Text, Compiler), siehe README.md.

Benoetigt: Python 3 und einen C-Compiler (cc/gcc/clang). 64-Bit-Datei: __int128.

Beispiel:
  python3 test_fiat.py                 # 64 und 32 Bit, je 20000 Zufallspaare
  python3 test_fiat.py --width 32 --n 5000
"""
import argparse
import ctypes
import json
import os
import random
import re
import subprocess
import sys
import tempfile

PREFIX = "fiat_ck521r1"
LEN_PRIME = 521
NBYTES = 66

WRAPPER = r"""
#include <stdint.h>
#include "%(src)s"
typedef uint%(w)d_t word;
#define LIMBS %(limbs)d
void w_mul(word *o, const word *a, const word *b) { %(pfx)s_mul(o, a, b); }
void w_square(word *o, const word *a) { %(pfx)s_square(o, a); }
void w_add(word *o, const word *a, const word *b) { %(pfx)s_add(o, a, b); }
void w_sub(word *o, const word *a, const word *b) { %(pfx)s_sub(o, a, b); }
void w_opp(word *o, const word *a) { %(pfx)s_opp(o, a); }
void w_from_montgomery(word *o, const word *a) { %(pfx)s_from_montgomery(o, a); }
void w_to_montgomery(word *o, const word *a) { %(pfx)s_to_montgomery(o, a); }
void w_nonzero(word *o, const word *a) { %(pfx)s_nonzero(o, a); }
void w_selectznz(word *o, unsigned char c, const word *a, const word *b) { %(pfx)s_selectznz(o, c, a, b); }
void w_to_bytes(uint8_t *o, const word *a) { %(pfx)s_to_bytes(o, a); }
void w_from_bytes(word *o, const uint8_t *a) { %(pfx)s_from_bytes(o, a); }
void w_set_one(word *o) { %(pfx)s_set_one(o); }
void w_msat(word *o) { %(pfx)s_msat(o); }
void w_divstep_precomp(word *o) { %(pfx)s_divstep_precomp(o); }

/* Inversion ueber divstep (Bernstein-Yang); Ablauf wie in fiat-crypto
   inversion/c/inversion_template.c (MIT OR Apache-2.0 OR BSD-1-Clause).
   Eingabe g: saturiert, NICHT Montgomery, LIMBS+1 Worte. Ausgabe: Montgomery. */
#define SAT_LIMBS (LIMBS + 1)
#define ITERATIONS (((49 * %(len)d) + 57) / 17)
void w_inverse(word *out, word *g) {
  word precomp[LIMBS], d = 1, f[SAT_LIMBS], v[LIMBS], r[LIMBS], out1;
  word out2[SAT_LIMBS], out3[SAT_LIMBS], out4[LIMBS], out5[LIMBS], h[LIMBS];
  int i, k;
  %(pfx)s_divstep_precomp(precomp);
  %(pfx)s_msat(f);
  %(pfx)s_set_one(r);
  for (k = 0; k < LIMBS; k++) v[k] = 0;
  for (i = 0; i < ITERATIONS - (ITERATIONS %% 2); i += 2) {
    %(pfx)s_divstep(&out1, out2, out3, out4, out5, d, f, g, v, r);
    %(pfx)s_divstep(&d, f, g, v, r, out1, out2, out3, out4, out5);
  }
  if (ITERATIONS %% 2) {
    %(pfx)s_divstep(&out1, out2, out3, out4, out5, d, f, g, v, r);
    for (k = 0; k < LIMBS; k++) v[k] = out4[k];
    for (k = 0; k < SAT_LIMBS; k++) f[k] = out2[k];
  }
  %(pfx)s_opp(h, v);
  %(pfx)s_selectznz(v, (unsigned char)(f[SAT_LIMBS - 1] >> (%(w)d - 1)), v, h);
  %(pfx)s_mul(out, v, precomp);
}
"""


def build(src, width, limbs, cc, tmp):
    wrap = os.path.join(tmp, "wrap%d.c" % width)
    lib = os.path.join(tmp, "libfiat%d.so" % width)
    with open(wrap, "w") as f:
        f.write(WRAPPER % {"src": os.path.abspath(src).replace("\\", "/"), "w": width,
                           "limbs": limbs, "pfx": PREFIX, "len": LEN_PRIME})
    cmd = [cc, "-O2", "-shared", "-fPIC", "-o", lib, wrap]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("Uebersetzen fehlgeschlagen:\n" + r.stderr[-3000:])
    return ctypes.CDLL(lib)


class Field:
    def __init__(self, lib, p, width, limbs):
        self.lib, self.p, self.w, self.n = lib, p, width, limbs
        self.word = ctypes.c_uint64 if width == 64 else ctypes.c_uint32
        self.R = pow(2, width * limbs, p)
        self.Rinv = pow(self.R, -1, p)

    def arr(self, x, n=None):
        n = n or self.n
        mask = (1 << self.w) - 1
        return (self.word * n)(*[(x >> (self.w * i)) & mask for i in range(n)])

    def val(self, a):
        return sum(int(v) << (self.w * i) for i, v in enumerate(a))

    def call(self, name, *args, n_out=None):
        out = (self.word * (n_out or self.n))()
        getattr(self.lib, "w_" + name)(out, *args)
        return self.val(out)

    def op2(self, name, a, b):
        return self.call(name, self.arr(a), self.arr(b))

    def op1(self, name, a):
        return self.call(name, self.arr(a))


def run(width, src, params, spec, n_random, cc, seed):
    limbs = (LEN_PRIME + width - 1) // width
    p = int(params["p"], 16)
    A, B = int(params["a"], 16), int(params["b"], 16)
    Gx, Gy = int(params["gx"], 16), int(params["gy"], 16)
    state = {"ok": True}

    def chk(label, cond, extra=""):
        state["ok"] = state["ok"] and bool(cond)
        print("[%s] %s%s" % ("OK  " if cond else "FAIL", label, ("  -- " + extra) if extra else ""))

    print("# %d Bit, %d Limbs, Quelle: %s" % (width, limbs, os.path.relpath(src)))
    with tempfile.TemporaryDirectory() as tmp:
        F = Field(build(src, width, limbs, cc, tmp), p, width, limbs)
        R, Rinv = F.R, F.Rinv

        # Konstanten
        chk("set_one = R mod p", F.call("set_one") == R)
        chk("msat = p (ein Limb mehr, oberstes 0)", F.call("msat", n_out=limbs + 1) == p)
        chk("to_montgomery(1) = R mod p, to_montgomery(R) = R^2 mod p",
            F.op1("to_montgomery", 1) == R and F.op1("to_montgomery", R) == R * R % p)
        if spec:
            txt = open(spec).read().replace("\\*", "*")
            m = re.search(r"m'\s*=\s*-p\^-1 mod 2\^%d\s*=\s*(0x[0-9a-f]+)" % width, txt)
            r1 = re.search(r"R\s*=\s*2\^%d\s*mod p\s*=\s*(0x[0-9a-f]+)" % (width * limbs), txt)
            r2 = re.search(r"R\^2\s*=\s*2\^%d\s*mod p\s*=\s*(0x[0-9a-f]+)" % (2 * width * limbs), txt)
            if m and r1 and r2:
                chk("Draft-Anhang: m' = -p^-1 mod 2^%d" % width,
                    int(m.group(1), 16) == (-pow(p, -1, 1 << width)) % (1 << width))
                chk("Draft-Anhang: R und R^2 stimmen mit set_one / to_montgomery(R) ueberein",
                    int(r1.group(1), 16) == F.call("set_one") and
                    int(r2.group(1), 16) == F.op1("to_montgomery", R))
            else:
                chk("Draft-Anhang: Konstanten gefunden", False, "Muster nicht im Text")

        # Vektoren: Raender und Zufall
        top = 1 << (width * (limbs - 1))
        edge = sorted({0, 1, 2, 3, p - 1, p - 2, p - 3, R, R - 1, (R + 1) % p, R * R % p,
                       (1 << width) - 1, 1 << width, (1 << 64) - 1, 1 << 64, top - 1, top, top + 1,
                       (1 << 520) - 1, 1 << 520, p >> 1, (p >> 1) + 1, p - (1 << width), p - top} |
                      {(1 << (width * i)) - 1 for i in range(1, limbs)} |
                      {1 << (width * i) for i in range(1, limbs)})
        edge = [e for e in edge if 0 <= e < p]
        rng = random.Random(seed)
        pairs = [(a, b) for a in edge for b in edge] + \
                [(rng.randrange(p), rng.randrange(p)) for _ in range(n_random)]
        bad = {k: 0 for k in ("add", "sub", "opp", "mul", "square", "to_montgomery", "from_montgomery",
                              "nonzero", "selectznz", "to_bytes", "from_bytes")}
        buf = (ctypes.c_uint8 * NBYTES)()
        for a, b in pairs:
            xa, xb = F.arr(a), F.arr(b)
            bad["add"] += F.call("add", xa, xb) != (a + b) % p
            bad["sub"] += F.call("sub", xa, xb) != (a - b) % p
            bad["opp"] += F.call("opp", xa) != (-a) % p
            bad["mul"] += F.call("mul", xa, xb) != a * b * Rinv % p
            bad["square"] += F.call("square", xa) != a * a * Rinv % p
            bad["to_montgomery"] += F.call("to_montgomery", xa) != a * R % p
            bad["from_montgomery"] += F.call("from_montgomery", xa) != a * Rinv % p
            bad["nonzero"] += (F.call("nonzero", xa, n_out=1) != 0) != (a != 0)
            bad["selectznz"] += F.call("selectznz", ctypes.c_ubyte(0), xa, xb) != a or \
                F.call("selectznz", ctypes.c_ubyte(1), xa, xb) != b
            F.lib.w_to_bytes(buf, xa)
            bad["to_bytes"] += bytes(buf) != a.to_bytes(NBYTES, "little")
            bad["from_bytes"] += F.call("from_bytes", (ctypes.c_uint8 * NBYTES)(*a.to_bytes(NBYTES, "little"))) != a
        for k, v in bad.items():
            chk("%-15s %d Vektoren (%d Rand, %d Zufall)" % (k, len(pairs), len(edge) ** 2, n_random), v == 0,
                "" if v == 0 else "%d Abweichungen" % v)

        # Inversion ueber divstep
        inv_in = [e for e in edge if e != 0][:40] + [rng.randrange(1, p) for _ in range(300)]
        nbad = 0
        for a in inv_in:
            out = (F.word * limbs)()
            F.lib.w_inverse(out, F.arr(a, limbs + 1))
            nbad += F.val(out) != pow(a, -1, p) * R % p
        chk("Inversion ueber divstep/divstep_precomp: %d Werte, Ergebnis = a^-1 * R mod p" % len(inv_in),
            nbad == 0, "" if nbad == 0 else "%d Abweichungen" % nbad)

        # Basispunkt nur mit erzeugten Funktionen (Montgomery-Bereich)
        def tom(x):
            return F.op1("to_montgomery", x)
        gx, gy, am, bm = tom(Gx), tom(Gy), tom(A), tom(B)
        lhs = F.op1("square", gy)
        rhs = F.op2("add", F.op2("add", F.op2("mul", F.op1("square", gx), gx), F.op2("mul", am, gx)), bm)
        chk("Basispunkt: Gy^2 = Gx^3 + A*Gx + B (nur erzeugte Funktionen)", lhs == rhs)
    return state["ok"]


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description="Differentialtest der fiat-crypto-Feldarithmetik fuer ck521r1.")
    ap.add_argument("--width", choices=["64", "32", "both"], default="both")
    ap.add_argument("--n", type=int, default=20000, help="Anzahl Zufallspaare")
    ap.add_argument("--seed", type=int, default=521)
    ap.add_argument("--cc", default=os.environ.get("CC", "cc"))
    ap.add_argument("--params", default=os.path.join(here, "..", "..", "params", "ck521r1.json"))
    ap.add_argument("--spec", default=os.path.join(here, "..", "..", "spec", "draft-kahlo-ck521-00.md"),
                    help="Draft-Quelle fuer den Abgleich der Montgomery-Konstanten ('' = ueberspringen)")
    a = ap.parse_args()
    params = json.load(open(a.params))
    ok = True
    for width in ([64, 32] if a.width == "both" else [int(a.width)]):
        src = os.path.join(here, "ck521r1_%d.c" % width)
        if not os.path.exists(src):
            print("[FAIL] %s fehlt" % os.path.relpath(src))
            ok = False
            continue
        ok = run(width, src, params, a.spec if a.spec and os.path.exists(a.spec) else "", a.n, a.cc, a.seed) and ok
        print()
    print("ERGEBNIS:", "ALLE PRUEFUNGEN BESTANDEN" if ok else "MINDESTENS EINE PRUEFUNG FEHLGESCHLAGEN")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
