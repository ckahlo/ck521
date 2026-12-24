# ck521r1 -- x86-64 build of the portable-C implementation in ../common
#
# make            build and run KAT, the fiat-crypto differential test, self-tests
# make bench      breakdown of a scalar multiplication in cycles (rdtsc)
# make bench-time the same in wall-clock ns
# make flags      compiler flags compared
# make constants  regenerate the headers (64-bit limbs) from ../../params
#
# Do NOT build with -march=native: on hosts with AVX-512 the compiler
# vectorises the carry chains and the field multiplication gets 1.6x slower.
# See README.md.

BITS = 64
LAYOUT = chain_13x6
CPU ?= 3
RUN  = taskset -c $(CPU)
include ../common/rules.mk

# MULX=1: the field multiplication core from fp521_mulx.S (BMI2 + ADX,
# Broadwell and later, Zen). Default on when the host is x86-64, so that the
# 64-bit build still runs as portable C elsewhere; MULX=0 for the plain C.
MULX ?= $(if $(filter x86_64 amd64,$(shell uname -m)),1,0)
ifeq ($(MULX),1)
CFLAGS += -DCK521R1_MULX
FIELD += fp521_mulx.S
HDRS += fp521_mulx.S
endif

fp521_mulx.S: gen_mulx.py ck521r1_params.h
	python3 gen_mulx.py

bench: bench_bin
	@$(RUN) ./bench_bin 2>/dev/null || ./bench_bin

bench_bin: $(CURVE) bench.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(CURVE) bench.c

flags: $(FIELD) $(COMMON)/selftest_field.c
	@for f in "-O2" "-O3" "-O3 -funroll-loops" "-O2 -march=native" \
	          "-O3 -march=native" "-O3 -march=native -mno-avx512f"; do \
	  $(CC) $$f -fno-strict-aliasing -I. -o /tmp/ck_fl $(FIELD) $(COMMON)/selftest_field.c 2>/dev/null \
	    || { printf "%-36s build failed\n" "$$f"; continue; }; \
	  out=$$($(RUN) /tmp/ck_fl 2>/dev/null || /tmp/ck_fl); \
	  ok=$$(echo "$$out" | grep -c "all comparisons pass"); \
	  m=$$(echo "$$out" | grep "CIOS, interleaved" | awk '{print $$2}'); \
	  printf "%-36s selftest:%s  M=%s ns\n" "$$f" "$$ok" "$$m"; done

cpuinfo:
	@grep -m1 'model name' /proc/cpuinfo
	@echo "cores: $$(nproc)"
	@for f in bmi2 adx avx2 avx512f avx512dq avx512vl avx512ifma; do \
	  if grep -q -m1 " $$f" /proc/cpuinfo; then echo "  $$f: yes"; else echo "  $$f: NO"; fi; done

clean::
	rm -f bench_bin /tmp/ck_fl

.PHONY: bench flags cpuinfo
