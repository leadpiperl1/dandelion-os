# Makefile — Dandelion CoFrNet Continuant & io_uring Module (v1.0.1)
CC      ?= gcc
CFLAGS  := -O3 -std=c99 -Wall -Wextra -Werror -fPIC -march=native
LDFLAGS := -lm

TARGET_LIB  := libdandelion_cofrnet.so
TARGET_TEST := test_cofrnet_v1_0_1

all: $(TARGET_LIB) $(TARGET_TEST)

$(TARGET_LIB): dandelion_cofrnet.c dandelion_cofrnet.h
	$(CC) $(CFLAGS) -shared -o $@ dandelion_cofrnet.c $(LDFLAGS)

$(TARGET_TEST): test_cofrnet_v1_0_1.c dandelion_cofrnet.c dandelion_cofrnet.h
	$(CC) $(CFLAGS) -o $@ test_cofrnet_v1_0_1.c dandelion_cofrnet.c $(LDFLAGS)

verify: $(TARGET_TEST)
	./$(TARGET_TEST) --seed 42

rust:
	cargo build --release

clean:
	rm -f $(TARGET_LIB) $(TARGET_TEST)
