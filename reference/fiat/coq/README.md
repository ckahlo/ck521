# Coq check of the ck521r1 instance

`../ck521r1_64.c` and `../ck521r1_32.c` were written by fiat-crypto's release binary.
fiat-crypto's correctness proof is generic in the modulus, and the binary is that
pipeline after extraction to OCaml. This directory repeats the synthesis for ck521r1
inside Coq and instantiates the correctness theorems for exactly this modulus
(m = p) and word size.

## What is checked

For each word size:

1. **The file, recomputed by Coq** (`Cli.v.in`). `ForExtraction.FiatCrypto.PipelineMain`
   from fiat-crypto's `CLI.v` is the function the `fiat_crypto` binary is extracted
   from. Coq evaluates it (`vm_compute`) on the argument vector recorded in the first
   line of the C file, with an input/output driver that only collects what would be
   written. The resulting text must equal the C file byte for byte.

2. **One Coq file per synthesized C function** (`Op.v.in`, 19 functions):
   - the synthesis of the function runs in Coq and yields an expression E of
     fiat-crypto's intermediate language and the C lines L;
   - the kernel checks `pipeline = Success E` and `printed pipeline = (L, E)`; both
     are `Qed`-closed, so the kernel re-runs the computation itself;
   - where fiat-crypto has a correctness lemma (16 functions), it is applied to E.
     For `mul` the resulting theorem reads: for all a, b with `valid a` and `valid b`,
     `eval (from_montgomery (E a b)) mod m = (eval (from_montgomery a) * eval
     (from_montgomery b)) mod m` and `valid (E a b)`. `Print Assumptions` answers
     "Closed under the global context", i.e. no axioms;
   - `instance_check.py` checks that L occurs exactly once in the C file and that
     the 19 blocks together are the file from its first function to its end.

   Each file also proves, checked by the kernel, that the pipeline's side conditions
   hold for (m, w): the Montgomery constants exist and the limbs cover m
   (`check_args`).

## Result

64 bit, `ck521r1_64.c` (SHA-256 `53f18b00...4f366110`): all checks passed.

| function | recomputed text in file | theorem for m = p, w = 64 | Coq run |
|----------|-------------------------|---------------------------|---------|
| whole file via the command-line function | identical, 254,606 bytes | - | 7 min |
| `addcarryx_u64`, `subborrowx_u64`, `mulx_u64`, `cmovznz_u64` | once each | yes, no axioms | 20 s |
| `mul`, `square` | once each | yes, no axioms | 4 min |
| `add`, `sub`, `opp` | once each | yes, no axioms | 20 s |
| `from_montgomery`, `to_montgomery` | once each | yes, no axioms | 4 min |
| `nonzero`, `selectznz` | once each | yes, no axioms | 20 s |
| `to_bytes`, `from_bytes` | once each | yes, no axioms | 25 s |
| `set_one` | once | yes, no axioms | 3 min |
| `msat`, `divstep`, `divstep_precomp` | once each | none: fiat-crypto has no lemma | up to 4 min |

A Coq run is one file; about 15 s of it is loading the library. The files run in
parallel: the whole 64-bit check took 7 minutes on eight cores.

The 19 blocks cover the file from byte 4,860 to the end. The 4,860 bytes before
that (header comment, `#include`, typedefs, macros, `value_barrier`) are covered by
check 1 only.

32 bit, `ck521r1_32.c` (SHA-256 `a27e7fe4...a1e0d25c`): all checks passed, with the
same outcome per function.

| function | recomputed text in file | theorem for m = p, w = 32 | Coq run |
|----------|-------------------------|---------------------------|---------|
| whole file via the command-line function | identical, 779,508 bytes | - | 64 min |
| `addcarryx_u32`, `subborrowx_u32`, `mulx_u32`, `cmovznz_u32` | once each | yes, no axioms | 20 s |
| `mul`, `square`, `to_montgomery` | once each | yes, no axioms | 42 min |
| `from_montgomery` | once | yes, no axioms | 40 min |
| `add`, `sub`, `opp`, `nonzero`, `selectznz` | once each | yes, no axioms | 20 s |
| `to_bytes`, `from_bytes` | once each | yes, no axioms | 25 s |
| `set_one` | once | yes, no axioms | 30 min |
| `msat`, `divstep`, `divstep_precomp` | once each | none: fiat-crypto has no lemma | up to 32 min |

