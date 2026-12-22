# fiat-crypto field arithmetic for ck521r1

`ck521r1_64.c` and `ck521r1_32.c` are the unmodified output of fiat-crypto's
word-by-word Montgomery synthesis for the ck521r1 field prime:

| file | limbs | R |
|------|-------|---|
| `ck521r1_64.c` | 9 x 64 bit (needs `__int128`) | 2^576 |
| `ck521r1_32.c` | 17 x 32 bit | 2^544 |

Each provides `mul`, `square`, `add`, `sub`, `opp`, `to_montgomery`,
`from_montgomery`, `nonzero`, `selectznz`, `to_bytes`, `from_bytes`, `set_one`,
`msat`, `divstep` and `divstep_precomp`, with its specification in the comment
above the function.

They complement `../c/fp521_ref.c`. That file is the short, readable oracle and is
not constant time. These files are machine-generated, straight-line code: no
branches, no loops and no data-dependent array indices at the source level.

## Provenance

- Generator: fiat-crypto release `v0.1.6`, native binary
  `Fiat-Cryptography_v0.1.6_Linux_x86_64` from the project's GitHub release
  (SHA-256 `41ed19904870342cf7b77be050ef39d6b929548ed3251b875271c6f3b49fdb0e`),
  invoked as `./fiat_crypto` on Linux x86-64 with a 1 GB stack
  (`ulimit -S -s 1048576`).
- Arguments (also recorded in the first line of each generated file), with `<w>`
  = 64 or 32 and `<p>` the field prime in decimal:

  ```
  ./fiat_crypto word-by-word-montgomery --lang C --inline --static --use-value-barrier \
    ck521r1 <w> <p> mul square add sub opp from_montgomery to_montgomery nonzero \
    selectznz to_bytes from_bytes one msat divstep divstep_precomp
  ```

- Synthesis time: 42 s for 64 bit, 11.5 min for 32 bit.
- SHA-256:

  ```
  53f18b00b53f83fbe02698d2e625fb7cd65134265b58bffcc952966c4f366110  ck521r1_64.c
  a27e7fe457afece0737fe409d714cf43bda1fb484941b6e4b8da31d9a1e0d25c  ck521r1_32.c
  ```

- Cross-check: the project's web builds of the current master
  (`v0.1.6-227-g88d4884b1`; js_of_ocaml and wasm_of_ocaml, run under Node.js 22)
  produce the same files except for the invocation name in the first comment
  line. 64 bit was reproduced with both web builds, 32 bit with the WebAssembly
  build. Three differently compiled instances of the pipeline, on two machines,
  therefore agree byte for byte on the code.

## What is proven, and what is not

- fiat-crypto's synthesis pipeline is implemented and proven correct in Coq. For a
  given modulus and word size it derives code that meets the pre- and postconditions
  printed above each function. For `mul`, for example: inputs below m, output below
  m, and `eval (from_montgomery out1) mod m = (eval (from_montgomery arg1) * eval
  (from_montgomery arg2)) mod m`.
- That proof has been instantiated and checked for this prime, see `coq/README.md`.
  Coq 8.20.1 recomputes the C file from fiat-crypto's command-line function, byte
  for byte, and its kernel checks the correctness theorem for m = p for 16 of the
  19 synthesized functions, without axioms: `mul`, `square`, `add`, `sub`, `opp`,
  `from_montgomery`, `to_montgomery`, `nonzero`, `selectznz`, `to_bytes`,
  `from_bytes`, `set_one` and the helpers `addcarryx`, `subborrowx`, `mulx`,
  `cmovznz`. This is complete for the 64-bit file; the 32-bit run
  was still in progress when this was written.
- No theorem exists for `msat`, `divstep` and `divstep_precomp`, the three functions
  for Bernstein-Yang inversion. fiat-crypto v0.1.6 prints a specification above
  them but has no lemma that ties it to the generated code, and that text contains
  errors (next section). Here they are covered by the differential test only.
  `ck521r1_ec.c` inverts by Fermat and does not use them.
- Trusted, not proven: the final printing step to C, the fixed preamble that the
  printer emits (typedefs, macros and `value_barrier`, an inline-assembly identity
  function), and the C compiler. fiat-crypto's README states that only the Bedrock2
  backend comes with proofs and that "none of the other backends have any proofs
  about them". The extraction of the pipeline to OCaml and the release binary are
  no longer part of the chain for these two files, because Coq itself reproduces
  them.
- Constant time is a source-level property here: straight-line code, and
  `--use-value-barrier` shields the conditional moves from compiler pattern matching.
  It is not a side-channel evaluation of any compiled binary or device.

`test_fiat.py` addresses the unproven tail of that chain: a wrong C rendering or a
compiler problem on the test machine, and the three functions without a theorem.

