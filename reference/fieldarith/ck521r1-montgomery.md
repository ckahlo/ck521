# ck521r1 — Feldarithmetik F_p: Montgomery-Parameter (Codegen-Vorlage)

Vorlage für schnelle Feldarithmetik in Assembler, C, Rust, Go auf x86/x86-64 und
ARM/ARM64, 32- und 64-Bit. Stand: finale Kurve `ck521r1-20261210T2300Z`.

Alle Konstanten unten sind mit einer compilierten C-Referenz (`fp521_ref.c`, CIOS-Montgomery)
geprüft; der Test reproduziert u. a. den **Basispunkt Gy** aus (p, A, B) — alle Checks bestanden.

## Feld

```
p = 0x1f30b67b58c9bdac31493802560ef38c4a5126661bf39f1817d87abec58b968f1
      663185e6b00df6f5a98098cbac3914837da0c01e36e9ed9561123b0110dfe27093
```
- 521 Bit, **kein** Spezialprim (Zufallsprim aus π-Seed) → **keine Solinas-/Mersenne-Abkürzung**;
  Reduktion ist generisches **Montgomery (CIOS)**. Das ist der bewusste Preis (langsamere Reduktion,
  nicht mehr Schlüsselgröße).
- `p ≡ 3 (mod 4)` → Quadratwurzel `sqrt(a) = a^((p+1)/4) mod p` (Tonelli-Shanks entfällt).
- Inverse: `a^(p-2) mod p` (Fermat) oder binär-erweiterter GCD (konstante Zeit empfohlen).

## Montgomery-Methode

- **Form:** CIOS (Coarsely Integrated Operand Scanning), Montgomery-Darstellung `â = a·R mod p`.
- **no-carry-Optimierung greift** auf beiden Wortbreiten: das höchstwertige Limb von p hat freie
  Spitzenbits (64-Bit: 55 frei; 32-Bit: 23 frei), d. h. MSB des Top-Limbs = 0. Damit entfällt die
  letzte Vergleichs-/Subtraktionsschleife in der gnark-crypto-/goff-Variante (eine bedingte
  Subtraktion am Ende reicht).
- `qInvNeg = -p^{-1} mod 2^w` (ein Wort), `R = 2^(w·n)`, `R2 = R^2 mod p` (für to-Montgomery),
  `one_mont = R mod p` (Montgomery-Darstellung der 1).

### 64-Bit (w = 64, n = 9 Limbs, R = 2^576)

```c
/* p (little-endian 64-bit limbs) */
static const uint64_t Q[9] = {
  0x123b0110dfe27093ULL, 0xa0c01e36e9ed9561ULL, 0x8098cbac3914837dULL,
  0x3185e6b00df6f5a9ULL, 0x87abec58b968f166ULL, 0x126661bf39f1817dULL,
  0x93802560ef38c4a5ULL, 0x0b67b58c9bdac314ULL, 0x00000000000001f3ULL };

static const uint64_t QINV_NEG = 0x019b3c14b70bd265ULL;   /* -p^-1 mod 2^64 */

/* R^2 mod p  (to-Montgomery) */
static const uint64_t R2[9] = {
  0xe0d91b7adabfec89ULL, 0x3706e1342a7e74e9ULL, 0x66ae9bbf679068d2ULL,
  0x072ba706549f586eULL, 0xa3fc7f7ae6de4b0dULL, 0x5fd17b7fe6df8538ULL,
  0xc695a9e347df1ce3ULL, 0x37a1786acfc7a1afULL, 0x00000000000001b3ULL };

/* R mod p = Montgomery(1) */
static const uint64_t ONE_MONT[9] = {
  0x5c3a350d782038b2ULL, 0xaa2cb2094812ff67ULL, 0x6e5653635ed70fe3ULL,
  0x3f589882f1b05289ULL, 0x69ccf72c2c7bc24bULL, 0xb59c038b3266e6a8ULL,
  0x1b632db7d48f8846ULL, 0x5c255d96357d5d41ULL, 0x0000000000000085ULL };
```
Spare-Bits im Top-Limb: 576 − 521 = **55** (no-carry ok).

### 32-Bit (w = 32, n = 17 Limbs, R = 2^544)

