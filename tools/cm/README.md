# ck521r1 — CM-Diskriminante D = 4p − t²

Belegt die CM-Aussagen stufenweise (keine Faktorisierung über Budget, kein GNFS).
Jede Stufe liefert für sich eine belastbare Aussage.

## Skripte
- `cm_disc.py`  — Stufen 0–2 (+ Selbsttest) und 4, deterministisch (cypari2/PARI).
- `cm_ecm.py`   — Stufe 3: ECM auf den Kofaktor, treibt GMP-ECM (`ecm`), gestaffelt,
                  Budget in Kernstunden, Log fortsetzbar. **Braucht `ecm` (GMP-ECM)
                  und läuft auf deiner Hardware, nicht im Cloud-Container.**
- `cm_verify.py`— B4: prüft `cm_cert.json` unabhängig neu, ohne ECM.

Ausgaben: `cm_cert.json` (Zertifikat), `cm_ecm.jsonl` (Lauflog) — nicht im Repo.

## Ablauf
```
python3 cm_disc.py --self-test          # Stufen 0–2, gegen Referenz (ℓ=5, Ordnung>1e7)
brew install gmp-ecm                     # nur für Stufe 3 (macOS); cypari2/gmpy2 im venv
python3 cm_ecm.py --max-core-hours 120   # Stufe 3, Standardbudget (bis t45; t50 nur mit --t50)
python3 cm_disc.py --stage4              # nur falls Kofaktor vollständig faktorisiert
python3 cm_verify.py --recheck-trial     # unabhängige Nachprüfung
```

## Stand (Stufen 0–4 abgeschlossen)
- Stufe 0: D 523 bit, 158 Stellen, D mod 8 = 3, SHA-256 bestätigt, kein Quadrat/Potenz.
- Stufe 1: kein Primfaktor < 2³² ⇒ |D_K| > 2³² (Beweis); Watkins 2004 ⇒ h(O_K) > 100 (Beweis).
- Stufe 2: ℓ = 5, Ordnung der Primform > 10⁷ ⇒ h(ℤ[π]) > 10⁷ (Beweis). Selbsttest −23/−47/−71/−4000000007 bestanden.
- Stufe 3: ECM (GMP-ECM, q1 auf t45-Niveau gefunden): D = q1 · q2, vollständig faktorisiert.
  q1 = 2608230203984878537154340490371394864758449 (43 Stellen, 141 Bit, prim, APR-CL)
  q2 = 8320706311444792859946543715741991075962869374366542174199393416149599306363122460011055157360833393118791349478691 (115 Stellen, 382 Bit, prim, APR-CL)
- Stufe 4: D quadratfrei und D ≡ 3 (mod 4) ⇒ D_K = −D, Führer 1, ℤ[π] = O_K; Ideal-Ordnungstest in Cl(D_K) ⇒ h(O_K) > 10⁷ (Beweis).

Vorzeichen: Hier ist D = 4p − t² > 0. Im Draft heißt dieselbe Zahl −D.

Referenzwerkzeuge: cypari2 2.2.9, PARI 2.19.1, gmpy2 2.3.2.
