CC ?= gcc
CPPFLAGS += -Iinclude
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror
SOURCES := $(wildcard src/*.c)
UNIT_SOURCES := tests/unit.c src/cache.c src/security.c src/http.c src/platform.c
HEADERS := include/server.h include/platform.h

ifeq ($(OS),Windows_NT)
EXE := .exe
CPPFLAGS += -D_WIN32_WINNT=0x0601
LDLIBS += -lws2_32
else
EXE :=
CPPFLAGS += -D_POSIX_C_SOURCE=200809L
THREAD_FLAGS := -pthread
LDLIBS += -pthread
endif

.PHONY: all test clean sanitize benchmark
all: build/httpserver$(EXE)
build/httpserver$(EXE): $(SOURCES) $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(THREAD_FLAGS) $(SOURCES) -o $@ $(LDLIBS)
build/unit$(EXE): $(UNIT_SOURCES) $(HEADERS)
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(THREAD_FLAGS) $(UNIT_SOURCES) -o $@ $(LDLIBS)
test: all build/unit$(EXE)
	./build/unit$(EXE)
ifeq ($(OS),Windows_NT)
	powershell.exe -NoProfile -ExecutionPolicy Bypass -File tests/windows-test.ps1
benchmark: all
	powershell.exe -NoProfile -ExecutionPolicy Bypass -File tests/windows-benchmark.ps1
sanitize:
	@echo "Sanitizer target is Linux-only; run make test on Windows."
else
	bash tests/integration.sh
benchmark: all
	bash tests/benchmark.sh
sanitize:
	$(MAKE) clean
	$(MAKE) CFLAGS='-std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie' test
endif
clean:
	rm -rf build
