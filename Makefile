# SPDX-License-Identifier: MIT
NAME := deepcool-tiny-display
OUT := build/$(NAME)
CORE := $(wildcard src/core/*.c)
LINUX := $(wildcard src/linux/*.c)
WINDOWS := $(wildcard src/win32/*.c)
HEADERS := $(wildcard src/core/*.h)
COMMON := -std=c99 -Wall -Wextra -Wpedantic -Werror -Isrc/core
CFLAGS ?= -Os

.PHONY: all test mingw clean
ifeq ($(OS),Windows_NT)
all: mingw
CC = gcc
WINCC ?= gcc
WINDRES ?= windres
TEST := build/test_core.exe
test: $(TEST) mingw
	$(TEST)
	$(OUT).exe --self-test
else
all: $(OUT)
WINCC ?= x86_64-w64-mingw32-gcc
WINDRES ?= x86_64-w64-mingw32-windres
TEST := build/test_core
test: $(TEST) $(OUT) build/test_linux
	$(TEST)
	$(OUT) --self-test
	sh tests/test_linux.sh
endif

build:
	mkdir build

clean:
	rm -rf build

$(TEST): tests/test_core.c $(CORE) $(HEADERS) Makefile | build
	$(CC) $(COMMON) $(CFLAGS) $(CPPFLAGS) tests/test_core.c $(CORE) $(LDFLAGS) -o $@

$(OUT): $(LINUX) $(CORE) $(HEADERS) src/linux/platform.h Makefile | build
	$(CC) $(COMMON) $(CFLAGS) $(CPPFLAGS) $(LINUX) $(CORE) $(LDFLAGS) -o $@

build/test_linux: $(LINUX) $(CORE) $(HEADERS) src/linux/platform.h Makefile | build
	$(CC) $(COMMON) $(CFLAGS) $(CPPFLAGS) -DDC_TEST_MOCK -DDC_SYS_CLASS='"sys"' -DDC_DEV='"dev"' $(LINUX) $(CORE) $(LDFLAGS) -o $@

mingw: $(OUT).exe

build/app.res: src/win32/app.rc src/win32/app.manifest third_party/pawnio/AMDFamily17.bin Makefile | build
	$(WINDRES) -I . -i $< -O coff -o $@

$(OUT).exe: $(WINDOWS) src/win32/win.h $(CORE) $(HEADERS) build/app.res Makefile | build
	$(WINCC) $(COMMON) -Os -ffreestanding -fno-stack-protector -fno-ident -nostdlib -mwindows -s \
		-Wl,--entry,EntryPoint,--no-insert-timestamp $(WINDOWS) $(CORE) build/app.res \
		-lkernel32 -lcfgmgr32 -lhid -o $@
