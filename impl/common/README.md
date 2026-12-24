# ck521r1 -- portable C implementation, generic in the limb width

One source for every 32- and 64-bit target. The limb width is the only
platform parameter and comes from the generated `ck521r1_params.h` of the
target directory: `limb_t`, `dlimb_t` (the double-width product type),
`LIMB_BITS` and `FE_LIMBS`. A target directory holds the four generated
headers and a Makefile that includes `rules.mk`; nothing else.

| File | Contents |
|---|---|
| `fp521.c` | F_p arithmetic: CIOS Montgomery, also SOS multiply and symmetric square for reference |
| `ec521.c` | curve arithmetic in tangent-slope coordinates, windowed scalar multiplication, point validation |
| `ecdsa521.c` | arithmetic mod n, ECDSA sign and verify, ECDH |
| `gen_constants.py` | `--bits 32\|64 --out DIR`: all four headers, test vectors included |
| `kat_test.c` | the check against `../../test-vectors/ck521r1-kat.json` |
| `xcheck_fiat.c` | differential test against `../../reference/fiat/ck521r1_{32,64}.c` |
| `selftest_field.c`, `selftest_curve.c` | self-tests, timings in ns |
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

The design decisions -- tangent-slope coordinates, completeness without a
run-time branch, one inversion per scalar multiplication, S = M -- are written
up in `../x86_64/README.md`, with the measurements. `../arm32/README.md` has
the Cortex-M figures: code size, stack, and the UMAAL inner loop.
