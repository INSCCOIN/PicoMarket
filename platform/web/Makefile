# PicoMarket in the browser. Needs Emscripten (emcc): https://emscripten.org
#   make        builds build/index.html, .js and .wasm
#   make dist   also zips them into dist/picomarket-web.zip (upload that to itch.io)
#   make serve  tries it at http://localhost:8000
SRC := $(wildcard ../../src/*.c) ../windows/view.c main.c
CFLAGS := -O2 -Wall -Wextra -Wno-unused-parameter -std=gnu11
LDFLAGS := -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=64MB -lidbfs.js -sEXPORTED_RUNTIME_METHODS=FS \
           -sENVIRONMENT=web --shell-file shell.html
all: build/index.html
build/index.html: $(SRC) $(wildcard ../../src/*.h) ../windows/view.h shell.html
	mkdir -p build
	emcc $(CFLAGS) -o $@ $(SRC) $(LDFLAGS) -lm
dist: build/index.html
	mkdir -p ../../dist && rm -f ../../dist/picomarket-web.zip
	cd build && zip -q -9 ../../../dist/picomarket-web.zip index.html index.js index.wasm
serve: build/index.html
	cd build && python3 -m http.server 8000
clean:
	rm -rf build
.PHONY: all dist serve clean
