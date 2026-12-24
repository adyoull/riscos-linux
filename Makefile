# riscos-linux-testbed: run RISC OS programs built with riscos-crossdev in
# RISC OS for Linux (Timothy Baldwin's Linux port of RISC OS), headless.
#
#   make             everything below except check
#   make qemu        out/bin/qemu-arm-riscos (QEMU 8.2.2 + the port's changes)
#   make modules     out/modules/VFPSupport,ffa and ARMEABISupport,ffa
#   make rom         out/rom/RISCOS.IMG (downloaded, checked by sha256)
#   make tools       out/bin/rol-kvm (the headless screen) and TBShot,ffc
#   make unixlib     out/unixlib/libunixlib.a (UnixLib + the port's patch;
#                    not part of all: it clones riscos-unixlib and GCCSDK)
#   make harddisc    out/harddisc/HardDisc4 (downloaded, unpacked in RISC OS)
#   make harddisc-full  out/harddisc-full/HardDisc4: HardDisc4 with riscos-recipes'
#                    disc layers over it (LAYERS, default rpi-extras rpi-image; RECIPES_DIR)
#   make basicvfp    out/modules/BASICVFP,ffa (from RISC OS Open's Pi ROM)
#   make programs    the test programs -> out/tests
#   make check       tests/run.sh
#   make image       the container image (docker/Dockerfile)
#   make clean       remove out/ (and qemu/work)
#
# RCD_DIR is the riscos-crossdev checkout: if not given, /opt/riscos-crossdev
# (as in its container image) when that exists, else ../riscos-crossdev next
# to this one, else make stops (run-x86_64 and clean don't need it).
#
# Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).

ifeq ($(origin RCD_DIR),undefined)
  ifneq ($(wildcard /opt/riscos-crossdev/riscos.mk),)
    RCD_DIR := /opt/riscos-crossdev
  else ifneq ($(wildcard $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../riscos-crossdev/riscos.mk)),)
    RCD_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../riscos-crossdev)
  else ifneq ($(filter-out run-x86_64 clean,$(MAKECMDGOALS))$(if $(MAKECMDGOALS),,x),)
    $(error riscos-crossdev not found: tried /opt/riscos-crossdev and ../riscos-crossdev; set RCD_DIR=...)
  endif
endif
export RCD_DIR
RISCOS_TOOLCHAIN ?= $(RCD_DIR)/toolchain/env
export RISCOS_TOOLCHAIN

# Which hard disc the x86-64 image gets: DISC=harddisc4 (RISC OS Open's HardDisc4, the default) or DISC=full
# (harddisc-full: HardDisc4 with riscos-recipes' disc layers). Either way the overlay (the x86-64 demo programs,
# x86native's make overlay) goes over it last.
DISC ?= harddisc4
ifeq ($(DISC),harddisc4)
  HD_DIR := out/harddisc/HardDisc4
  HD_TARGET := out/harddisc/HardDisc4
else ifeq ($(DISC),full)
  HD_DIR := out/harddisc-full/HardDisc4
  HD_TARGET := harddisc-full
else
  $(error DISC=$(DISC): it is harddisc4 or full)
endif

all: qemu modules rom tools programs

# Built when missing (delete it, or make clean, after changing the patch):
# CI restores it from a cache keyed on qemu/*, so its date means nothing.
qemu: out/bin/qemu-arm-riscos
out/bin/qemu-arm-riscos:
	qemu/build.sh

modules:
	$(MAKE) -C modules OUT=$(CURDIR)/out/modules

rom: out/rom/RISCOS.IMG
out/rom/RISCOS.IMG: rom/ROM
	rom/fetch.sh

T := $(RISCOS_TOOLCHAIN)/bin/arm-riscos-gnueabihf-
tools: out/bin/rol-kvm out/bin/TBShot,ffc
out/bin/rol-kvm: tools/rol-kvm.c
	mkdir -p out/bin
	$(CC) -O2 -Wall -Wextra -o $@ $<
# rol-kvm for an aarch64 Linux: tools/native-vm runs it in its VM
# NativeSupport's scanner as a program for the build machine (32-bit ARM,
# run through qemu-arm): see tools/nsscan.c. "make nsscan-check" runs its
# cases (tests/nsscan-cases.txt).
out/bin/nsscan: tools/nsscan.c modules/NativeSupport/sites.c modules/NativeSupport/scan.c modules/NativeSupport/privform.c
	mkdir -p out/bin
	arm-linux-gnueabihf-gcc -O2 -marm -static -Wall -Wno-unused -o $@ $<
nsscan-check: out/bin/nsscan
	qemu-arm out/bin/nsscan -t tests/nsscan-cases.txt
