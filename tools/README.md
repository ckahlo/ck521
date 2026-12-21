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