## Erratum: comments of the Bernstein-Yang functions

The generated files are kept exactly as fiat-crypto wrote them. Three of the
comments in them are wrong and should be read as follows (same in both files):

| function | comment as printed | what the code does |
|----------|--------------------|--------------------|
| `divstep_precomp` | `eval (from_montgomery out1) = ⌊(m - 1) / 2⌋^i` | `((m + 1) / 2)^i mod m`, that is 2^(-i) mod m; i = 1505 for ck521r1 |
| `msat` | `0 ≤ eval out1 < m` | out1 is m itself (`twos_complement_eval out1 = m` is correct), so `eval out1 = m` |
| `divstep`, first case of `out5` | `eval (from_montgomery arg4) - eval (from_montgomery arg4)` | `eval (from_montgomery arg5) - eval (from_montgomery arg4)` |

All three were confirmed numerically on the compiled code. The exponent i is odd
here, so the printed `divstep_precomp` value differs from the true one by its sign
as well as by the missing reduction. Upstream knows the problem: issue #1945 of
mit-plv/fiat-crypto (open since August 2024) and the draft pull requests #2413 and
#2417 (September 2026), which correct the three specifications and add the missing
proofs. They were not merged as of master `88d4884b1` (2026-12-18); upstream's
own files for P-256 and secp256k1 show the same `divstep_precomp` mismatch. Only
comment text is affected: the inversion built from these functions passes
`test_fiat.py`.

## Test

```bash
python3 test_fiat.py            # both widths; needs Python 3 and a C compiler
```

The script includes each generated file unchanged, builds a shared library and
checks every function against Python integers: edge values (0, 1, p-1, R, limb
boundaries, ...) in all pairs plus random inputs, the Montgomery constants m', R
and R^2 from the draft appendix, an inversion built from `divstep` /
`divstep_precomp`, and the base point equation computed with the generated
functions only.

Result for the committed files, on two machines (gcc on Linux x86-64): all checks
passed, with 21,156 vectors per function and 333 inversions at 64 bit and 22,500
vectors per function and 340 inversions at 32 bit. The 32-bit file was tested as
compiled for x86-64, not on a 32-bit target. Corrupting single constants in a copy
of the 64-bit file makes the test fail.

## Point arithmetic

`ck521r1_ec.c` adds the group layer on top of the generated field code. It includes
`ck521r1_64.c` or `ck521r1_32.c` unchanged (`-DCK521_WORD=64` or `32`) and is
hand-written reference code: clarity over speed.

- Addition: the complete projective formula of Renes, Costello and Batina
  (EUROCRYPT 2016, Algorithm 1, general a). `../../tools/complete_add.py` shows that
  on ck521r1 it holds for every pair of points, so doubling, P + (-P) and the point
  at infinity (0 : 1 : 0) take the same code path.
- `ck521r1_scalar_mul`: 521 iterations, each one doubling and one addition, result
  chosen with `selectznz`. No branch or table index depends on the scalar.
- `ck521r1_point_from_affine` rejects coordinates >= p and points off the curve;
  `ck521r1_point_to_affine` inverts Z by Fermat (public exponent p - 2);
  `ck521r1_ecdh` validates the peer point and returns the affine x-coordinate.
- Octet strings are 66 octets, little-endian (the fiat-crypto convention; SEC 1 uses
  big-endian).

```bash
python3 test_ec.py              # both widths, about half a minute
```

`test_ec.py` compares against an independent affine implementation with Python
integers: random sums, a chain with projective inputs, P + P, P + (-P), P + O,
O + O, scalar multiples including 0, n - 1, n, n + 1 and 2^521 - 1, rejection of
invalid points, and the known-answer vectors in `../../test-vectors/ck521r1-kat.json`
(d*G and the ECDH secret in both directions). Result for the committed files (gcc on
Linux x86-64): all checks passed at 64 and 32 bit. Swapping an operand or a constant
in a copy of the C file makes the test fail.

Scope: the field operations carry fiat-crypto's guarantees as described above; the
point layer is tested, not formally verified. "No secret-dependent branch" is a
statement about the source, not about a compiled binary or a device. The scalar is
not blinded and the code has no protection against fault injection. The 32-bit
build was tested as compiled for x86-64, not on a 32-bit target.

## Licence

fiat-crypto is licensed MIT OR Apache-2.0 OR BSD-1-Clause and is used here under
Apache-2.0. `test_fiat.py`, `ck521r1_ec.c` and `test_ec.py` are under this
repository's Apache-2.0 licence; the inversion wrapper inside `test_fiat.py` follows
fiat-crypto's `inversion/c/inversion_template.c`.
