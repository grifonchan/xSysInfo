# SPDX-License-Identifier: BSD-2-Clause
# SPDX-FileCopyrightText: 2026 xSysInfo contributors
#
# xSysInfo for FamiOS, built on a PC with the FamiOS SDK and its toolchain.
#
#   make                build/xSysInfo
#   make package        build/package: program, icon, catalogs, identify.library
#   make test           libc.c against the PC's C library
#   make conform        the SDK's check of the FamiOS rules
#   make check-relocs   no PC-relative relocation left for elf2hunk
#   make lint           the program's own files with warnings on
#
# FAMIOS_SDK        the SDK's folder
# FAMIOS_TOOLCHAIN  the toolchain's folder (default: "toolchain" beside the SDK)
# BINDINGS          folder with the identify.library and mmu.library headers,
#                   as `make` in the parent folder prepares them (default ..);
#                   `package` also takes identify.library and the catalogs there
#
# The compiler flags are those of the SDK's build.ps1, unchanged.

SDK := $(FAMIOS_SDK)
ifeq ($(strip $(SDK)),)
$(error Set FAMIOS_SDK to the FamiOS SDK folder)
endif
TOOLCHAIN := $(or $(FAMIOS_TOOLCHAIN),$(SDK)/../toolchain)
BINDINGS ?= ..
PYTHON ?= python3
CC := $(TOOLCHAIN)/opt/bin/m68k-amiga-elf-gcc
OBJDUMP := $(TOOLCHAIN)/opt/bin/m68k-amiga-elf-objdump
VASM ?= $(TOOLCHAIN)/vasmm68k_mot

ADATE := $(shell date '+%-d.%-m.%Y')
FULL_VERSION ?= $(shell git describe --tags --dirty | sed -E 's/^release_//; s/^v//')
FULL_VERSION := $(FULL_VERSION)

FLAGS := -m68020 -msoft-float -O2 -fno-fold-mem-offsets -std=gnu11 -D__stdargs= \
         -fno-optimize-sibling-calls -fomit-frame-pointer -fno-builtin \
         -fno-tree-loop-distribute-patterns -ffunction-sections -fdata-sections -w \
         -Wno-incompatible-pointer-types -Wa,--register-prefix-optional \
         -I$(SDK)/include -I$(SDK)/include/agent -I$(SDK)/include/agent/shim \
         -I$(SDK)/include/libc -I$(SDK)/include/ogles3 -I$(SDK)/famiscript \
         -nostdlib -Wl,--emit-relocs,--gc-sections,-Ttext=0

# The program's own files, the one with PROGRAM() first.
APP := xsysinfo window
# The engine shared with the classic program; the interface files stay out.
ENGINE := battmem benchmark boards busclock cache clock debug drives \
          format growlist hardware locale memory ppc print probeclock rom scsi \
          software util wdprobe which
