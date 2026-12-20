# ProjectGauntlet — Thunder Force V (Sega Saturn) Makefile
#
# Targets:
#   make versions    list known disc versions
#   make extract     extract IP.BIN + 0KERNEL.BIN (as 1ST_READ.BIN) from disc
#   make check       validate the extracted binary and its region
#   make ghidra      import into Ghidra and export config/symbols.txt
#   make split       write asm/ listings from config/symbols.txt
#   make build       compile src/ with the SH-2 toolchain
#   make verify      compile src/ for SH-2 and diff every function
#                    (CC1=1 uses Cygnus 2.7, SHC=1 uses Hitachi SHC under wine)
#   make inspect     show one function with literals (ADDR=0x06010000)
#   make fingerprint identify which compiler built the binary
#   make tu-bounds   recover translation-unit boundaries (SHC literal pools)
#   make coverage    recompute progress and update README.md
#   make clean       remove build artifacts and asm/ listings

PY      ?= python3
VERSION ?= japan
DISC    ?= baserom/japan/Thunder Force V (Japan).cue
BIN     ?= baserom/$(VERSION)/1ST_READ.BIN
IPBIN   ?= baserom/$(VERSION)/IP.BIN
BASE    ?= 0x06010000

SH_CC      ?= $(wildcard tools/sh-elf/bin/sh-elf-gcc)
SH_BIN     := $(abspath $(dir $(SH_CC)))
SH_LIBGCC  ?= $(or $(wildcard tools/sh-elf/lib-gcc/sh-elf/*/m2/libgcc.a),-lgcc)
SH_AS      ?= $(dir $(SH_CC))sh-elf-as
SH_LD      ?= $(dir $(SH_CC))sh-elf-ld
SH_OBJCOPY ?= $(dir $(SH_CC))sh-elf-objcopy
SH_NM      ?= $(dir $(SH_CC))sh-elf-nm
CFLAGS     ?= -m2 -mb -O2 -fomit-frame-pointer -fno-builtin -nostdlib \
              -Iinclude -ffreestanding -Wall
ASFLAGS    ?= -m2 -mb
LDFLAGS    ?= -m2 -mb -T config/linker.ld -nostdlib

SRCS    := $(shell find src -name '*.c' 2>/dev/null | sort)
ASMS    := $(shell find src -name '*.s' 2>/dev/null | sort)
OBJS    := $(patsubst src/%.c,build/%.o,$(SRCS)) \
           $(patsubst src/%.s,build/%.o,$(ASMS))

.PHONY: all help versions extract check ghidra split build verify \
        inspect fingerprint tu-bounds coverage clean

all: check

help:
	@sed -n '3,16p' Makefile | sed 's/^# \{0,1\}//'

versions:
	@$(PY) -c 'import json; d=json.load(open("config/versions.json"))["versions"]; [print("%-6s %-42s %s %s" % (k, v.get("label",""), v.get("product",""), v.get("area_codes",""))) for k, v in d.items()]'

extract:
	@test -n "$(DISC)" || { echo "set DISC=baserom/japan/<game>.cue"; exit 2; }
	$(PY) tools/extract_disc.py --disc "$(DISC)" --version "$(VERSION)"

check:
	$(PY) tools/check_baserom.py --bin "$(BIN)" --ip "$(IPBIN)" --base "$(BASE)"

ghidra:
	FIREHEARTH_BIN="$(BIN)" FIREHEARTH_BASE="$(BASE)" tools/ghidra/bootstrap.sh

split:
	$(PY) tools/split_binary.py --bin "$(BIN)" --symbols config/symbols.txt \
	  --out asm --base "$(BASE)"

build/%.o: src/%.c
	@mkdir -p $(dir $@)
	PATH="$(SH_BIN):$$PATH" $(SH_CC) $(CFLAGS) -c $< -o $@

build/%.o: src/%.s
	@mkdir -p $(dir $@)
	PATH="$(SH_BIN):$$PATH" $(SH_CC) $(ASFLAGS) -c $< -o $@

build: $(OBJS)
	PATH="$(SH_BIN):$$PATH" $(SH_CC) $(LDFLAGS) $(OBJS) $(SH_LIBGCC) -o build/1ST_READ.elf
	PATH="$(SH_BIN):$$PATH" $(SH_OBJCOPY) -O binary build/1ST_READ.elf build/1ST_READ.BIN
	@echo "built: build/1ST_READ.elf  build/1ST_READ.BIN"

verify:
ifeq ($(CC1),1)
	$(PY) tools/verify_func.py --all --frontend cygnus --bin "$(BIN)" --base "$(BASE)" --report work/verify_cygnus.json
else ifeq ($(SHC),1)
	$(PY) tools/verify_func.py --all --frontend shc --bin "$(BIN)" --base "$(BASE)" --report work/verify_shc.json
else
	$(PY) tools/verify_func.py --all --bin "$(BIN)" --base "$(BASE)" --report work/verify.json
endif

fingerprint:
	$(PY) tools/fingerprint.py --bin "$(BIN)" --base "$(BASE)" --samples 200

tu-bounds:
	$(PY) tools/find_tu_bounds.py --bin "$(BIN)" --base "$(BASE)"

inspect:
	@test -n "$(ADDR)" || { echo "usage: make inspect ADDR=0x06010000"; exit 2; }
	$(PY) tools/inspect_func.py $(ADDR) --bin "$(BIN)" --base "$(BASE)"

REPORT ?= $(or $(wildcard work/verify_shc.json),work/verify.json)

coverage:
	$(PY) tools/coverage.py --update-readme --report $(REPORT)

clean:
	rm -rf build/core build/boot build/*.o build/*.elf build/*.BIN build/*.map
	rm -f asm/*.s
