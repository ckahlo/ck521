# ck521r1 — x86-64 / amd64 sample implementation

Portable C: field, curve, scalar multiplication, ECDSA and ECDH. No assembly
and no vector instructions; `__uint128_t` products lower to `MUL`/`MULX` and the
accumulation to `ADD`/`ADC`, so `-O3` already yields the expected pattern. The
hand-written `MULX` + `ADCX`/`ADOX` inner loop the template called for is still
open; this is the baseline it has to beat.

## Where this sits next to `../../reference/`

`../../reference/` is the correctness-first side and stays authoritative:

- `reference/fiat/ck521r1_64.c` is fiat-crypto's verified word-by-word
  Montgomery field code, same representation as here (9 x 64 bit, R = 2^576).
- `reference/fiat/ck521r1_ec.c` is the group layer on top of it: the complete
  projective formula of Renes, Costello and Batina, shown valid for every pair of
  points on ck521r1 by `../../tools/complete_add.py`, and a scalar multiplication
  doing one doubling and one addition per bit, always both.

That code answers "is it right". This directory answers "what does it cost", and
takes the opposite decision at three points:

| | `reference/fiat/ck521r1_ec.c` | here |
|---|---|---|
| addition formula | complete (RCB), all cases one path | incomplete, fast; the exceptional case made unreachable |
| doubling | same path as addition | separate, 4M + 3S in tangent-slope coordinates |
| scalar multiplication | 521 doublings + 521 additions | 520 doublings + 131 additions, 4-bit windows |

The field code here is not an improvement on the verified one -- both are plain
`__uint128_t` C -- so it is checked against it rather than offered instead of it:
`xcheck_fiat.c` compares `add`, `sub`, `mul`, the CIOS variant, `square`,
`to_montgomery` and `from_montgomery` against `fiat_ck521r1_*` over 20000 random
pairs plus the edge cases 0, 1, p-1, p-2. Every result is identical. An
implementation that wants a verified field under a fast curve layer should
include `ck521r1_64.c` and drop `fp521_x86_64.c`; the curve layer only needs
`fe_mul_cios`, `fe_add`, `fe_sub`, `fe_inv` and the Montgomery conversions.

Nothing here is a side-channel evaluation. Branch-freeness and the absence of
scalar-dependent table indices are source-level properties, as in
`reference/fiat/README.md`: the table entry is chosen by a masked scan over all
eight entries, the digit's sign is applied by a masked negation, the recoding
subtracts the sign-extended digit without a branch, and the even-scalar
correction is a mask. The watchdog counter is incremented, not branched on.

## Files

The sources live in `../common` (one portable-C implementation, generic in
the limb width; see the README there). This directory holds the 64-bit
instantiation:

| File | Contents |
|---|---|
| `ck521r1_params.h`, `ck521r1_scalar.h`, `ck521r1_tv.h`, `ck521r1_ptvectors.h` | generated for 9 x 64-bit limbs; `make constants` regenerates them |
| `Makefile` | includes `../common/rules.mk`; adds `bench`, `flags`, `cpuinfo` |
| `bench.c` | cycle-exact breakdown of a scalar multiplication via `rdtsc` (x86 only; the portable one is `../common/bench_time.c`) |

```
make            build everything and run the self-tests
make kat        only the check against the KAT file
make xcheck     only the differential test against fiat-crypto
make bench      where the time goes, in cycles (needs rdtsc)
make bench-time the same in wall-clock ns, any platform
make bench-sig  ecdsa_sign, ecdsa_verify and ecdh in wall-clock us
make flags      compiler flags compared
make constants  regenerate the headers
```

`gen_constants.py` re-derives every Montgomery constant from the canonical
parameters, checks that p and n are prime, that p = n = 3 (mod 4), that G is on
the curve and that n*G = O, and re-derives the test-vector scalars by the rule in
`spec/draft-kahlo-ck521-00.md` before comparing them against the published
file. The test vectors in `ck521r1_tv.h` and `ck521r1_ptvectors.h` are
generated too, from a fixed seed. Nothing in the headers is transcribed.

## What is verified

`make kat` reproduces every vector of `ck521r1-kat.json`: the curve equation at
G, the key pair `[d]G`, ECDSA signing with the given nonce, verification, and
ECDH from both sides. It also rejects eight negative cases -- altered message,
altered r, altered s, wrong public point, r = 0, s = 0, r = n, s = n. The two
ECDH private scalars are not in the JSON file; they are derived by the
specification's rule, which also reproduces `ecdsa_d` and `ecdsa_k`.

`make selftest` adds the field operations against independently computed values
including the edge cases, and the scalar multiplication against 30 vectors
covering 1, 2, 3, 15, 16, 17, (n-1)/2, n-2, n-1 and six random scalars on two
base points.

