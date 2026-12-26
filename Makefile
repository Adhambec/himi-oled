CC ?= cc
CFLAGS ?= -Os -g0
CPPFLAGS += -Isrc
WARN = -std=gnu11 -Wall -Wextra -Werror
TESTFLAGS = $(WARN) -Wno-unused-function -O1 -g -UNDEBUG
HEADERS = $(wildcard src/*.h)
BIN = build/himi-panel build/himi-hello
TESTS = build/test-himi-panel build/test-bc547-flash

.PHONY: all test sanitize gallery check-docs clean
all: $(BIN)

build:
	mkdir -p $@

build/himi-panel: src/himi-panel.c $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $< $(LDFLAGS) -o $@ -ldl

build/himi-hello: src/bc547-flash.c src/bc547-bus.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $< $(LDFLAGS) -o $@

build/test-%: tests/test-%.c src/%.c $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(TESTFLAGS) $< $(LDFLAGS) -o $@ -ldl

build/render-demo: tools/render-demo.c src/himi-panel.c $(HEADERS) | build
	$(CC) $(CPPFLAGS) $(TESTFLAGS) $< -o $@ -ldl

gallery: build/render-demo
	./build/render-demo | python3 tools/gallery.py > build/screens.svg
	cp build/screens.svg docs/screens.svg

check-docs: build/render-demo
	./build/render-demo | python3 tools/gallery.py > build/screens.svg
	cmp build/screens.svg docs/screens.svg

test: all $(TESTS) check-docs
	./build/test-bc547-flash
	./build/test-himi-panel
	python3 -B -m unittest discover -s tests -v
	sh -n tools/setup.sh
	sh -n tools/himi-oled-meter
	./build/himi-panel --help

sanitize: | build
	@set -e; for test in test-bc547-flash test-himi-panel; do \
	  $(CC) $(CPPFLAGS) $(TESTFLAGS) -fno-omit-frame-pointer -fsanitize=address,undefined \
	    -fno-sanitize-recover=all -no-pie tests/$$test.c -o build/$$test-san -ldl; \
	  ./build/$$test-san; \
	done

clean:
	rm -rf build
