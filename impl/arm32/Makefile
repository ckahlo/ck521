# ck521r1 -- ARM32 / ARMv7 (Cortex-M, -R, -A32) build of ../common, 32-bit limbs
#
# make            build on the HOST and run KAT, fiat-crypto differential test,
#                 self-tests -- the sources are portable, the limb width is the
#                 only thing that differs from x86_64
# make bench-time cost breakdown in wall-clock ns, on whatever runs it
# make m4         cross-compile for Cortex-M4 with clang: code size, stack use
#                 per function, and whether the inner loop became UMAAL
# make constants  regenerate the headers (32-bit limbs) from ../../params

BITS = 32
LAYOUT = chain_10x4
include ../common/rules.mk

# Cross build. No target libc is needed: the sources use memcpy/memset only,
# declared in m4/stub.h; link against your own runtime on the device.
XCC   ?= clang --target=thumbv7em-none-eabi -mcpu=cortex-m4 -mthumb -mfloat-abi=soft
XFLAGS = -O2 $(if $(wildcard ck521r1_comb.h),-DCK521R1_COMB) -ffreestanding -nostdinc -I../../m4 -I../.. -include ../../m4/stub.h -fstack-usage

m4: m4/stub.h
	@mkdir -p m4/out && cd m4/out && for f in fp521 ec521 ecdsa521; do \
	  $(XCC) $(XFLAGS) -c ../../$(COMMON)/$$f.c -o $$f.o || exit 1; done
	@echo "--- size: .text = code, .rodata = tables (bytes) ---"; llvm-size -A m4/out/*.o 2>/dev/null | grep -E "^(m4|\.text|\.rodata)" || size m4/out/*.o
	@echo "--- stack per function (bytes) ---"; cat m4/out/*.su | sort -t'	' -k2 -n -r | \
	  awk -F'\t' '{split($$1,a,":"); printf "  %-16s %5s\n", a[3], $$2}' | head -8
	@echo "--- multiply instructions in fe_mul_cios ---"; llvm-objdump -d m4/out/fp521.o | \
	  awk '/<fe_mul_cios>:/{f=1} f&&/^$$/{f=0} f' | grep -oE '\b(umaal|umlal|umull|mul)\b' | sort | uniq -c

clean::
	rm -rf m4/out

.PHONY: m4