Here the 19 blocks cover the file from byte 5,096 to the end. With 17 limbs one
synthesis of `mul` takes 13 to 16 minutes inside Coq, and each file runs it three
times (once to obtain the result, twice in the kernel). The whole 32-bit check took
64 minutes on eight cores. Peak memory was not measured; 11 GB were in use a few
minutes into the run.

Negative tests of the check itself (64 bit, done by hand on copies): with the
`unfold_value_barrier` or the `static` option flipped in `Op.v.in`, or with m + 2
in place of m, Coq still proves a theorem, as it should, since the lemmas hold for
every option set and do not need m to be prime. The recomputed text then no longer
occurs in the C file, so the comparison fails. It is this text comparison that ties
a theorem to the file. One flipped bit in a copy of the C file makes check 1 fail.

## What this establishes, and what it does not

- Established, given Coq's kernel and its bytecode machine: the expressions that 16
  of the C functions are printed from meet fiat-crypto's specifications for m = p,
  and the C text in the files is what fiat-crypto's printer gives for them. The
  OCaml extraction, the OCaml compiler and the release binary are out of the chain
  for these files: Coq produced the same bytes.
- Still trusted: the specification itself (`COperationSpecifications.v`, with
  `valid`, `eval` and `from_montgomery`); the C printer (`Stringification/C.v`),
  which runs inside Coq here but has no proof that the C it prints means what the
  expression means; the C compiler and the machine.
- `value_barrier_u64` / `_u32` is not synthesized. The C printer emits it in the
  preamble as fixed text: an inline-assembly identity function for GCC and clang, a
  plain macro otherwise.
- No theorem for `msat`, `divstep` and `divstep_precomp`. fiat-crypto v0.1.6 prints
  a specification above them but proves no lemma that connects it to the pipeline
  output, and that text is wrong in three places (erratum in `../README.md`).
  `../ck521r1_ec.c` does not use these functions.
- The equalities are checked with `vm_compute`, so Coq's bytecode machine is part
  of the trusted base. The byte comparison happens outside Coq, in
  `instance_check.py` (`coq_string` removes Coq's quoting of the printed string).
- Nothing here is about timing or side channels; see `../README.md`.

## Reproduce

```bash
./toolchain.sh                 # OCaml 4.14, findlib, zarith, dune, Coq 8.20.1 -> ./work/prefix
./fiat-crypto.sh               # fiat-crypto v0.1.6 library up to src/CLI.vo -> ./work/fiat-crypto
python3 instance_check.py      # both word sizes; --width 64 for one
```

No root and no opam: everything is built from GitHub sources below `./work`
(set `CK521_COQ_WORK` for another place). Needed on the machine: git, make, a C
compiler, m4, the GMP headers and Python 3. Measured on eight x86-64 cores with
31 GB: toolchain 4 min, library 13 min, 64-bit check 7 min, 32-bit check 64 min.

Versions of the run recorded above:

| component | version |
|-----------|---------|
| Coq | 8.20.1 (fiat-crypto v0.1.6 requires 8.20 or later) |
| OCaml, findlib, zarith, dune | 4.14.5, 1.9.8, 1.14, 3.14.0 |
| fiat-crypto | v0.1.6, commit `9d0682462646bf645cba7409fa45794dee0418aa` |
| rewriter, coqprime, coqutil | `5db7ca19`, `4059a089`, `b8bb9bcc` (the submodule commits of v0.1.6) |
| C compiler for the toolchain | gcc 16.2.0, Linux x86-64 |

Notes on the scripts:

- `OCAMLPATH` is set explicitly: dune does not find the findlib and zarith
  libraries of this prefix otherwise, and the rewriter plugin needs `coq-core`.
- OCaml is configured with `CC="gcc -std=gnu17"`, because GCC 15 and later default
  to C23.
- fiat-crypto is built with `SKIP_BEDROCK2=1`; only `coqprime`, `rewriter` and
  `coqutil` are needed besides fiat-crypto itself.
- The options in `Op.v.in` (`popts`, `sopts`) restate what the command line sets
  for `--lang C --inline --static --use-value-barrier`. The correctness lemmas hold
  for every choice of options; a wrong choice would show as a text mismatch.

## Files

| file | purpose |
|------|---------|
| `toolchain.sh`, `fiat-crypto.sh` | build Coq and the fiat-crypto library |
| `Cli.v.in` | the command-line run inside Coq |
| `Op.v.in`, `Correct.v.in` | per-function check and theorem |
| `instance_check.py` | generates the Coq files, runs them in parallel, compares, reports |
