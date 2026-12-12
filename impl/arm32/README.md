# ck521r1 -- ARM32 / ARMv7 field arithmetic

`fp521_arm32.c` -- F_p arithmetic for ck521r1, 17 x 32-bit limbs, R = 2^544,
Montgomery (schoolbook multiply + reduction). Portable C; the 32x32+acc inner
step is exactly what ARMv7 `UMAAL` implements (one instruction, no carry
handling). The modulus has 23 spare bits in the top limb (noCarry applies).
Suited to 32-bit IoT MCUs (Cortex-A32/-R/-M with UMAAL).

Build & self-test (host or target):
```
gcc -O2 -o fp521_arm32 fp521_arm32.c && ./fp521_arm32
```
Same checks as the ARM64 file, incl. reproduction of the base-point Gy. The
32-bit Montgomery constants were cross-checked against
`../../reference/fieldarith/ck521r1-montgomery.md` and verified here on x86-64.

Optional next step (not included, verify on target): the inner multiply as
`UMAAL`-based assembly (umull/umaal), or a generated field.
