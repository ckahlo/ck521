# Reference generation & verification tools

Frozen reference versions (SHA-256) -- these files reproduce the parameters and
vectors in `../spec/` and `../test-vectors/`:

```
curvegen521.py  cf92b2a641befa062e9a5358681175ec9ba1f736042e35b8ea3fce904a6ad485
verify521.py    e407327e2ac1b7dae3bd48656d732b132a1eb04840a211e9fd0c53338466f6fe
curvetests.py   2bdaccebf3e3b9e76aea3cab29402d51dc5b1f9db94cec1debeee78ef5ad6d04
```

Dependencies: Python 3, `cypari2` (PARI/GP) for the primality proofs; `gmpy2` in the
generator. These three files are covered by the repo's Apache-2.0 LICENSE; they carry
no per-file header so the digests above stay valid.

## Verify the curve (one command)

```bash
python3 verify521.py \
  --p 0x1f30b67b58c9bdac31493802560ef38c4a5126661bf39f1817d87abec58b968f1663185e6b00df6f5a98098cbac3914837da0c01e36e9ed9561123b0110dfe27093 \
  --A 0x96628fa68412b8610f4c7abcf6e4fa049954b0cf0356517000a6868e192c1933c4d25c96a4b5189faa81b4fc7ef094c2aa575b8e8003d44e8ab14124aa7087407d \
  --B 0xbfde \
  --n 0x1f30b67b58c9bdac31493802560ef38c4a5126661bf39f1817d87abec58b968f1799fbcfba6f875188f90ebcf900baf86a700cf649a6de1e27b2f5741b55f35410f \
  --trust-n
```

`--trust-n` proves the properties on the supplied n (APR-CL for p, n, twist; Option-D
CM test; embedding degree; -D square check). Drop `--trust-n` to re-count #E via SEA
(`ellcard`), which needs PARI `seadata-big`. Functional ECDH/ECDSA + KAT:
`python3 curvetests.py --kat --label minimal-b --p ... --A ... --B ... --n ... --gx 0x1 --gy ...`.

## Prove #E = n without SEA and without PARI

```bash
python3 order_proof.py              # add --self-test for the checker's negative tests
```

`order_proof.py` (Python standard library only) proves #E = n from four facts: G is
on the curve, n is prime, n*G = O, and 2n > p + 1 + 2*sqrt(p) (Hasse). No point count
is involved, so this claim needs neither `--trust-n` nor `seadata-big`. Primality of
p, n and the twist order is taken from the ECPP certificates in
`../params/ck521r1-ecpp.json`, which the script checks itself, step by step.

`ecpp_cert.py` regenerates those certificates (PARI `primecert`; needs `cypari2` or
`cypari`). ECPP is randomized, so a new run yields different, equally valid chains.

Both scripts and the certificate file are not part of the frozen set above yet.

## Check that the addition formula is complete on ck521r1

```bash
python3 complete_add.py              # add --self-test for the exhaustive small-field search
```

`complete_add.py` (Python standard library only) checks the complete projective
addition of Renes, Costello and Batina (EUROCRYPT 2016, Algorithm 1, general a) with
exact polynomial arithmetic over Z in a, b and the six projective coordinates:

- the 40-step straight-line program computes exactly the closed formulas X3, Y3, Z3;
- for affine P, Q the result is the chord rule (x1 != x2) or the tangent rule (P = Q),
  and Z3 is, up to the constant 1 or 8, the numerator of the y-coordinate of P - Q
  (y1^3 for P = Q);
- Q = -P gives (0 : Y3 : 0) with Y3 the numerator of the y-coordinate of 2P, and the
  point at infinity (0 : 1 : 0) is the neutral element.

Hence the formula can only fail for pairs where P - Q has order 2. ck521r1 has prime
order n (see `order_proof.py`), so there is no such point and the formula is valid
for every pair of points, including doubling, inverses and the point at infinity.
The script checks the instance conditions (p > 3, the constants are units mod p, n
odd) and a few sums on the curve. `--self-test` runs all curves and all point pairs
over F_5, F_7, F_11 and F_13: the formula fails exactly where P - Q has order 2 and
agrees with the affine group law everywhere else.

This is a computer-algebra check of polynomial identities, not a proof in a proof
assistant. It is not part of the frozen set above yet. The formula is used by
`../reference/fiat/ck521r1_ec.c`.
