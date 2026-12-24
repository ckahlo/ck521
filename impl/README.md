# Platform sample implementations

Platform builds of ck521r1. `common/` is one portable-C implementation of
field, curve, scalar multiplication, ECDSA and ECDH, generic in the limb
width, constant time at the source level and cross-checked against the
verified fiat-crypto field at both widths. `x86_64/`, `arm64/` and `arm32/`
instantiate it with 64-, 64- and 32-bit limbs; `x86_64/` adds the MULX/ADX
multiplication in assembly, `arm32/` also cross-builds for Cortex-M4 and
reports code size, stack and the UMAAL inner loop. Rust and ESP32 are
templates. Java Card is a full curve definition +
applet with a build. The authoritative, correctness-first
reference is in `../reference/` (portable C and Go, CIOS Montgomery); the field
constants are in `../reference/fieldarith/ck521r1-montgomery.md`.

Every implementation MUST reproduce the base point G from (p, A, B) and pass the
vectors in `../test-vectors/ck521r1-kat.json`.

| Target | Limbs | Key primitive |
|---|---|---|
| arm32   | 17x32 | UMAAL (emitted from the portable C) |
| arm64   | 9x64  | MUL/UMULH (emitted from the portable C) |
| x86_64  | 9x64  | MULX + ADCX/ADOX (generated assembly, `fp521_mulx.S`; `MULX=0` for the portable C) |
| rust    | 9x64  | u128 / intrinsics |
| esp32   | 17x32 | Xtensa MAC / RV32 MULHU |
| javacard| --    | explicit EC domain params on SE |
