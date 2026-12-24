# ck521r1 -- ARM32 / ARMv7, 32-bit limbs

This directory builds `../common` with 17 x 32-bit limbs, R = 2^544. The
sources are the same portable C as for x86-64; only the generated headers
differ. `make` builds and tests on the host, `make m4` cross-compiles for a
Cortex-M4 with clang and reports what an IoT port needs to know first.

## What replaced the previous file

The earlier `fp521_arm32.c` was a 48-line field reference with a `main()`:
every function `static`, so nothing to link against; not constant time --
the comparison in `csub` exited early, `fsub` branched on the borrow, and the
carry propagation in the reduction was a `while (c)` of data-dependent length;
and it used the separated multiply with a 36-word temporary where CIOS needs
18. It was never checked against `../../reference/fiat/ck521r1_32.c`, the
verified 32-bit field in this repository. All of that is gone: the field here
passes the differential test against that file (20000 random pairs and the
edge cases, every result identical), the curve layer and ECDSA/ECDH come
with it, and `make` runs the same KAT as x86_64.

## Cortex-M4, measured on the cross build (`make m4`)

| | |
|---|---|
| code, `.text`, `-O2` | fp521 6138 B, ec521 6448 B, ecdsa521 3448 B: **16.0 kB** for field, curve, ECDSA, ECDH, fixed-base comb; of that the safegcd inversion 1.2 kB (with its limb loops not unrolled -- unrolled it was 3.0 kB), the lazy additions and `fe_reduce` 1.0 kB, and the two reference exponentiations 0.5 kB, which a linker with `--gc-sections` drops |
| tables, `.rodata` | **16.4 kB**: the comb table (105 entries, 14.3 kB) and its lookup sequence |
| inner loop of `fe_mul_cios` | **12 x UMAAL** (plus one UMLAL and one MUL): the 32x32+32+32 step the C expresses is what the compiler emits; no assembly needed for that |
| stack, deepest path | ECDSA sign **2.3 kB** (through the comb), verify 4.9 kB, ECDH 4.7 kB; the inversion path `fe_inv` + `sg_inverse` is 0.6 kB, below the table-building path in every operation |

The comb is `chain_10x4` of `../common/README.md`, chosen for the smaller
table: 13 tables of 4 teeth, 105 entries, 9 doublings and 130 mixed additions
per [k]G. On the host it runs 2.6 x faster than the variable-base path; on the
device the table lives in flash and `pt_mul_fixed` needs 840 bytes of stack
where `pt_mul` needs 2096, which is why signing is the cheapest of the three
operations here.

Where the stack goes: `pt_mul` holds the window table (8 affine entries of
2 x 17 words, 1088 bytes) for the whole chain, and `pt_table` builds it with
one Jacobian point, the eight Z coordinates and eight prefix products. That
was 7.7 kB before the build was restructured (suffix as a running product,
odd multiples written straight into the output table, `jac_add` on eight
temporaries instead of thirteen, scratch reused in `pt_mul` and `ecdsa_verify`).

The table of eight entries is the floor for this design, not a choice: a
smaller table means windows of 2 or 3 bits, and those are exactly the widths
at which ck521r1 has an exceptional scalar (see the completeness argument in
`../x86_64/README.md`). Going below about 4 kB therefore means a different
scalar-multiplication method, not a smaller window.

Not measured here: cycles on a real Cortex-M. The host run gives the shape --
S/M = 1.006, inversion 20 M by safegcd (was 782 M as a^(p-2); see
`../x86_64/README.md`), a full [k]P at about 6080 M -- and the device
will differ in the ratio of multiplication to addition, since UMAAL makes the
multiply relatively cheaper than on x86. The `make bench-time` binary runs
anywhere with a C library and `clock_gettime`.

## Building for a device

`make m4` compiles only; it uses the stubs in `m4/` in place of a libc so that
no target toolchain beyond clang is needed. For a real build, compile the
three sources of `../common` with your toolchain and `-I` pointing at this
directory, and provide `memcpy` and `memset`. There are no other dependencies,
no heap, no global state apart from the watchdog counter `pt_exceptions`.
