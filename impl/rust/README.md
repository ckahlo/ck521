# ck521r1 — Rust (portable + intrinsics) (sample implementation template)

**Status: TEMPLATE / TODO.** Placeholder for a platform-optimised field/curve
implementation. Field constants and the correctness oracle are in
`../../reference/fieldarith/ck521r1-montgomery.md` and `../../reference/`.
Validate any implementation against `../../test-vectors/ck521r1-kat.json`
and `tools/verify521.py`.

- Portable: 64x64->128 via `u128`; same CIOS structure as `reference/c/fp521_ref.c`.
- Optional: target-feature intrinsics for x86-64 (ADX/BMI2) / AArch64.
- `no_std` friendly; constant-time inversion (addition chain or binary ext-GCD).