## Completeness without a run-time test

The fast formulas are incomplete: they are undefined when a point is added to
itself or to its negative. `reference/fiat/ck521r1_ec.c` pays for completeness
with the RCB formula; here the case is made unreachable instead. Three facts
combine:

1. **Recoding.** K = k for odd k, K = n - k for even k. K stays inside
   [1, n-1], the interval the completeness arguments are stated on, and the
   chain length does not depend on the scalar. For even k the chain yields
   -[k]P, corrected by one masked negation. Making the scalar odd as k + n
   instead inflates it past n, leaves that interval and costs extra windows.
2. **Odd-digit lemma.** With signed odd digits the accumulator entering an
   addition comes straight out of a doubling and is a non-zero even multiple of
   P, while the digit is odd. As integers the multipliers can be neither equal
   nor opposite, so every addition except the last is safe with no test.
3. **Last addition.** One candidate remains, K = n XOR 2M, with M the mask of
   the bit positions in the final window. For windows of w bits M = 2^w - 1, so
   whether the candidate lies below n is decided by bit w of n.

For ck521r1 the low bits of n are `0100000100001111`, which gives:

| window width w | 2 | 3 | **4** | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|---|---|---|---|---|---|---|---|---|---|---|
| exceptional scalar exists | yes | yes | **no** | no | no | no | yes | no | no | no |

At w = 4 the candidate is n + 2 and lies above n, so no scalar in [1, n-1]
reaches it. Checked exhaustively for 1 to 100000, for 4000 random scalars and
for the 1000 largest; `pt_exceptions` is a watchdog that must stay at zero and
never fired. **Changing `WBITS` requires re-deriving this table**; widths 5 and 7
are safe but additionally need a per-window sign correction, because the doubling
returns -2P and that cancels only at an even width.

Verification uses an affine addition with a denominator test at the end, which
is what public inputs allow.

## The A = -3 isomorphism is not needed here

`spec/draft-kahlo-ck521-00.md` records that A/(-3) is a quadratic residue, so
ck521r1 is F_p-isomorphic to a curve with A = -3 and its doubling shortcut. With
the tangent-slope representation that detour is not worth taking: carrying
L = 3*X^2 + A*Z^4 alongside the Jacobian coordinates gives a doubling of 4M + 3S
for arbitrary A. Against the generic 2M + 8S and the A = -3 shortcut's 3M + 5S
that is fewer multiplications than either at any S/M at or below one -- and S = M
was measured for this field, where the counts are 7, 10 and 8. Measured against
the generic doubling in this same code, the tangent form saved 30 per cent. The
isomorphism therefore stays relevant only where the hardware fixes the formula,
which is the secure-element class in the draft's implementation status.

The formulas are from Anthropic's `crypto-notes`, note 000002 (fast arithmetic
for p521/p384): `dbl-tangent-4m3s` and `madd-tangent-10m3s`.

## Measured on an Intel i7-11850H at 2.50 GHz

`-O3 -funroll-loops`, pinned to one core, minimum over many runs. WSL2 held the
clock at the base frequency, so a host without that limit should do better.
These are figures for an unoptimised baseline, not a performance claim.

| building block | cycles | in M | formula |
|---|---:|---:|---:|
| field multiplication M | 248 | 1.00 | |
| field addition | 28 | 0.11 | |
| inversion, a^(p-2) | 229627 | 926 | |
| doubling | 2032 | 8.2 | 7 |
| mixed addition | 3575 | 14.4 | 13 |
| table build, 8 points | 278099 | 1121 | |
| **variable base, a full [k]P** | **2273137** | | **922 us** |

That was the first measurement. Two changes since, each measured before and
after on the same host (x86-64 portable C in a cloud VM at M = 285 cycles, and
an Apple M4 in a Linux VM at M = 46.5 ns):

| change | x86-64 [k]P | Apple M4 [k]P |
|---|---|---|
| as first measured | 2656270 cycles | 564 us |
| `fe_inv` through the CIOS multiplication | 2511918, -5.4 % | 472 us, -16 % |
| one inversion per [k]P, constant-time selection | **2057222, -18.1 %** | **385 us, -18.4 %** |

The second change is three things. The final conversion used to compute 1/2
mod p with a full inversion on every call, hidden in what the breakdown
reported as "selection, copying, recoding"; inverting 2Z instead of Z removes
it. The window table used to cost one inversion through Montgomery's trick; it
is now built over a common denominator Zc with prefix and suffix products, and
the chain runs on the isomorphic curve with a' = a Zc^4 (the formulas never use
b, and a enters only through the initial L), so the result comes back to E
through the same single inversion of 2 Z Zc. And the table lookup, which was a
plain indexed read and a branch on the digit's sign, is now the masked scan
described above -- that costs about one per cent and is included in the figure.
Net: one inversion per scalar multiplication instead of three, the table at
195 M instead of 1121, and the unaccounted remainder down from 10.6 to 1.0
per cent. Field multiplication is now 88 per cent of the total.

