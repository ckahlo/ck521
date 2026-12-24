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

| File | Contents |
|---|---|
| `fp521_x86_64.c` | F_p arithmetic, 9 x 64-bit limbs, R = 2^576, CIOS Montgomery |
| `ec521_x86_64.c` | curve arithmetic in tangent-slope coordinates, scalar multiplication |
| `ecdsa521_x86_64.c` | scalar arithmetic mod n, ECDSA sign/verify, ECDH |
| `ck521r1_params.h`, `ck521r1_scalar.h` | generated constants; do not edit |
| `gen_constants.py` | regenerates both headers from `../../params/ck521r1.json` |
| `kat_test.c` | checks against `../../test-vectors/ck521r1-kat.json` |
| `xcheck_fiat.c` | differential test against `../../reference/fiat/ck521r1_64.c` |
| `selftest_field.c`, `selftest_curve.c` | self-tests with cycle counts |
| `bench.c` | breakdown of a scalar multiplication, in cycles (x86 only) |
| `bench_time.c` | the same breakdown in wall-clock ns, any platform |

```
make            build everything and run the self-tests
make kat        only the check against the KAT file
make xcheck     only the differential test against fiat-crypto
make bench      where the time goes, in cycles (needs rdtsc)
make bench-time the same in wall-clock ns, any platform
make flags      compiler flags compared
make constants  regenerate the headers
```

`gen_constants.py` re-derives every Montgomery constant from the canonical
parameters, checks that p and n are prime, that p = n = 3 (mod 4), that G is on
the curve and that n*G = O, and re-derives the test-vector scalars by the rule in
`spec/draft-kahlo-ck521-00.md` before comparing them against the published file.
The headers are generated, never transcribed; their constants agree limb for limb
with `../../reference/c/fp521_ref.c`.

Despite the directory name the code is portable: the library files build and pass
on aarch64 as well. Only the cycle counters in `selftest_*.c` and `bench.c` use
`rdtsc` and are therefore x86-specific.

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

In order of remaining gain: the hand-written `MULX` + `ADCX`/`ADOX` field
multiplication, since 88 per cent of the time is now there; the field additions
and copies around the formulas, which make a doubling cost 8.2 M instead of 7
and over 520 doublings add up to about 8 per cent of the total (lazy reduction
or fused add-sub would take most of that); the one remaining inversion, 11 per
cent -- the Bernstein-Yang `divstep` and `msat` are already present in
`reference/fiat/ck521r1_64.c` and this code does not use them. The window width
is not a lever: w = 6 measured within one per cent of w = 4.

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
SHA-512 and computing it is the caller's job. No key generation, no point
encoding or decoding, no point validation on input -- `reference/fiat/ck521r1_ec.c`
has the validating path. And no fixed-base comb: counted, a fixed base needs
about 1800 multiplications against some 9100 for the variable base, so key
generation and signing stand to gain roughly a factor of four from a comb that is
not implemented here.
