# x86-64 programs run natively in RISC OS on Linux (x86-64): see README.md.
# (the ARM ELFs before elf2aif are in out/obj: RISC OS would show them under the
#  same name as the converted files)
#   make RCD_DIR=<riscos-crossdev>      out/x86run,ff8 (ARM: RISC OS's loader)
#                                       out/hello, out/wimp (x86-64 demo programs)
#
# Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
RCD_DIR ?= ../../riscos-crossdev
include $(RCD_DIR)/riscos.mk
OUT ?= out
# x86-64 RISC OS programs are built with the x86_64-unknown-riscos cross compiler
# (riscos-crossdev: toolchain/x86_64/build.sh; x32 by default) when it is there, else the
# host's gcc; the benchmark's Linux programs always use the host's.
X86CC ?= $(firstword $(wildcard $(RCD_DIR)/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc) gcc)
HOSTCC ?= gcc
X86FLAGS = -O2 -fPIE -pie -nostdlib -ffreestanding -fno-stack-protector \
  -fno-asynchronous-unwind-tables -Wall -Wextra -Iinclude \
  -Wl,--no-dynamic-linker -Wl,-z,norelro -Wl,--build-id=none -Wl,-e,rox_start

all: $(OUT)/x86run,ff8 $(OUT)/hello $(OUT)/wimp bench benchgui scripts modules
# Obey files for the shared folder (LinuxOn / LinuxOff: x86run's X86Run$Linux)
scripts: | $(OUT)
	cp scripts/LinuxOn,feb scripts/LinuxOff,feb $(OUT)/
.PHONY: scripts modules
# RISC OS modules in x86-64 code (modules/README.md): the example, X86Test
modules: | $(OUT)
	$(MAKE) -C modules RCD_DIR=$(RCD_DIR) OUT=$(abspath $(OUT))/modules
# the benchmark: two Wimp applications, and the same two programs for Linux on this machine
bench: benchgui $(OUT)/bench-linux $(OUT)/cm-linux
# the Wimp versions, two applications: !BenchARM (ARM) and !BenchX86 (x86-64)
benchgui: $(OUT)/!BenchARM/!RunImage,ff8 $(OUT)/!BenchX86/!RunImage
$(OUT):
	mkdir -p $@
$(OUT)/obj/x86run: loader/x86run.c | $(OUT) riscos-toolchain-present
	mkdir -p $(OUT)/obj
	$(RO_CC) $(RISCOS_CFLAGS) -Wall -Wextra $(RISCOS_LDFLAGS) -o $@ $<
$(OUT)/x86run,ff8: $(OUT)/obj/x86run
	$(ELF2AIF) -e $< $@
$(OUT)/%: demo/%.c runtime/rox.c include/rox.h | $(OUT)
	$(X86CC) $(X86FLAGS) -o $@ $< runtime/rox.c
# The benchmark's kernels (bench/bench.h) for Linux; the Wimp versions are below
$(OUT)/bench-linux: bench/bench_linux.c bench/bench.h | $(OUT)
	$(HOSTCC) -O2 -ffp-contract=off -Wall -Wextra -o $@ $<
# CoreMark (EEMBC, fetched when needed: bench/coremark/fetch.sh), same flags in every build
CM_SRC = $(OUT)/coremark-src
CM_FILES = $(addprefix $(CM_SRC)/,core_list_join.c core_main.c core_matrix.c core_state.c core_util.c)
CM_DEFS = -DPERFORMANCE_RUN=1 -DITERATIONS=0 -I$(CM_SRC) -Ibench/coremark -Ibench
$(CM_SRC)/core_main.c:
	bench/coremark/fetch.sh $(CM_SRC)
$(OUT)/cm-linux: $(CM_SRC)/core_main.c bench/coremark/core_portme.c bench/coremark/core_portme.h | $(OUT)
	$(HOSTCC) -O2 $(CM_DEFS) -DCM_LINUX '-DFLAGS_STR="-O2"' -o $@ $(CM_FILES) bench/coremark/core_portme.c
