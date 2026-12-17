# PicoMarket for Linux (framebuffer). Needs only a C compiler and libc.
SRC := $(wildcard ../../src/*.c) main.c
CFLAGS ?= -O2 -Wall -Wextra -Wno-unused-parameter -std=c11 -D_DEFAULT_SOURCE
picomarket: $(SRC) $(wildcard ../../src/*.h)
	$(CC) $(CFLAGS) -o $@ $(SRC) -lm
clean:
	rm -f picomarket
.PHONY: clean
