# ck521r1 -- portable C implementation, generic in the limb width

One source for every 32- and 64-bit target. The limb width is the only
platform parameter and comes from the generated `ck521r1_params.h` of the
target directory: `limb_t`, `dlimb_t` (the double-width product type),
`LIMB_BITS` and `FE_LIMBS`. A target directory holds the four generated
headers and a Makefile that includes `rules.mk`; nothing else.

| File | Contents |
|---|---|
| `fp521.c` | F_p arithmetic: CIOS Montgomery, also SOS multiply and symmetric square for reference |
| `ec521.c` | curve arithmetic in tangent-slope coordinates, windowed scalar multiplication, fixed-base comb, point validation |
| `ecdsa521.c` | arithmetic mod n, ECDSA sign and verify, ECDH |
| `gen_constants.py` | `--bits 32\|64 --out DIR [--comb LAYOUT]`: all headers, test vectors and the comb table included |
| `kat_test.c` | the check against `../../test-vectors/ck521r1-kat.json` |
| `xcheck_fiat.c` | differential test against `../../reference/fiat/ck521r1_{32,64}.c` |
| `selftest_field.c`, `selftest_curve.c`, `selftest_comb.c` | self-tests, timings in ns |
| `layouts/` | comb layouts the layout checker accepted on ck521r1 (see below) |
| `bench_time.c` | cost breakdown of a scalar multiplication in ns |
| `rules.mk` | the build rules a target Makefile includes |

| width | limbs | R | spare bits in the top limb | target directories |
|---|---|---|---|---|
| 64 | 9 | 2^576 | 55 | `../x86_64` (and any 64-bit host) |
| 32 | 17 | 2^544 | 23 | `../arm32` (Cortex-M/-R/-A32, any 32-bit host) |

Both widths leave enough room in the top limb for the no-carry shortcut of the
CIOS multiplication, so the code is the same.

Constant time at the source level, both widths: every case distinction is a
mask, every loop has a fixed trip count, no array index depends on data. The
differential test against fiat-crypto's verified output is the correctness
anchor for the field; `kat_test` and the 30 scalar-multiplication vectors
(generated, including 1, 2, 3, n-2, n-1 on two base points) cover the rest.
What this is not: a side-channel evaluation of any compiled binary.

## Fixed base

`pt_mul_fixed` computes [k]G from a table of precomputed multiples of G by a
comb: one doubling per column, then one mixed addition per table entry, the
entry chosen by a masked scan over the table and negated by a mask. Which
multiples the tables hold and in which order the entries are added is a
*layout*, and a layout is only used here after the layout checker of
Anthropic's crypto-notes note 000002 has accepted it on ck521r1, that is,
found no scalar in [1, n-1] for which an incomplete addition formula meets an
exceptional case. The checker's soundness is proved in Lean in that note; the
order of ck521r1 goes in as a parameter.

The exceptional scalars of a comb depend on n, not on the shape. Of seven
chain shapes tried, these two are clean on ck521r1; the other five each have
exactly one exceptional pair (k and n - k):

| layout | tables | entries | table size (64 / 32 bit) | cost per [k]G | used by |
|---|---|---|---|---|---|
| `chain_13x6` | 7 of 6 teeth + top | 201 | 28.9 kB / 27.3 kB | 12 dbl + 91 madd, about 1270 M | `../x86_64` |
| `chain_10x4` | 13 of 4 teeth + top | 105 | 15.1 kB / 14.3 kB | 9 dbl + 130 madd, about 1750 M | `../arm32` |

`gen_constants.py --comb layouts/NAME.json` writes `ck521r1_comb.h` with the
table in Montgomery affine form and the lookup sequence; `rules.mk` turns the
comb on when that header exists, and `ecdsa_sign` and `ecdsa_verify` then use
it for every multiple of G. `selftest_comb` compares it against the
variable-base path on 315 scalars, 1, 2, n-2 and n-1 among them. The JSON
files in `layouts/` are the proof artefacts; the checker itself is in the note.

The design decisions -- tangent-slope coordinates, completeness without a
run-time branch, one inversion per scalar multiplication by Bernstein-Yang
safegcd, lazy reduction between multiplications, S = M -- are written
up in `../x86_64/README.md`, with the measurements. `../arm32/README.md` has
the Cortex-M figures: code size, stack, and the UMAAL inner loop.
