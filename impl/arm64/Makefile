# ck521r1 -- ARM64 / AArch64 build of the portable-C implementation in ../common
#
# make            build and run KAT, the fiat-crypto differential test, self-tests
# make bench-time breakdown of a scalar multiplication in wall-clock ns
# make bench-sig  ecdsa_sign, ecdsa_verify and ecdh in wall-clock us
# make constants  regenerate the headers (64-bit limbs, comb chain_13x6)
#
# The 64-bit limbs and the chain_13x6 comb are the same as ../x86_64; what
# differs is the compiler's lowering of the __uint128_t products (MUL/UMULH
# and ADDS/ADCS here). No assembly yet; see README.md.

BITS = 64
LAYOUT = chain_13x6
include ../common/rules.mk