```c
static const uint32_t Q32[17] = {
  0xdfe27093,0x123b0110,0xe9ed9561,0xa0c01e36,0x3914837d,0x8098cbac,
  0x0df6f5a9,0x3185e6b0,0xb968f166,0x87abec58,0x39f1817d,0x126661bf,
  0xef38c4a5,0x93802560,0x9bdac314,0x0b67b58c,0x000001f3 };

static const uint32_t QINV_NEG32 = 0xb70bd265;            /* -p^-1 mod 2^32 */

static const uint32_t R2_32[17] = {
  0xb0e4e175,0xe235c204,0xa6cb52d1,0x3344ae9e,0x2bc5e3dc,0xf765ae4e,
  0x43606737,0x563120a5,0x4f03eff7,0xd6b278de,0x5454026d,0x2a2c1ffd,
  0x6fefe703,0x80cd8f9d,0xcef30fd5,0x4cce4831,0x0000013a };

static const uint32_t ONE_MONT32[17] = {
  0x7094473c,0x4e615013,0x49da36bf,0xff246799,0xcad027ca,0x6ef8c881,
  0xcda5d8bc,0xca0d77dd,0x48dfbbf4,0xd561e84c,0x73065d39,0xd30c6c60,
  0x766696ce,0xb9536c32,0x6300dc5a,0x37373aa9,0x000000fb };
```
Spare-Bits im Top-Limb: 544 − 521 = **23** (no-carry ok).

## Architektur-Hinweise für die Assembler-Vorlagen

- **x86-64 (amd64):** CIOS mit `MULX` (BMI2) plus zwei getrennten Carry-Ketten `ADCX`/`ADOX` (ADX).
  9 Limbs, 9×9 Teilprodukte je Multiplikation. Das ist exakt das Muster, das gnark-crypto/goff
  für amd64 emittiert. Ohne ADX: `MUL` + `ADC`-Kette.
- **ARM64 (aarch64):** `MUL` + `UMULH` für 64×64→128, Akkumulation mit `ADCS`/`ADC`. 9 Limbs.
- **ARMv7 / 32-Bit:** 17×32-CIOS; `UMAAL` (unsigned multiply-accumulate-accumulate) ist der
  ideale Baustein (32×32 + 32 + 32 → 64 in einem Befehl, keine Carry-Behandlung).
- **x86 (32-Bit):** 17 Limbs, `MUL`/`ADC`-Kette.
- **Portabel (C/Rust/Go-Fallback):** 64×64→128 via `unsigned __int128` (C/Rust `u128`) bzw.
  `math/bits.Mul64`/`Add64` (Go). Siehe `fp521_ref.c`.

## Fertigen Code generieren (gnark-crypto / goff)

Für getesteten, asm-optimierten Code (Go + amd64/arm64-Assembler) den gnark-crypto-Feldgenerator
mit genau diesem Modulus laufen lassen (dezimal oder 0x-hex):

```
# gnark-crypto field/generator (aktuell) bzw. legacy goff:
goff -o fp521 -p fp -e Element -m 0x1f30b67b58c9bdac31493802560ef38c4a5126661bf39f1817d87abec58b968f1663185e6b00df6f5a98098cbac3914837da0c01e36e9ed9561123b0110dfe27093
```

Der Generator liest `-p^-1 mod 2^64`, `R`, `R²` selbst aus dem Modulus und erzeugt add/sub/mul/
square/inverse/Legendre/Sqrt inkl. no-carry-Pfad. Die obigen Konstanten dienen zum Abgleich.

> Hinweis: Dieses Repo liefert die verifizierten Konstanten plus eine portable
> C-Referenz. Den asm-optimierten Code bitte mit dem Generator (gnark-crypto/goff)
> in der eigenen Umgebung erzeugen; die Konstanten oben dienen zum Abgleich.

## Referenz-/Testimplementierung

`fp521_ref.c` — portable CIOS-Montgomery-Referenz (9×64, `__int128`): to/from-Montgomery,
add, sub, mul, Fermat-Inverse, Quadratwurzel. Selbsttest prüft Round-Trip, `(p−1)²=1`,
`a·a^(p−2)=1`, und die On-Curve-Bedingung bei x=1 inkl. `kanonisches gerades y == Gy`.
Bauen: `gcc -O2 -o fp521_ref fp521_ref.c && ./fp521_ref`.
