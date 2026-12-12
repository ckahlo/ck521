# ck521r1 -- ARM64 / AArch64 field arithmetic

`fp521_arm64.c` -- F_p arithmetic for ck521r1, 9 x 64-bit limbs, R = 2^576,
Montgomery (schoolbook multiply + reduction). Portable C: the
`unsigned __int128` products lower to `MUL` + `UMULH` on AArch64 and the
accumulation to `ADDS`/`ADCS`, so `-O2` already yields the expected instruction
pattern. The modulus has 55 spare bits in the top limb (noCarry applies).

Build & self-test (host or target):
```
gcc -O2 -o fp521_arm64 fp521_arm64.c && ./fp521_arm64
```
Checks: toM/frM round-trip, 7*11==77, (p-1)^2==1, a*a^(p-2)==1, the curve
equation at x=1, and reproduction of the canonical even base-point Gy.
Verified here on x86-64 (the limb arithmetic is architecture-independent);
re-run on the target to confirm the toolchain.

Constants (Q, -p^-1 mod 2^64, R^2, R mod p) are in
`../../reference/fieldarith/ck521r1-montgomery.md`.

Optional next step (not included, must be verified on target): hand `MUL`/`UMULH`
+ `ADCS` assembly for the 9-limb multiply, or the gnark-crypto/goff generated
amd64/arm64 field.
