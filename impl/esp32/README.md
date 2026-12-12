# ck521r1 — ESP32 (Xtensa LX6/LX7 and ESP32-C RISC-V) (sample implementation template)

**Status: TEMPLATE / TODO.** Placeholder for a platform-optimised field/curve
implementation. Field constants and the correctness oracle are in
`../../reference/fieldarith/ck521r1-montgomery.md` and `../../reference/`.
Validate any implementation against `../../test-vectors/ck521r1-kat.json`
and `tools/verify521.py`.

- Xtensa: 32-bit limbs (17), MAC via `MULL`/`MULUH`; mind the hardware accelerator limits.
- ESP32-C (RISC-V RV32): 32-bit limbs, `MUL`/`MULHU`.
- No special-form reduction -- generic Montgomery; watch flash/RAM budget.

