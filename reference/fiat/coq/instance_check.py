#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""
instance_check.py - prueft die fiat-crypto-Ausgabe fuer ck521r1 (ck521r1_64.c,
ck521r1_32.c) in Coq selbst, fuer genau diese Instanz (m = p, Wortbreite 64/32).

Zwei Pruefungen je Wortbreite:

  cli   Das Kommandozeilenprogramm von fiat-crypto (CLI.v, die Funktion, aus der
        die ausgelieferte Binaerdatei extrahiert wird) wird von Coq mit denselben
        Argumenten ausgewertet. Die so berechnete C-Datei muss Byte fuer Byte mit
        ../ck521r1_<w>.c uebereinstimmen.

  ops   Je C-Funktion eine Coq-Datei (aus Op.v.in):
          - die Synthese laeuft in Coq, Ergebnis: Ausdruck E und C-Zeilen L;
          - der Kern prueft  pipeline = Success E  und  druck(pipeline) = (L, E);
          - fuer Funktionen mit Korrektheitslemma in fiat-crypto: der Satz
            "E erfuellt die Spezifikation fuer dieses m und w", ohne Axiome;
          - L muss genau einmal in ../ck521r1_<w>.c stehen, und alle Bloecke
            zusammen ergeben die Datei ab der ersten Funktion lueckenlos.
        Ohne Lemma in fiat-crypto v0.1.6 (nur Text, kein Satz): msat, divstep,
        divstep_precomp. Nicht synthetisiert (fester Text des C-Druckers im
        Dateikopf): value_barrier_u<w>.

Voraussetzung: toolchain.sh und fiat-crypto.sh sind gelaufen (Verzeichnis work/).
Nur Python-Standardbibliothek.

Beispiele:
  python3 instance_check.py                 # beide Wortbreiten, alle Pruefungen
  python3 instance_check.py --width 64 --jobs 8
  python3 instance_check.py --compare-only  # nur vorhandene Coq-Ausgaben vergleichen
