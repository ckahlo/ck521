# fiat-crypto field arithmetic for ck521r1

`ck521r1_64.c` is the unmodified output of fiat-crypto's word-by-word Montgomery
synthesis for the ck521r1 field prime with 64-bit limbs (9 limbs, R = 2^576). It
provides `mul`, `square`, `add`, `sub`, `opp`, `to_montgomery`, `from_montgomery`,
`nonzero`, `selectznz`, `to_bytes`, `from_bytes`, `set_one`, `msat`, `divstep` and
`divstep_precomp`, each with its specification in the comment above the function.

It complements `../c/fp521_ref.c`. That file is the short, readable oracle and is
not constant time. This file is machine-generated, straight-line code: no branches,
no loops and no data-dependent array indices at the source level.

## Provenance

- Generator: fiat-crypto `v0.1.6-227-g88d4884b1` (mit-plv/fiat-crypto@88d4884), the
  js_of_ocaml build from the project's own gh-pages deployment (commit c0bff66),
  run under Node.js 22 with `fiat_js_run.js`. Synthesis took about 9 minutes.
- Arguments (also recorded in the first line of the generated file):

  ```
  word-by-word-montgomery --lang C --inline --static --use-value-barrier ck521r1 64 <p> \
    mul square add sub opp from_montgomery to_montgomery nonzero selectznz \
    to_bytes from_bytes one msat divstep divstep_precomp
  ```

  with `<p>` the field prime in decimal.
- SHA-256 of `ck521r1_64.c`:
  `b11290a7ae866b518a91a7818524e27bcd29d37621fda6fde725b4e014e6cb93`

To regenerate with the native binary, run `./fiat_crypto` with the same arguments
and redirect stdout to `ck521r1_64.c`. The same fiat-crypto version is expected to
reproduce the file, possibly except for the invocation path in the first comment
line. This has not been checked: only the JavaScript build was available when the
file was generated.

## What is proven, and what is not

- fiat-crypto's synthesis pipeline is implemented and proven correct in Coq. For the
  given modulus and word size it derives code that meets the pre- and postconditions
  printed above each function. For `mul`, for example: inputs below m, output below
  m, and `eval (from_montgomery out1) mod m = (eval (from_montgomery arg1) * eval
  (from_montgomery arg2)) mod m`.
- Trusted, not proven: the extraction of that pipeline from Coq to OCaml and its
  compilation (here additionally OCaml to JavaScript), the final printing step to C,
  and the C compiler. fiat-crypto's README states that only the Bedrock2 backend
  comes with proofs and that "none of the other backends have any proofs about them".
- No Coq proof object for this particular instance has been checked. Running the
  synthesis for this prime inside Coq would close that gap up to the C printer.
- Constant time is a source-level property here: straight-line code, and
  `--use-value-barrier` shields the conditional moves from compiler pattern matching.
  It is not a side-channel evaluation of any compiled binary or device.

`test_fiat.py` addresses the unproven tail of that chain by differential testing.

## Test

```bash
python3 test_fiat.py            # needs Python 3 and a C compiler
```

The script includes the generated file unchanged, builds a shared library and checks
every function against Python integers: edge values (0, 1, p-1, R, limb boundaries,
...) in all pairs plus random inputs, the Montgomery constants m', R and R^2 from
the draft appendix, an inversion built from `divstep` / `divstep_precomp`, and the
base point equation computed with the generated functions only. Result for the
committed file: all checks passed with 21,156 vectors per function and 333
inversions. Corrupting single constants in a copy of the file makes the test fail.

## 32-bit limbs

Not included yet. With 32-bit limbs the field needs 17 limbs. fiat-crypto's README
quotes about an hour and a 1 GB stack (`ulimit -S -s 1048576`) for a 512-bit prime
at 32 bits with the native binary; the JavaScript build is too slow for that. The
command is the one above with `32` in place of `64`; `test_fiat.py --width 32`
then tests `ck521r1_32.c`.

## Licence

fiat-crypto is licensed MIT OR Apache-2.0 OR BSD-1-Clause and is used here under
Apache-2.0. `test_fiat.py` and `fiat_js_run.js` are under this repository's
Apache-2.0 licence; the inversion wrapper inside `test_fiat.py` follows
fiat-crypto's `inversion/c/inversion_template.c`.