Where the time went in that first measurement: doublings 46.5 per cent,
additions 20.6, table build 12.2, final inversion 10.1, the remaining 10.6 on
"selection, copying and recoding" -- which, as it turned out, was mostly a
third inversion (see below). The formulas also cost more than they count --
8.2 instead of 7 multiplications for the doubling, 14.4 instead of 13 for the
addition -- the difference being field additions and copying.

The inversion row and the total above predate one change: `fe_inv` squared with
`fe_sqr` and multiplied with `fe_mul`, that is with both of the slower routines.
It now squares and multiplies through `fe_mul_cios`. Measured before and after on
the same host in each case:

| host | inversion | full [k]P |
|---|---|---|
| x86-64, portable C, `-O3 -funroll-loops` | 906 -> 776 M | -5.4 % |
| Apple M4 (Linux VM), same flags | 1546 -> 887 M | -16 % |

The gain is larger on the M4 because `fe_sqr` and `fe_mul` are relatively worse
there. On the M4 a full `[k]P` is 472 us and the field multiplication 46.5 ns;
the ratios for doubling and mixed addition come out at 9.6 M and 16.6 M, a little
worse than on the i7, the difference being field additions and copying. Figures
from `make bench-time`; the M4 host was a Linux VM, so treat them as the shape of
the cost, not as a tuned result.

## Inversion by Bernstein-Yang safegcd

The one remaining inversion was 11 per cent of a `[k]P` as a^(p-2) (776 M) and
all of the non-multiplication cost in `ecdsa_sign`, where it occurs twice (1/k
mod n and the final conversion). `fe_inv` is now Bernstein-Yang's safegcd in
the form libsecp256k1 uses: the half-delta (zeta) variant, batches of
divsteps on the low limb collected in a 2x2 transition matrix, then applied
to the full numbers in signed limbs of `LIMB_BITS - 2` bits; the Bezout
coefficients are kept reduced modulo the modulus by the add-a-multiple trick
with p^-1 mod 2^62 (2^30 on 32-bit). Constant time: the number of batches is
fixed at the proven bound for a 521-bit modulus, 1202 divsteps (Theorem 11.2
of the paper), rounded up to 21 batches of 59 on 64-bit and 41 batches of 30
on 32-bit; a Python model of the exact arithmetic needed at most 19 batches
of 59 over 1509 inputs. The same routine, `sg_inverse`, serves `sc_inv` with
n and n^-1 mod 2^62. The code is generic over the limb width like the rest of
`../common`; the reference exponentiation stays as `fe_inv_fermat` and
`sc_inv_fermat` for the test.

Checked against a^(p-2) on 20000 random inputs and 1, 2, p-1, p-2 at both
widths, and a * a^-1 = 1 in every case; `sc_inv` likewise against a^(n-2) on
5000 inputs. Measured on the same x86-64 host as the table above (M = 286
cycles) and in the Apple M4 Linux VM:

| | x86-64, 64-bit limbs | x86-64, 32-bit limbs | Apple M4, 64-bit | Apple M4, 32-bit |
|---|---:|---:|---:|---:|
| inversion, a^(p-2) | 713 M | 732 M | 887 M | |
| inversion, safegcd | **33 M** | **20 M** | 55 M | 26 M |
| full [k]P, before -> after | 2057222 -> 1882104 cycles, **-8.5 %** | | 385 -> 373 us | 933 -> 830 us |
| ecdsa_sign (two inversions) | 340 -> 179 us, **-47 %** | 999 -> 550 us, -45 % | 87 us | 275 us |
| ecdsa_verify (three) | 1234 -> 897 us, -27 % | 3285 -> 2339 us, -29 % | 435 us | 1105 us |
| ecdh (one) | 778 -> 699 us, -10 % | 1984 -> 1744 us, -12 % | 347 us | 831 us |

(`make bench-sig`, same host, before and after on the same build flags; the
M4 is the Linux VM again, no before figures for sign/verify there.) The
safegcd is relatively dearer on the M4 (55 M against 33 M): the 128-bit
accumulators of the matrix application are cheaper on x86-64's MULX. The
32-bit build gains more per inversion because its exponentiation ran on
17-limb multiplications while the safegcd batches are the same 1230
divsteps. Field multiplication is now 85 per cent of a `[k]P`, the inversion
0.6, the table 3.0.

## Lazy reduction in the two hot formulas

