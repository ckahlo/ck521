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

- fiat-crypto's synthesis pipeline is implemented and proven correct in Coq. For the
  given modulus and word size it derives code that meets the pre- and postconditions
  printed above each function. For `mul`, for example: inputs below m, output below
  m, and `eval (from_montgomery out1) mod m = (eval (from_montgomery arg1) * eval
  (from_montgomery arg2)) mod m`.
- Trusted, not proven: the extraction of that pipeline from Coq to OCaml and its
  compilation, the final printing step to C, and the C compiler. fiat-crypto's
  README states that only the Bedrock2 backend comes with proofs and that "none of
  the other backends have any proofs about them".
- No Coq proof object for this particular instance has been checked. Running the
  synthesis for this prime inside Coq would close that gap up to the C printer.
- Constant time is a source-level property here: straight-line code, and
  `--use-value-barrier` shields the conditional moves from compiler pattern matching.
  It is not a side-channel evaluation of any compiled binary or device.

The cross-check above and `test_fiat.py` address the unproven tail of that chain:
agreement of three builds guards against a miscompiled generator, the differential
test against a wrong C rendering or a compiler problem on the test machine.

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

## Licence

fiat-crypto is licensed MIT OR Apache-2.0 OR BSD-1-Clause and is used here under
Apache-2.0. `test_fiat.py` is under this repository's Apache-2.0 licence; the
inversion wrapper inside it follows fiat-crypto's
`inversion/c/inversion_template.c`.
