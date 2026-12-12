# ck521r1 — ARMv7 / 32-bit (ARM32) (sample implementation template)

**Status: TEMPLATE / TODO.** Placeholder for a platform-optimised field/curve
implementation. Field constants and the correctness oracle are in
`../../reference/fieldarith/ck521r1-montgomery.md` and `../../reference/`.
Validate any implementation against `../../test-vectors/ck521r1-kat.json`
and `tools/verify521.py`.

- Representation: 17 x 32-bit limbs, R = 2^544 (23 spare top bits -> noCarry).
- Core multiply primitive: `UMAAL` (32x32 + 32 + 32 -> 64, no carry handling).
- CIOS Montgomery; constants `Q32`, `QINV_NEG32`, `R2_32`, `ONE_MONT32`.

