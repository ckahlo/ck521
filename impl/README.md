# Platform sample implementations

Optimised, platform-specific field/curve arithmetic for ck521r1. ARM64 and ARM32 carry a tested portable-C field implementation (verified on
x86-64, reproducing Gy); x86_64 carries field, curve, scalar multiplication,
ECDSA and ECDH, with its field cross-checked against the verified fiat-crypto
code and its costs measured; Rust and ESP32 are still templates. Java Card is
a full curve definition + applet with a build. The authoritative, correctness-first
reference is in `../reference/` (portable C and Go, CIOS Montgomery); the field
constants are in `../reference/fieldarith/ck521r1-montgomery.md`.

Every implementation MUST reproduce the base point G from (p, A, B) and pass the
vectors in `../test-vectors/ck521r1-kat.json`.

| Target | Limbs | Key primitive |
|---|---|---|
| arm32   | 17x32 | UMAAL |
| arm64   | 9x64  | MUL/UMULH |
| x86_64  | 9x64  | MULX + ADCX/ADOX (portable C baseline in place) |
| rust    | 9x64  | u128 / intrinsics |
| esp32   | 17x32 | Xtensa MAC / RV32 MULHU |
| javacard| --    | explicit EC domain params on SE |
