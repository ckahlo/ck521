# ck521r1 -- x86-64 sample implementation
#
# make            build everything and run the self-tests
# make kat        only the check against ../../test-vectors/ck521r1-kat.json
# make xcheck     only the differential test against ../../reference/fiat
# make bench      breakdown of a scalar multiplication
# make flags      compiler flags compared
# make constants  regenerate the headers from ../../params
#
# Do NOT build with -march=native. On hosts with AVX-512 the compiler
# vectorises the carry chains, the clock drops, and the same computation costs
# markedly more -- measured on two different CPUs (factor 1.6 on an i7-11850H).
# See README.md.

CC     ?= gcc
CFLAGS ?= -O3 -funroll-loops -fno-strict-aliasing -Wall -Wextra
CPU    ?= 3
RUN     = taskset -c $(CPU)

FIELD = fp521_x86_64.c
CURVE = fp521_x86_64.c ec521_x86_64.c
FULL  = fp521_x86_64.c ec521_x86_64.c ecdsa521_x86_64.c
FIAT  = ../../reference/fiat/ck521r1_64.c

all: kat xcheck selftest

selftest: selftest_field selftest_curve
	@echo "--- field arithmetic ---"; $(RUN) ./selftest_field 2>/dev/null || ./selftest_field
	@echo; echo "--- curve layer ---";  $(RUN) ./selftest_curve 2>/dev/null || ./selftest_curve

kat: kat_test
	@$(RUN) ./kat_test 2>/dev/null || ./kat_test

xcheck: xcheck_fiat
	@./xcheck_fiat

bench: bench_bin
	@$(RUN) ./bench_bin 2>/dev/null || ./bench_bin

# Wall-clock variant for hosts without rdtsc (aarch64 and the like).
bench-time: bench_time
	@$(RUN) ./bench_time 2>/dev/null || ./bench_time

selftest_field: $(FIELD) selftest_field.c ck521r1_params.h ck521r1_tv.h
	$(CC) $(CFLAGS) -o $@ $(FIELD) selftest_field.c

selftest_curve: $(CURVE) selftest_curve.c ck521r1_params.h ck521r1_ptvectors.h
	$(CC) $(CFLAGS) -o $@ $(CURVE) selftest_curve.c

kat_test: $(FULL) kat_test.c ck521r1_params.h ck521r1_scalar.h
	$(CC) $(CFLAGS) -o $@ $(FULL) kat_test.c

xcheck_fiat: $(FIELD) xcheck_fiat.c ck521r1_params.h $(FIAT)
	$(CC) $(CFLAGS) -Wno-unused-function -o $@ xcheck_fiat.c $(FIELD)

bench_bin: $(CURVE) bench.c
	$(CC) $(CFLAGS) -o $@ $(CURVE) bench.c

bench_time: $(CURVE) bench_time.c
	$(CC) $(CFLAGS) -o $@ $(CURVE) bench_time.c

flags: $(FIELD) selftest_field.c
	@for f in "-O2" "-O3" "-O3 -funroll-loops" "-O2 -march=native" \
	          "-O3 -march=native" "-O3 -march=native -mno-avx512f"; do \
	  $(CC) $$f -fno-strict-aliasing -o /tmp/ck_fl $(FIELD) selftest_field.c 2>/dev/null \
	    || { printf "%-36s build failed\n" "$$f"; continue; }; \
	  out=$$($(RUN) /tmp/ck_fl 2>/dev/null || /tmp/ck_fl); \
	  ok=$$(echo "$$out" | grep -c "all comparisons pass"); \
	  m=$$(echo "$$out" | grep "CIOS, interleaved" | awk '{print $$2}'); \
	  printf "%-36s selftest:%s  M=%s cycles\n" "$$f" "$$ok" "$$m"; done

constants:
	python3 gen_constants.py

cpuinfo:
	@grep -m1 'model name' /proc/cpuinfo
	@echo "cores: $$(nproc)"
	@for f in bmi2 adx avx2 avx512f avx512dq avx512vl avx512ifma; do \
	  if grep -q -m1 " $$f" /proc/cpuinfo; then echo "  $$f: yes"; else echo "  $$f: NO"; fi; done

clean:
	rm -f selftest_field selftest_curve kat_test xcheck_fiat bench_bin bench_time /tmp/ck_fl

.PHONY: all selftest kat xcheck bench bench-time flags constants cpuinfo clean
