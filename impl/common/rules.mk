# Shared build rules for the portable-C implementation. A target directory
# sets BITS (64 or 32), optionally CFLAGS, and includes this file. It must
# hold the four generated headers for its limb width (make constants).

COMMON ?= ../common
CC     ?= gcc
CFLAGS ?= -O3 -funroll-loops -fno-strict-aliasing -Wall -Wextra -Wno-unused-function -Wno-unused-parameter
CFLAGS += -I.
# A target with a generated ck521r1_comb.h gets the fixed-base comb.
ifneq ($(wildcard ck521r1_comb.h),)
CFLAGS += -DCK521R1_COMB
COMB_TEST = selftest_comb
endif
COMB ?=

FIELD = $(COMMON)/fp521.c
CURVE = $(FIELD) $(COMMON)/ec521.c
FULL  = $(CURVE) $(COMMON)/ecdsa521.c
HDRS  = ck521r1_params.h ck521r1_scalar.h ck521r1_tv.h ck521r1_ptvectors.h

all: kat xcheck selftest $(COMB_TEST)

kat: kat_test
	@./kat_test

xcheck: xcheck_fiat
	@./xcheck_fiat

selftest: selftest_field selftest_curve
	@echo "--- field arithmetic ---"; ./selftest_field
	@echo; echo "--- curve layer ---";  ./selftest_curve

selftest_comb: $(CURVE) $(COMMON)/selftest_comb.c $(HDRS) ck521r1_comb.h
	$(CC) $(CFLAGS) -o $@ $(CURVE) $(COMMON)/selftest_comb.c
	@echo; echo "--- fixed base ---"; ./selftest_comb

bench-time: bench_time
	@./bench_time

bench-sig: bench_sig
	@./bench_sig

kat_test: $(FULL) $(COMMON)/kat_test.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(FULL) $(COMMON)/kat_test.c

xcheck_fiat: $(FIELD) $(COMMON)/xcheck_fiat.c ck521r1_params.h
	$(CC) $(CFLAGS) -o $@ $(COMMON)/xcheck_fiat.c $(FIELD)

selftest_field: $(FIELD) $(COMMON)/selftest_field.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(FIELD) $(COMMON)/selftest_field.c

selftest_curve: $(CURVE) $(COMMON)/selftest_curve.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(CURVE) $(COMMON)/selftest_curve.c

bench_time: $(CURVE) $(COMMON)/bench_time.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(CURVE) $(COMMON)/bench_time.c

bench_sig: $(FULL) $(COMMON)/bench_sig.c $(HDRS)
	$(CC) $(CFLAGS) -o $@ $(FULL) $(COMMON)/bench_sig.c

# LAYOUT: a layout JSON under $(COMMON)/layouts that the layout checker accepted
# on ck521r1; empty means no comb (fixed base falls back to the variable-base path).
constants:
	python3 $(COMMON)/gen_constants.py --bits $(BITS) --out . $(if $(LAYOUT),--comb $(COMMON)/layouts/$(LAYOUT).json)

clean::
	rm -f kat_test xcheck_fiat selftest_field selftest_curve selftest_comb bench_time bench_sig

.PHONY: all kat xcheck selftest bench-time bench-sig constants clean
