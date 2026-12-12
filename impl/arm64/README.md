# ck521r1 — ARM64 / AArch64 (sample implementation template)

**Status: TEMPLATE / TODO.** Placeholder for a platform-optimised field/curve
implementation. Field constants and the correctness oracle are in
`../../reference/fieldarith/ck521r1-montgomery.md` and `../../reference/`.
Validate any implementation against `../../test-vectors/ck521r1-kat.json`
and `tools/verify521.py`.

- Representation: 9 x 64-bit limbs, R = 2^576 (55 spare top bits -> noCarry).
- Core multiply primitive: `MUL` + `UMULH` (64x64 -> 128), accumulate with `ADCS`/`ADC`.
- CIOS Montgomery; constants `Q`, `QINV_NEG`, `R2`, `ONE_MONT`.

