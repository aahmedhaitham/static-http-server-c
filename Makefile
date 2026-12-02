CC ?= gcc
CPPFLAGS += -D_POSIX_C_SOURCE=200809L -Iinclude
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror
LDLIBS += -pthread
SOURCES := $(wildcard src/*.c)
.PHONY: all test clean sanitize benchmark
all: build/httpserver
build/httpserver: $(SOURCES) include/server.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread $(SOURCES) -o $@ $(LDLIBS)
build/unit: tests/unit.c src/cache.c src/security.c src/http.c include/server.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread tests/unit.c src/cache.c src/security.c src/http.c -o $@ $(LDLIBS)
test: all build/unit
	./build/unit
	bash tests/integration.sh
benchmark: all
	bash tests/benchmark.sh
sanitize:
	$(MAKE) clean
	$(MAKE) CFLAGS='-std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie' test
clean:
	rm -rf build
