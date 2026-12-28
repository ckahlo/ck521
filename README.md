# ck521

ck521 is a rigid, deterministic procedure for generating elliptic curves in
short-Weierstrass form over a 521-bit prime field, built for secure elements
and their accelerators: their standard APIs accept short-Weierstrass domain
parameters and nothing else, so for everyone who cannot ship a re-certified
card operating system the domain parameters are the only lever. The procedure
is normative; its only free input is a published name tag. **ck521r1**
(tag `ck521r1-20261210T2300Z`) is one curve produced by it, given in full as
the worked and verified instance -- not a claim that this particular curve
must be the one adopted.

## The draft

The specification lives in `spec/`, source and rendered forms side by side:

- [`spec/draft-kahlo-ck521-00.html`](spec/draft-kahlo-ck521-00.html) -- rendered HTML (self-contained)
- [`spec/draft-kahlo-ck521-00.txt`](spec/draft-kahlo-ck521-00.txt) -- plain-text Internet-Draft
- [`spec/draft-kahlo-ck521-00.xml`](spec/draft-kahlo-ck521-00.xml) -- xml2rfc v3
- [`spec/draft-kahlo-ck521-00.md`](spec/draft-kahlo-ck521-00.md) -- kramdown-rfc source

Rendered online via GitHub Pages (served from `/docs` on the `gh-pages` branch):
<https://ckahlo.github.io/ck521/> (same file also at `/draft-kahlo-ck521-00.html`).

The rendered files are regenerated from the Markdown source with `./build-rfc.sh`.

## Design

One goal -- structure-freeness (nothing-up-my-sleeve) -- for every parameter,
each served by the mechanism with the least residual designer freedom:

- **p** and **A** are verifiably pseudo-random from a single common pi-seed
  (differing only by hash label); a minimal choice there would reintroduce
  structure (a special-form prime; a special A such as -3).
- **B** is the minimal value satisfying a fully pre-committed acceptance
  predicate -- structure-free and leaving no bits to grind.

ck521r1 has prime order n (cofactor 1), a prime-order quadratic twist
(cofactor 1), p = 3 (mod 4), a large embedding degree, no class-number-1 CM
j-invariant, and a large CM field discriminant (class-group ideal-order test).
A is not A = -3, but is incidentally F_p-isomorphic to an A = -3 curve, so the
-3 fast-doubling path is available as an optional optimisation without A being
chosen for it.

## Parameters

`params/ck521r1.txt` (human-readable) and `params/ck521r1.json` (machine-readable).
The base point G sits at the smallest admissible x-coordinate, X = 1; compressed
it is `0x02 || 00..01` (the full 66-octet X for x=1; SEC1 67 octets).

## Verify it yourself

```bash
python3 tools/verify521.py \
  --p 0x1f30b67b58c9bdac31493802560ef38c4a5126661bf39f1817d87abec58b968f1663185e6b00df6f5a98098cbac3914837da0c01e36e9ed9561123b0110dfe27093 \
  --A 0x96628fa68412b8610f4c7abcf6e4fa049954b0cf0356517000a6868e192c1933c4d25c96a4b5189faa81b4fc7ef094c2aa575b8e8003d44e8ab14124aa7087407d \
  --B 0xbfde \
  --n 0x1f30b67b58c9bdac31493802560ef38c4a5126661bf39f1817d87abec58b968f1799fbcfba6f875188f90ebcf900baf86a700cf649a6de1e27b2f5741b55f35410f \
  --trust-n
```

Proves p, n and the twist prime (APR-CL), the class-group / CM test, embedding
degree and the -D square check. Drop `--trust-n` to re-count #E via SEA
(`ellcard`, needs PARI `seadata-big`). Functional ECDH/ECDSA and the
known-answer vectors: `tools/curvetests.py` (see `tools/README.md`).

## Layout

```
spec/          specification: MD source + rendered HTML/TXT/XML (Internet-Draft form; IETF Trust terms)
params/        domain parameters (txt + json)
test-vectors/  ECDSA / ECDH known-answer vectors
tools/         reference generation & verification (frozen; SHA-256 in tools/README.md)
reference/     portable C and Go field arithmetic + Montgomery constants
impl/          platform sample-implementation templates (ARM32/64, x86-64, Rust, ESP32, Java Card)
```

## Licensing

Code is under the Apache License 2.0 (`LICENSE`), which includes an explicit
patent grant. The specification text in `spec/` is subject to the IETF Trust
Legal Provisions (`trust200902`) per its own boilerplate, not the Apache license.
See `NOTICE`.
