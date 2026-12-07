CC ?= gcc
CFLAGS := -std=c99 -O2 -Wall -Wextra -Werror -pedantic

.PHONY: all verify clean

all: verify_witness_moot_64b

verify_witness_moot_64b: dandelion_witness_moot_64b_v1_0_1.c dandelion_witness_moot_64b_v1_0_1.h
	$(CC) $(CFLAGS) -o $@ dandelion_witness_moot_64b_v1_0_1.c

verify: verify_witness_moot_64b
	@./verify_witness_moot_64b; rc=$$?; echo "C99 rc=$$rc"; test $$rc -eq 255
	@python3 verify_witness_moot_v1_0_1.py --seed 42; rc=$$?; echo "PY3 rc=$$rc"; test $$rc -eq 255

clean:
	rm -f verify_witness_moot_64b