"""
import argparse
import concurrent.futures as cf
import hashlib
import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))

# (Name der Coq-Datei, C-Funktionsname ohne Praefix, Art)
FIELD_OPS = ["mul", "square", "add", "sub", "opp", "from_montgomery", "to_montgomery",
             "nonzero", "selectznz", "to_bytes", "from_bytes", "one"]
FIELD_OPS_NO_LEMMA = ["msat", "divstep", "divstep_precomp"]
PRIMS = ["addcarryx", "subborrowx", "mulx", "cmovznz"]
C_NAME = {"one": "set_one"}


def op_table(w):
    """Liste (name, c_function, STR, EXPR, LEMMA oder None)."""
    t = []
    # value_barrier_u<w> ist keine synthetisierte Funktion: der C-Drucker gibt dafuer im
    # Dateikopf eine feste Inline-Assembler-Identitaet (bzw. ein Makro) aus.
    for op in PRIMS:
        t.append((op, "%s_u%d" % (op, w), "Prim.s%s w prefix w" % op, "Prim.%s w w" % op,
                  "Prim.%s_correct w w" % op))
    for op in FIELD_OPS:
        t.append((op, C_NAME.get(op, op), "PBS.s%s m w prefix" % op, "PBS.%s m w" % op,
                  "PBS.%s_correct m w nil curve_good" % op))
    for op in FIELD_OPS_NO_LEMMA:
        t.append((op, op, "PBS.s%s m w prefix" % op, "PBS.%s m w" % op, None))
    return t


def generate(gdir, w):
    os.makedirs(gdir, exist_ok=True)
    op_in = open(os.path.join(HERE, "Op.v.in"), encoding="utf-8").read()
    cor_in = open(os.path.join(HERE, "Correct.v.in"), encoding="utf-8").read()
    cli_in = open(os.path.join(HERE, "Cli.v.in"), encoding="utf-8").read()
    files = []
    with open(os.path.join(gdir, "Cli.v"), "w", encoding="utf-8") as f:
        f.write(cli_in.replace("@W@", str(w)))
    files.append("Cli")
    for name, cfun, s, e, lemma in op_table(w):
        correct = cor_in.replace("@LEMMA@", lemma) if lemma else \
            "\n(* 3. fiat-crypto v0.1.6 has no correctness lemma for this function. *)\n"
        text = (op_in.replace("@CORRECT@", correct).replace("@STR@", s).replace("@EXPR@", e)
                .replace("@NAME@", name).replace("@W@", str(w)))
        with open(os.path.join(gdir, "Op_%s.v" % name), "w", encoding="utf-8") as f:
            f.write(text)
        files.append("Op_%s" % name)
    return files


def run_coqc(work, gdir, mod):
    fc = os.path.join(work, "fiat-crypto")
    prefix = os.path.join(work, "prefix")
    env = dict(os.environ)
    env["PATH"] = os.path.join(prefix, "bin") + os.pathsep + env.get("PATH", "")
    env["OCAMLPATH"] = os.path.join(prefix, "lib", "ocaml", "site-lib") + os.pathsep + os.path.join(prefix, "lib")
    cmd = ["coqc", "-q",
           "-R", os.path.join(fc, "src"), "Crypto",
           "-Q", os.path.join(fc, "coqprime", "src", "Coqprime"), "Coqprime",
           "-Q", os.path.join(fc, "rupicola", "bedrock2", "deps", "coqutil", "src", "coqutil"), "coqutil",
           "-Q", os.path.join(fc, "rewriter", "src", "Rewriter"), "Rewriter",
           "-I", os.path.join(fc, "rewriter", "src", "Rewriter", "Util", "plugins"),
           "-w", "-deprecated-since-8.20,-deprecated-from-Coq,-masking-absolute-name,-default-output-directory",
           mod + ".v"]
    # the pipeline recurses deeply; the native binary needed a 1 GB stack as well
    shell = "ulimit -s unlimited 2>/dev/null || ulimit -s 1048576 2>/dev/null; exec \"$@\""
    t0 = time.time()
    with open(os.path.join(gdir, mod + ".log"), "w") as log:
        rc = subprocess.call(["bash", "-c", shell, "coqc"] + cmd, cwd=gdir, env=env,
                             stdout=log, stderr=subprocess.STDOUT)
    return mod, rc, time.time() - t0


def coq_string(path):
    """Inhalt einer von `Redirect ... Eval vm_compute in (s : string)` geschriebenen Datei.
    Coq druckt ein Zeichenkettenliteral roh, nur jedes Anfuehrungszeichen verdoppelt."""
    b = open(path, "rb").read()
    pre = b'     = "'
    for suf in (b'"\n     : string\n', b'"%string\n     : string\n'):
        if b.startswith(pre) and b.endswith(suf):
            break
    else:
        raise ValueError("unerwartetes Format: " + path)
    body = b[len(pre):-len(suf)]
    if re.search(rb'"', body.replace(b'""', b'')):
        raise ValueError("einzelnes Anfuehrungszeichen in " + path)
    return body.replace(b'""', b'"')


def strip_trailing_spaces(block):
    return b"\n".join(line.rstrip(b" ") for line in block.split(b"\n"))


class Report:
    def __init__(self):
        self.ok = True
        self.lines = []

    def add(self, good, text):
        self.ok = self.ok and good
        line = "[%s] %s" % ("OK  " if good else "FAIL", text)
        self.lines.append(line)
        print(line, flush=True)

    def note(self, text):
        self.lines.append(text)
        print(text, flush=True)


def compare(gdir, w, rep, timings):
    cfile = os.path.join(HERE, "..", "ck521r1_%d.c" % w)
    ref = open(cfile, "rb").read()
    rep.note("\n# %d Bit: ck521r1_%d.c, %d Bytes, SHA-256 %s" % (w, w, len(ref), hashlib.sha256(ref).hexdigest()))

    # --- cli ---
    out = os.path.join(gdir, "cli.out")
    log = os.path.join(gdir, "Cli.log")
    if os.path.exists(out):
        got = coq_string(out)
        same = got == ref
        rep.add(same, "cli: in Coq berechnete Datei = ck521r1_%d.c (%d Bytes, SHA-256 %s)%s"
                % (w, len(got), hashlib.sha256(got).hexdigest(), timings.get("Cli", "")))
        logtxt = open(log, encoding="utf-8", errors="replace").read() if os.path.exists(log) else ""
        rep.add("Error" not in logtxt, "cli: Coq-Lauf ohne Fehler, stderr des Programms leer (Lemma stderr_empty)")
    else:
        rep.add(False, "cli: keine Ausgabe (%s fehlt)" % out)

    # --- ops ---
    blocks = []
    for name, cfun, _s, _e, lemma in op_table(w):
        out = os.path.join(gdir, name + ".out")
        log = os.path.join(gdir, "Op_%s.log" % name)
        full = "fiat_ck521r1_" + cfun
        if not os.path.exists(out):
            rep.add(False, "%-28s keine Ausgabe (%s fehlt)" % (full, name + ".out"))
            continue
        logtxt = open(log, encoding="utf-8", errors="replace").read() if os.path.exists(log) else ""
        block = strip_trailing_spaces(coq_string(out)) + b"\n"
        n = ref.count(block)
        declares = (full + "(").encode() in block
        good = n == 1 and declares and "Error" not in logtxt
        secs = re.findall(r"Finished transaction in ([0-9.]+) secs", logtxt)
        tm = " [%s s]" % " / ".join("%.0f" % float(x) for x in secs) if secs else ""
        if lemma:
            closed = "Closed under the global context" in logtxt
            good = good and closed
            what = "Satz geprueft, keine Axiome" if closed else "SATZ FEHLT ODER AXIOME"
        else:
            what = "nur Text und Ausdruck, kein Lemma in fiat-crypto"
        rep.add(good, "%-31s Text %dx in der Datei (%d Bytes); %s%s" % (full, n, len(block), what, tm))
        if n == 1:
            blocks.append((ref.index(block), block, full))

    # --- Abdeckung: ab der ersten Funktion besteht die Datei nur aus diesen Bloecken ---
    if blocks:
        blocks.sort()
        start = blocks[0][0]
        joined = b"\n".join(b for _, b, _ in blocks)
        covered = ref[start:] == joined
        rep.add(covered and len(blocks) == len(op_table(w)),
                "Abdeckung: %d Funktionsbloecke ergeben zusammen genau die Datei ab Byte %d "
                "(davor: Kopfkommentar, #include, typedef, Makros - nur von 'cli' abgedeckt)"
                % (len(blocks), start))


def main():
    ap = argparse.ArgumentParser(description="Coq-Pruefung der ck521r1-Instanz von fiat-crypto.")
    ap.add_argument("--width", choices=["64", "32", "both"], default="both")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--work", default=os.environ.get("CK521_COQ_WORK", os.path.join(HERE, "work")))
    ap.add_argument("--only", choices=["cli", "ops"], help="nur einen Teil rechnen")
    ap.add_argument("--compare-only", action="store_true", help="Coq nicht starten, nur vergleichen")
    ap.add_argument("--report", help="Bericht zusaetzlich in diese Datei schreiben")
    a = ap.parse_args()
    widths = [64, 32] if a.width == "both" else [int(a.width)]
    work = os.path.abspath(a.work)
    rep = Report()
    timings = {}
    jobs = []
    for w in widths:
        gdir = os.path.join(work, "gen", str(w))
        mods = generate(gdir, w)
        if a.only == "cli":
            mods = [x for x in mods if x == "Cli"]
        if a.only == "ops":
            mods = [x for x in mods if x != "Cli"]
        jobs += [(gdir, x) for x in mods]
    if not a.compare_only:
        coqc = os.path.join(work, "prefix", "bin", "coqc")
        if not os.path.exists(coqc):
            sys.exit("coqc nicht gefunden: erst toolchain.sh und fiat-crypto.sh ausfuehren (%s)" % coqc)
        print("starte %d Coq-Laeufe mit %d Jobs ..." % (len(jobs), a.jobs), flush=True)
        t0 = time.time()
        with cf.ThreadPoolExecutor(max_workers=a.jobs) as ex:
            futs = [ex.submit(run_coqc, work, g, x) for g, x in jobs]
            for f in cf.as_completed(futs):
                mod, rc, dt = f.result()
                print("  %-22s rc=%d  %6.0f s" % (mod, rc, dt), flush=True)
                if mod == "Cli":
                    timings["Cli"] = " [%.0f s]" % dt
        print("Coq-Laeufe fertig nach %.0f s" % (time.time() - t0), flush=True)
    for w in widths:
        compare(os.path.join(work, "gen", str(w)), w, rep, timings)
    rep.note("\nERGEBNIS: " + ("ALLE PRUEFUNGEN BESTANDEN" if rep.ok else "FEHLER"))
    if a.report:
        with open(a.report, "w", encoding="utf-8") as f:
            f.write("\n".join(rep.lines) + "\n")
    sys.exit(0 if rep.ok else 1)


if __name__ == "__main__":
    main()