A doubling cost 8.2 M where the formula counts 7, a mixed addition 14.4 for
13: ten field additions and subtractions each, and each of those was three
passes over the limbs (add, trial subtract, select). The 55 spare bits of the
9 x 64 representation (23 in 17 x 32) make most of that unnecessary. The
Montgomery multiplication returns a value below p whatever its inputs, as long
as a b < p R, which holds up to 2^548 per operand; so between two
multiplications nothing needs reducing. `pt_dbl` and `pt_madd` now use
`fe_add_lazy` (one pass, no reduction), `fe_sub_lazy4` and `fe_sub_lazy32`
(a + 4p - b and a + 32p - b in one pass, for b below 4p and 32p), and keep
every intermediate below 128 p, with the bound in multiples of p written next
to each line. The chain's accumulator is therefore unreduced throughout; the
final conversion goes through multiplications and comes out canonical.
`fe_eq` and `fe_is_zero` reduce their inputs first (`fe_reduce`: two rounds
of subtracting (a >> 521) p, then one conditional subtraction, since p is
above 0.975 * 2^521), so the watchdog test in `pt_madd` still works on a lazy
h. The comb's negation after each doubling is 32p - N. The public `fe_add`
and `fe_sub` stay canonical and are what the tests and the ECDSA layer use.
The window table and the Jacobian formulas that build it stay on the
canonical operations: 3 per cent of the total, not worth the bound tracking.

`xcheck_fiat` now also feeds unreduced inputs up to 127 p into the lazy
additions and into the CIOS multiplication, 20000 pairs, every reduced result
identical to fiat-crypto on the reduced inputs.

| | x86-64, 64-bit limbs | x86-64, 32-bit limbs | Apple M4, 64-bit | Apple M4, 32-bit |
|---|---:|---:|---:|---:|
| doubling | 8.2 -> **7.6 M** | | | |
| mixed addition | 14.4 -> **13.9 M** | | | |
| full [k]P | 712.8 -> 658.0 us, **-7.7 %** | 1800 -> 1713 us, -4.8 % | 373 -> 307 us, **-18 %** | 830 -> 779 us, -6 % |
| ecdsa_sign | 179 -> 171 us, -5 % | 550 -> 541 us | 87 -> 81 us | 275 -> 259 us |
| ecdsa_verify | 897 -> 822 us, -8 % | 2339 -> 2263 us, -3 % | 435 -> 392 us, -10 % | 1105 -> 1106 us |
| ecdh | 699 -> 644 us, -8 % | 1744 -> 1664 us, -5 % | 347 -> 306 us, -12 % | 793 -> 793 us |

The 32-bit build gains less because its additions were already cheaper
relative to its multiplication; the M4 gains most because there the
three-pass additions were dearest relative to its multiplication (the ratio
doubling/M was 9.6 on the M4 against 8.2 on the i7). Field multiplication is
now 92 per cent of a `[k]P` on x86-64.

In order of remaining gain: the hand-written `MULX` + `ADCX`/`ADOX` field
multiplication, since 92 per cent of the time is now there -- everything else
is below the noise. The window width is not a lever: w = 6 measured within
one per cent of w = 4.

## Two findings about building this field

**Do not build with `-march=native`.** On a host with AVX-512 the compiler
vectorises the carry chains and the same field multiplication cost 388 cycles
instead of 248; `-mno-avx512f` restored 274. Reproduced on a second, different
CPU. `make flags` shows the table.

**S = M, and on Apple silicon the dedicated squaring is far worse.** It forms 45
word products instead of 81, but pays that back in the carry handling of the
three-limb accumulator. Measured against calling the CIOS multiplication with
both operands equal: 279 against 248 cycles on the i7, and 1.79 M against 1.00 M
on an Apple M4. The separated-reduction multiplication `fe_mul` behaves the same
way -- 1.27 M on the i7, 1.83 M on the M4. Both are kept for reference, but
nothing in this code calls them on a hot path any more. The assumption
S = 0.8*M, common in the curve-formula literature, does not hold for this field
on either machine -- which is what tips the tangent form over the A = -3
shortcut above.

## Not covered here

No hash function: `ecdsa_sign` takes e, not the message; the specification fixes
SHA-512 and computing it is the caller's job. No key generation and no point
encoding or decoding. Point validation is done on the public inputs of
`ecdsa_verify` and `ecdh`.

## Fixed base

`[k]G` goes through the comb of `../common/README.md`, layout `chain_13x6`:
7 tables of 6 teeth and one top point, 201 entries (28.9 kB), 12 doublings and
91 mixed additions plus the lookups and one inversion. Measured on the same
host against the variable-base path on G: **3.1 x** (258 us against 804 us in
the cloud VM). The remaining gap to the counted 4.4 x is the masked scan over
32 entries per lookup (the inversion is no longer a fixed cost, see above). `ecdsa_sign` and
the `[u1]G` half of `ecdsa_verify` use it.