ASM := berr_trap cpu
CORE := $(notdir $(basename $(sort $(wildcard $(SDK)/include/core/*.c))))

# Before FLAGS, so that libc/ is found ahead of the SDK's own small headers.
ENGINE_FLAGS := -DXSYSINFO_FAMIOS -Ilibc -I../src \
                -I$(BINDINGS)/3rdparty/identify/reference \
                -I$(BINDINGS)/downloads/MuManual/Include \
                -DXSYSINFO_VERSION='"$(FULL_VERSION)"' -DXSYSINFO_DATE='"$(ADATE)"'

B := build
S_APP := $(APP:%=$(B)/app/%.s)
S_ENGINE := $(patsubst %/benchmark.s,%/benchmark.o,$(ENGINE:%=$(B)/engine/%.s)) \
            $(B)/engine/libc.s $(B)/engine/dhrystone.o
S_CORE := $(CORE:%=$(B)/core/%.s)
O_ASM := $(ASM:%=$(B)/asm/%.o)
HEADERS := $(wildcard *.h libc/*.h libc/*/*.h ../src/*.h)

.PHONY: all package test conform check-relocs lint clean FORCE
.DELETE_ON_ERROR:
all: $(B)/xSysInfo

$(B)/app $(B)/engine $(B)/core $(B)/asm:
	@mkdir -p $@

# The version is compiled in: build again when it changes.
$(B)/version: FORCE | $(B)/app
	@printf '%s\n' '$(FULL_VERSION) $(ADATE)' > $@.tmp
	@cmp -s $@.tmp $@ && rm -f $@.tmp || mv $@.tmp $@

# The guard against Emu68's multiply fault goes over every file, as in the SDK.
define compile
	@echo "  CC $<"
	@$(CC) $(1) $(FLAGS) $(2) -S $< -o $@.tmp.s
	@$(PYTHON) $(SDK)/tools/emu68_mul_fix.py $@.tmp.s > /dev/null
	@mv $@.tmp.s $@
endef

$(B)/app/%.s: %.c $(HEADERS) Makefile $(B)/version | $(B)/app
	$(call compile,$(ENGINE_FLAGS))
$(B)/engine/libc.s: libc.c $(HEADERS) Makefile | $(B)/engine
	$(call compile,$(ENGINE_FLAGS))
# Without underscores a C name can be a register's: give it another one.
$(B)/engine/probeclock.s: ENGINE_FLAGS += -Dcontrol=clock_control
# FPU instructions appear only in this file's own assembly, after a check
# that there is an FPU.
$(B)/engine/benchmark.o: $(B)/engine/benchmark.s
	@$(TOOLCHAIN)/opt/bin/m68k-amiga-elf-as -m68020 -m68881 --register-prefix-optional -o $@ $<
# Dhrystone as the classic program's compiler makes it: see dhrystone.sh.
$(B)/engine/dhrystone.o: dhrystone.s | $(B)/engine
	@$(TOOLCHAIN)/opt/bin/m68k-amiga-elf-as -m68020 --register-prefix-optional -o $@ $<
$(B)/engine/%.s: ../src/%.c $(HEADERS) Makefile $(B)/version | $(B)/engine
	$(call compile,$(ENGINE_FLAGS))
$(B)/core/%.s: $(SDK)/include/core/%.c Makefile | $(B)/core
	$(call compile)

# The assembly probes, with the section names the ELF link expects. The
# toolchain's execbase.i predates AFB_68060.
$(B)/asm/%.o: ../src/%.S Makefile | $(B)/asm
	@echo "  AS $<"
	@sed -E 's/^([[:space:]]*)SECTION[[:space:]]+Code,CODE.*/\1SECTION .text,CODE/' $< > $(B)/asm/$*.asm
	@$(VASM) -quiet -Felf -DAFB_68060=7 -I$(TOOLCHAIN)/opt/m68k-amiga-elf/sys-include -o $@ $(B)/asm/$*.asm

$(B)/xSysInfo.elf: $(S_APP) $(S_ENGINE) $(S_CORE) $(O_ASM)
	@printf '"%s"\n' $(abspath $^) > $(B)/link.rsp
	@echo "  LD $@"
	@$(CC) $(FLAGS) @$(B)/link.rsp -o $@

$(B)/xSysInfo: $(B)/xSysInfo.elf
	@rm -f $@
	@$(TOOLCHAIN)/elf2hunk $< $@ > $(B)/elf2hunk.log
	@test -s $@ || { cat $(B)/elf2hunk.log; exit 1; }
	@$(PYTHON) $(SDK)/tools/hunk_zero_pad.py $< $@
	@ls -l $@

# xSysInfo.info is the classic icon without the tool types of the classic windows.
PACKAGE := $(B)/package/xSysInfo
package: $(B)/xSysInfo
	@mkdir -p $(PACKAGE)/Libs
	@cp $(B)/xSysInfo xSysInfo.info ../LICENSE $(PACKAGE)/
	@sed 's/@VERSION@/$(FULL_VERSION)/' readme.txt > $(PACKAGE)/readme.txt
	@cp ../docs/readme.txt.info $(PACKAGE)/readme.txt.info
	@cp ../docs/dir.info $(B)/package/xSysInfo.info
	@cp $(BINDINGS)/build/identify/identify.library_000 $(PACKAGE)/Libs/identify.library
	@cp $(BINDINGS)/3rdparty/identify/LICENSE.txt $(PACKAGE)/Identify.LICENSE
	@mkdir -p $(PACKAGE)/Catalogs
	@cp -R $(BINDINGS)/catalogs/build/. $(PACKAGE)/Catalogs/
	@find $(B)/package -type f | sort

check-relocs: $(B)/xSysInfo.elf
	@$(OBJDUMP) -r $< > $(B)/relocs.txt
	@! grep -E 'R_68K_PC(32|16|8)' $(B)/relocs.txt
	@echo "No PC-relative relocation left"

test:
	@sh tests/run.sh $(abspath $(B))/tests

conform:
	@$(PYTHON) $(SDK)/tools/famios_conform.py --name xSysInfo $(APP:%=%.c)

lint: $(B)/version
	@for f in $(APP); do $(CC) $(ENGINE_FLAGS) $(filter-out -w,$(FLAGS)) -Wall -Wextra \
		-Wno-unused-parameter -Wno-missing-field-initializers -Wno-sign-compare \
		-Wframe-larger-than=600 -S -o /dev/null $$f.c || exit 1; done

clean:
	rm -rf build