# The same, in a Wimp window with a Go button (bench/gui.c). CoreMark's own main is
# renamed with a compiler flag, so its source stays as EEMBC wrote it.
GX = $(OUT)/obj/gx
GA = $(OUT)/obj/ga
GUI_DEPS = bench/gui.c bench/bench.h bench/fmt.h $(CM_SRC)/core_main.c bench/coremark/core_portme.c bench/coremark/core_portme.h
$(OUT)/obj/bench-x86-gui: $(GUI_DEPS) runtime/rox.c include/rox.h | $(OUT)
	mkdir -p $(GX)
	$(X86CC) $(X86FLAGS) -ffp-contract=off -Ibench -DGUI_X86 -c bench/gui.c -o $(GX)/gui.o
	for f in $(CM_FILES); do $(X86CC) $(X86FLAGS) -Wno-unused-parameter -Wno-sign-compare -Wno-implicit-fallthrough $(CM_DEFS) -DCM_X86 -DCM_GUI -Dmain=coremark_main '-DFLAGS_STR="-O2 -ffreestanding -Dmain=coremark_main"' -c $$f -o $(GX)/$$(basename $$f .c).o || exit 1; done
	$(X86CC) $(X86FLAGS) $(CM_DEFS) -DCM_X86 -DCM_GUI '-DFLAGS_STR="-O2 -ffreestanding"' -c bench/coremark/core_portme.c -o $(GX)/core_portme.o
	$(X86CC) $(X86FLAGS) -c runtime/rox.c -o $(GX)/rox.o
	$(X86CC) $(X86FLAGS) -o $@ $(GX)/*.o
$(OUT)/!BenchX86/!RunImage: $(OUT)/obj/bench-x86-gui bench/app/run-x86-obey
	mkdir -p $(OUT)/!BenchX86
	install -m755 $< $@
	cp bench/app/run-x86-obey "$(OUT)/!BenchX86/!Run,feb"
$(OUT)/obj/bench-arm-gui: $(GUI_DEPS) | $(OUT) riscos-toolchain-present
	mkdir -p $(GA)
	$(RO_CC) $(RISCOS_CFLAGS) -ffp-contract=off -Ibench -DGUI_ARM -c bench/gui.c -o $(GA)/gui.o
	for f in $(CM_FILES); do $(RO_CC) $(RISCOS_CFLAGS) $(CM_DEFS) -DCM_ARM -DCM_GUI -Dmain=coremark_main '-DFLAGS_STR="-O2 -Dmain=coremark_main"' -c $$f -o $(GA)/$$(basename $$f .c).o || exit 1; done
	$(RO_CC) $(RISCOS_CFLAGS) $(CM_DEFS) -DCM_ARM -DCM_GUI '-DFLAGS_STR="-O2"' -c bench/coremark/core_portme.c -o $(GA)/core_portme.o
	$(RO_CC) $(RISCOS_CFLAGS) $(RISCOS_LDFLAGS) -o $@ $(GA)/*.o
$(OUT)/!BenchARM/!RunImage,ff8: $(OUT)/obj/bench-arm-gui bench/app/run-obey
	mkdir -p $(OUT)/!BenchARM
	$(ELF2AIF) -e $< $@
	cp bench/app/run-obey "$(OUT)/!BenchARM/!Run,feb"
# What goes into the images' HardDisc4: the image build copies the folder OVERLAY (out/x86_64/harddisc in riscos-linux,
# laid out as HardDisc4 is: anything else can be put there too) over HardDisc4 at the end. This fills it with the
# demonstration programs (Demo64-x86) and the test programs, scripts and modules (TestBed/x86native) built here.
OVERLAY ?= $(abspath ../out/x86_64/harddisc)
NETSURF ?= $(RCD_DIR)/toolchain/work-x86_64/netsurf/out/!NetSurf
MAGNETOIDS ?= ports/magnetoids/out/!Magnetoids
PAINT ?= $(RCD_DIR)/toolchain/work-x86_64/paint/out/!Paint
overlay: all
	# the x86-64 demonstration programs, in HardDisc4.Demo64-x86 ("Demo 64-x86": RISC OS names take no space),
	# with its ReadMe; Apps.x86 and the three in Apps are where they were before (removed, so an old overlay
	# doesn't keep a second copy)
	rm -rf $(OVERLAY)/Apps/x86 $(OVERLAY)/Apps/!BenchARM $(OVERLAY)/Apps/!BenchX86 $(OVERLAY)/Apps/!OpenTTD
	mkdir -p $(OVERLAY)/Demo64-x86 $(OVERLAY)/TestBed/x86native
	cp demo-readme.txt $(OVERLAY)/Demo64-x86/ReadMe,fff
	for a in '!BenchARM' '!BenchX86' '!OpenTTD'; do [ -d "$(OUT)/$$a" ] && rsync -a --exclude=OpenTTDlog --exclude=OpenTTDout "$(OUT)/$$a" $(OVERLAY)/Demo64-x86/; done; true
	# NetSurf (toolchain/x86_64/netsurf: build.sh, templates.sh, package.sh); the ARM one stays in Apps.Network
	if [ -d '$(NETSURF)' ]; then rsync -a --delete '$(NETSURF)' $(OVERLAY)/Demo64-x86/; fi
	# !Paint (riscos-crossdev toolchain/x86_64/paint)
	if [ -d '$(PAINT)' ]; then rsync -a --delete '$(PAINT)' $(OVERLAY)/Demo64-x86/; fi
	# Magnetoids (ports/magnetoids/build.sh)
	if [ -d '$(MAGNETOIDS)' ]; then rsync -a --delete '$(MAGNETOIDS)' $(OVERLAY)/Demo64-x86/; fi
	mkdir -p $(OVERLAY)/TestBed/x86native/ProxyDemo
	if [ -x "$(RCD_DIR)/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc" ]; then \
	  $(RCD_DIR)/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc -m64 -O2 tests/wimp/proxy-hog.c -o $(OVERLAY)/TestBed/x86native/ProxyDemo/proxyhog && \
	  $(RCD_DIR)/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc -m64 -O2 tests/wimp/proxy-observer.c -o $(OVERLAY)/TestBed/x86native/ProxyDemo/observer && \
	  cp tests/wimp/proxy-demo/* $(OVERLAY)/TestBed/x86native/ProxyDemo/; fi
	cp -a $(OUT)/hello $(OUT)/wimp $(OUT)/bench-linux $(OUT)/cm-linux $(OUT)/modules $(OUT)/LinuxOn,feb $(OUT)/LinuxOff,feb $(OVERLAY)/TestBed/x86native/
.PHONY: overlay
clean:
	rm -rf $(OUT)
.PHONY: all bench benchgui clean
