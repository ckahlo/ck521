# Platform sample implementations

Optimised, platform-specific field/curve arithmetic for ck521r1. **All entries are
templates/TODO** -- scaffolding to be filled in. The authoritative, correctness-first
reference is in `../reference/` (portable C and Go, CIOS Montgomery); the field
constants are in `../reference/fieldarith/ck521r1-montgomery.md`.

Every implementation MUST reproduce the base point G from (p, A, B) and pass the
vectors in `../test-vectors/ck521r1-kat.json`.

| Target | Limbs | Key primitive |
|---|---|---|
| arm32   | 17x32 | UMAAL |
| arm64   | 9x64  | MUL/UMULH |
| x86_64  | 9x64  | MULX + ADCX/ADOX |
| rust    | 9x64  | u128 / intrinsics |
| esp32   | 17x32 | Xtensa MAC / RV32 MULHU |
| javacard| --    | explicit EC domain params on SE |
