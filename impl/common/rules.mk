# Shared build rules for the portable-C implementation. A target directory
# sets BITS (64 or 32), optionally CFLAGS, and includes this file. It must
# hold the four generated headers for its limb width (make constants).

COMMON ?= ../common
CC     ?= gcc
CFLAGS ?= -O3 -funroll-loops -fno-strict-aliasing -Wall -Wextra -Wno-unused-function -Wno-unused-parameter
CFLAGS += -I.

FIELD = $(COMMON)/fp521.c
CURVE = $(FIELD) $(COMMON)/ec521.c
FULL  = $(CURVE) $(COMMON)/ecdsa521.c
HDRS  = ck521r1_params.h ck521r1_scalar.h ck521r1_tv.h ck521r1_ptvectors.h

all: kat xcheck selftest

kat: kat_test
	@./kat_test

xcheck: xcheck_fiat
	@./xcheck_fiat

selftest: selftest_field selftest_curve
	@echo "--- field arithmetic ---"; ./selftest_field
	@echo; echo "--- curve layer ---";  ./selftest_curve

bench-time: bench_time
	@./bench_time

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

constants:
	python3 $(COMMON)/gen_constants.py --bits $(BITS) --out .

clean::
	rm -f kat_test xcheck_fiat selftest_field selftest_curve bench_time

.PHONY: all kat xcheck selftest bench-time constants clean