.PHONY: nsscan-check

# The Linux-side helpers (images/fe/*.c), static, for the image's architecture:
#   make fe                 arm64 (aarch64-linux-gnu-gcc, the Pi/generic image)
#   make fe ARCH=x86_64     the host's gcc (x86-64 image)
# Output: out/fe/$(ARCH)/NAME.
ARCH ?= arm64
FE_CC_arm64 = aarch64-linux-gnu-gcc
FE_CC_x86_64 = gcc
FE_CC ?= $(FE_CC_$(ARCH))
# x86-64: rol-cmd hashes passwords with libcrypt itself (no perl/chpasswd in that root)
FE_CRYPT_x86_64 = -DROL_BUILTIN_CRYPT
FE_LIBS_x86_64 = -lcrypt
FE_SRC = $(wildcard images/fe/*.c)
FE_BIN = $(patsubst images/fe/%.c,out/fe/$(ARCH)/%,$(FE_SRC))
fe: $(FE_BIN)
out/fe/$(ARCH)/%: images/fe/%.c images/fe/linux2ro.h
	@test -n "$(FE_CC)" || { echo "unknown ARCH=$(ARCH) (arm64 or x86_64)"; exit 1; }
	mkdir -p $(@D)
	$(FE_CC) -O2 -static -Wall -Wextra $(FE_CRYPT_$(ARCH)) -o $@ $< $(FE_LIBS_$(ARCH))
.PHONY: fe

# The x86-64 image (images/mkimage-x86_64.sh: Debian's kernel, BIOS and UEFI) and a VM to boot it. One image for both:
# make image-x86_64 builds it (the helpers, the static qemu, the modules, the native x86-64 programs, then the script);
# make run-x86_64 boots it (qemu-system-x86_64, KVM, OVMF; the serial console goes to out/x86_64/serial.log;
# HOST_SHARE=DIR shows DIR in RISC OS as HardDisc4.Host; sshd, root/riscos: ssh -p 2222 root@127.0.0.1) through a
# layer of its own (out/x86_64/run.qcow2), so the image itself stays as built: what you change in the VM is kept until
# the image is rebuilt (or FRESH=1). make image-usb makes the stick image from the same build (below).
X86_IMG ?= $(CURDIR)/out/x86_64/build/riscos-x86_64.img
OVMF ?= /usr/share/OVMF/OVMF_CODE_4M.fd
OVMF_VARS ?= /usr/share/OVMF/OVMF_VARS_4M.fd
comma := ,
HOST_SHARE_ARGS = $(if $(HOST_SHARE),-virtfs local$(comma)path=$(HOST_SHARE)$(comma)mount_tag=hostshare$(comma)security_model=none$(comma)id=hs0)
out/bin/qemu-arm-riscos-static: $(wildcard qemu/*.patch) qemu/build.sh
	STATIC=1 qemu/build.sh
image-x86_64: out/bin/qemu-arm-riscos-static out/rom/RISCOS.IMG $(HD_TARGET)
	$(MAKE) fe ARCH=x86_64
	$(MAKE) modules
	mkdir -p out/pirom
	$(MAKE) basicvfp
	$(MAKE) -C x86native RCD_DIR=$(RCD_DIR) overlay
	OUTIMG=$(X86_IMG) HARDDISC=$(CURDIR)/$(HD_DIR) images/mkimage-x86_64.sh
X86_RUN_DISK ?= $(CURDIR)/out/x86_64/run.qcow2
run-x86_64:
	@test -f $(X86_IMG) || { echo "no image at $(X86_IMG): make image-x86_64"; exit 1; }
	mkdir -p out/x86_64
	if [ -n "$(FRESH)" ] || [ ! -f $(X86_RUN_DISK) ] || [ $(X86_IMG) -nt $(X86_RUN_DISK) ]; then \
	  qemu-img create -q -f qcow2 -F raw -b $(X86_IMG) $(X86_RUN_DISK); fi
	test -f out/x86_64/vars.fd || cp $(OVMF_VARS) out/x86_64/vars.fd
	qemu-system-x86_64 -enable-kvm -cpu host -smp 2 -m 2048 \
	  -drive if=pflash,format=raw,readonly=on,file=$(OVMF) \
	  -drive if=pflash,format=raw,file=out/x86_64/vars.fd \
	  -drive if=none,id=hd0,format=qcow2,file=$(X86_RUN_DISK) -device virtio-blk-pci,drive=hd0 \
	  -device virtio-vga -audiodev pa,id=snd0 -device intel-hda -device hda-duplex,audiodev=snd0 -device qemu-xhci -device usb-kbd -device usb-tablet \
	  -device virtio-net-pci,netdev=net0 -netdev user,id=net0,hostfwd=tcp:127.0.0.1:2222-:22 \
	  $(HOST_SHARE_ARGS) \
	  -serial file:out/x86_64/serial.log -display gtk
# the stick image (dd it to a stick, boot it, run riscos-install in a Linux shell to put it on a disk): the image that
# was built and tested, not a new build, plus the last step (images/finish-usb.sh: DEV_TOOLS=0 takes the development
# login out, for a release). X86_USB_IMG is the file.
X86_USB_IMG ?= $(CURDIR)/out/x86_64/riscos-x86_64-usb.img
image-usb:
	@test -f $(X86_IMG) || $(MAKE) image-x86_64
	DEV_TOOLS=$(or $(DEV_TOOLS),1) images/finish-usb.sh $(X86_IMG) $(X86_USB_IMG)
# remove what the x86-64 build and tests leave behind (x86native/clean.sh says what first): make clean-x86 [WHAT=...]
clean-x86:
	x86native/clean.sh --do $(WHAT)
.PHONY: image-x86_64 run-x86_64 clean-x86 image-usb

out/bin/rol-kvm-aarch64: tools/rol-kvm.c
	mkdir -p out/bin
	aarch64-linux-gnu-gcc -O2 -static -Wall -Wextra -o $@ $<
out/bin/TBShot,ffc: tools/tbshot.s
	mkdir -p out/bin
	$(T)as -o out/bin/tbshot.o $<
	$(T)objcopy -O binary out/bin/tbshot.o $@
	rm -f out/bin/tbshot.o

unixlib: out/unixlib/libunixlib.a
out/unixlib/libunixlib.a: unixlib/UNIXLIB unixlib/linux-port-pvops.patch unixlib/build.sh
	unixlib/build.sh

# Not part of all (a 5.4 MB download from riscosopen.org): *BASIC64 needs it.
basicvfp: out/modules/BASICVFP,ffa
out/modules/BASICVFP,ffa: basicvfp/PIROM basicvfp/fetch.sh
	basicvfp/fetch.sh

# Not part of all (it's 18 MB, from riscosopen.org): rol-run -d needs it.
harddisc: out/harddisc/HardDisc4
out/harddisc/HardDisc4: harddisc/HD4 harddisc/fetch.sh harddisc/xattr2comma.py | qemu rom
	harddisc/fetch.sh

# Not part of all: HardDisc4 with riscos-recipes' disc layers over it, in LAYERS order (their recipes are built
# first: rr rebuilds only what changed). harddisc/combine.sh: RISC OS Open's HardDisc4 always wins (an application
# comes from a layer only if none of that name is there; other files only where none is there), and nothing in
# harddisc/exclude comes from a layer. combine.log beside it says what came from where, and manifest.tsv each file
# with its package, version and licence.
RECIPES_DIR ?= $(abspath ../riscos-recipes)
RECIPES_TARGET ?= x86_64-x32
LAYERS ?= rpi-extras rpi-image
# (rpi-image reads the RISC OS Pi image's FileCore disc in RISC OS on Linux: this repository's qemu, ROM and SCSILinux)
harddisc-full: out/harddisc/HardDisc4 modules
	cd $(RECIPES_DIR) && RL_DIR=$(CURDIR) ./rr build -t $(RECIPES_TARGET) $(LAYERS)
	BASE_NAME=$$(grep -v "^#" harddisc/HD4 | cut -d" " -f1) \
	  harddisc/combine.sh out/harddisc/HardDisc4 out/harddisc-full/HardDisc4 harddisc/exclude \
	  $(foreach l,$(LAYERS),$(RECIPES_DIR)/out/$(RECIPES_TARGET)/pkg/$(l)/disc/$(l))

# With make -j, link the programs only after the UnixLib asked for with them.
programs: $(filter unixlib,$(MAKECMDGOALS))
	$(MAKE) -C tests/programs OUT=$(CURDIR)/out/tests

check: all
	@echo "== scripts parse"
	@for s in bin/rol-run tests/run.sh rom/fetch.sh harddisc/fetch.sh harddisc/combine.sh basicvfp/fetch.sh unixlib/build.sh qemu/build.sh; do bash -n $$s || exit 1; done
	@echo "== tests in RISC OS for Linux"
	tests/run.sh

image:
	docker build -f docker/Dockerfile -t riscos-linux-testbed .

clean:
	rm -rf out qemu/work

.PHONY: all qemu modules rom tools unixlib harddisc harddisc-full basicvfp programs check image clean
