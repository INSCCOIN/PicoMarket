# PicoMarket for Windows. Builds picomarket.exe with MinGW-w64, on Windows
# (MSYS2: pacman -S mingw-w64-x86_64-gcc make) or cross-compiled from Linux
# (apt install gcc-mingw-w64-x86-64). No runtime DLLs are needed.
CC ?= x86_64-w64-mingw32-gcc
ifeq ($(origin CC),default)
CC := x86_64-w64-mingw32-gcc
endif
SRC := $(wildcard ../../src/*.c) view.c main.c
CFLAGS ?= -O2 -Wall -Wextra -Wno-unused-parameter -std=c11
all: picomarket.exe
icon.o: icon.rc picomarket.ico picomarket.manifest
	x86_64-w64-mingw32-windres icon.rc -O coff -o $@
picomarket.exe: icon.o $(SRC) $(wildcard ../../src/*.h) view.h
	$(CC) $(CFLAGS) -o $@ $(SRC) icon.o -mwindows -static -s -lm -lgdi32 -luser32 -lwinmm
dist: picomarket.exe
	mkdir -p ../../dist && cp picomarket.exe ../../dist/
clean:
	rm -f picomarket.exe icon.o
.PHONY: clean dist
# a Linux check of the picture (no window): ./viewtest out.ppm 1920 1080
viewtest: $(wildcard ../../src/*.c) view.c viewtest.c
	cc -O2 -std=c11 -D_DEFAULT_SOURCE -o $@ $^ -lm
