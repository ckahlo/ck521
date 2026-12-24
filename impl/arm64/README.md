# ck521r1 -- ARM64 / AArch64 build

The portable C of `../common` with 64-bit limbs (9 x 64, R = 2^576) and the
`chain_13x6` fixed-base comb, the same instantiation as `../x86_64` minus the
x86 assembly. The `__uint128_t` products lower to `MUL` + `UMULH` and the
accumulation to `ADDS`/`ADCS`; `-O3` yields that pattern without help. This
directory replaces the earlier standalone `fp521_arm64.c` (field only, not
constant time, never checked against fiat-crypto); everything here runs the
same tests as the other targets: the KAT file, the differential test against
`../../reference/fiat/ck521r1_64.c` (20000 random pairs, the edge cases and
the lazy inputs), the field and curve self-tests, the comb against the
variable-base path.

## Measured on an Apple M4 (Linux VM, clang/gcc `-O3 -funroll-loops`)

| | |
|---|---|
| field multiplication M | 46.6 ns |
| inversion (safegcd) | 55 M |
| full [k]P, variable base | 307 us |
| [k]G through the comb | see `make selftest` |
| ecdsa_sign / verify / ecdh | 81 / 392 / 306 us |

The host was a VM; treat the figures as the shape of the cost. The design
notes (tangent-slope coordinates, completeness without a run-time branch, one
safegcd inversion per scalar multiplication, lazy reduction between
multiplications) are in `../x86_64/README.md`.

## What an AArch64 assembly multiplication would bring

On x86-64 the hand-written `MULX`/`ADX` multiplication took M from 286 to
168 cycles and a `[k]P` down 37 per cent. The AArch64 equivalent is
`MUL`/`UMULH` into `ADDS`/`ADCS` chains; the compiler already emits exactly
those instructions from the `__uint128_t` code, so the gain would come from
register allocation and the accumulator rotation, not from the instruction
choice. Not done; the figures above are the baseline it would have to beat.
