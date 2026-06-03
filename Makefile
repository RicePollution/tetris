# Copyright (c) 2026 RicePollution (https://github.com/RicePollution)
# This software is released under the GNU General Public License v3.0. See LICENSE file for details.
# BoredOS Tetris Makefile

CC = x86_64-elf-gcc
LD = x86_64-elf-ld

# Smart SDK Resolution Logic
ifneq ($(BOREDOS_SDK),)
  ifeq ($(wildcard $(BOREDOS_SDK)/lib/libc.a),)
    BOOTSTRAP_SDK = $(BOREDOS_SDK)
    SDK_PATH      = $(BOREDOS_SDK)
  else
    SDK_PATH      = $(BOREDOS_SDK)
  endif
endif

# If SDK is still unresolved, fall back to a local standalone build folder
ifeq ($(SDK_PATH),)
  SDK_PATH = $(abspath build/sdk)
  ifeq ($(wildcard $(SDK_PATH)/lib/libc.a),)
    BOOTSTRAP_SDK = $(SDK_PATH)
  endif
endif

DESTDIR ?= $(abspath build/dist)

CFLAGS  = -Wall -Wextra -std=gnu11 -ffreestanding -O2 -fno-stack-protector \
          -fno-stack-check -fno-lto -fno-pie -m64 -march=x86-64 -mno-red-zone \
          -isystem $(SDK_PATH)/include -Isrc -D_DEFAULT_SOURCE

LDFLAGS = -m elf_x86_64 -nostdlib -static -no-pie -Ttext=0x40000000 \
          --no-dynamic-linker -z text -z max-page-size=0x1000 -e _start \
          -L$(SDK_PATH)/lib

SOURCES = $(wildcard src/*.c)
OBJECTS = $(SOURCES:src/%.c=obj/%.o)
BINARY = tetris.elf

all: bootstrap-sdk $(BINARY)

# Autonomic SDK Bootstrapper (matches the pattern used by the other BoredOS apps)
.PHONY: bootstrap-sdk
bootstrap-sdk:
ifdef BOOTSTRAP_SDK
	@if [ ! -f "$(BOOTSTRAP_SDK)/lib/libc.a" ]; then \
		if [ -d "../libc" ]; then \
			echo "[STANDALONE] Peer libc found at ../libc. Building standard SDK..."; \
			$(MAKE) -C ../libc SDK_DIR=$(BOOTSTRAP_SDK) install; \
		else \
			echo "[STANDALONE] SDK and peer libc not found. Fetching libc from GitHub..."; \
			mkdir -p build; \
			if [ ! -d "build/libc_src" ]; then \
				git clone https://github.com/boredos/libc.git build/libc_src; \
			fi; \
			$(MAKE) -C build/libc_src SDK_DIR=$(BOOTSTRAP_SDK) install; \
		fi \
	fi
	@if [ ! -f "$(SDK_PATH)/lib/libnovaproto.a" ]; then \
		if [ -d "../nova" ]; then \
			echo "[STANDALONE] Peer nova found at ../nova. Exporting GUI SDK..."; \
			$(MAKE) -C ../nova BOREDOS_SDK=$(SDK_PATH) export-sdk; \
		else \
			echo "[STANDALONE] nova not found. Fetching nova from GitHub..."; \
			mkdir -p build; \
			if [ ! -d "build/nova_src" ]; then \
				git clone https://github.com/boredos/nova.git build/nova_src; \
			fi; \
			$(MAKE) -C build/nova_src BOREDOS_SDK=$(SDK_PATH) export-sdk; \
		fi \
	fi
endif

# Order-only dependency on bootstrap-sdk so a fresh standalone build populates
# the SDK headers/libs before any source is compiled, even under parallel make.
obj/%.o: src/%.c | bootstrap-sdk
	@mkdir -p obj
	$(CC) $(CFLAGS) -c $< -o $@

$(BINARY): $(OBJECTS)
	$(LD) $(LDFLAGS) $(SDK_PATH)/lib/crt0.o $(OBJECTS) -ltheme -lnovaproto -lui -lc -o $@

install: all
	mkdir -p $(DESTDIR)/bin
	cp $(BINARY) $(DESTDIR)/bin/

clean:
	rm -rf obj $(BINARY) build
