# x86-64 RISC OS modules: the tools, the runtime and the example. Usage (from x86native/):
#   make -C modules RCD_DIR=<riscos-crossdev>     builds out/modules/X86Test,ffa
# A module of your own: compile your C with the flags below and runtime/x86mod.c, link with -e x86mod_entry,
# and run mkx86mod.py on the ELF with a JSON description (examples/x86test/x86test.json).
RCD_DIR ?= $(HOME)/riscos/riscos-crossdev
OUT ?= ../out/modules
X86CC ?= $(firstword $(wildcard $(RCD_DIR)/toolchain/env-x86_64/bin/x86_64-unknown-riscos-gcc) gcc)
ABI ?= -m64
# (-fno-tree-loop-distribute-patterns: the runtime's memcpy and memset must not turn into calls to themselves)
MODFLAGS = $(ABI) -O2 -fPIE -pie -nostdlib -ffreestanding -fno-stack-protector \
  -fno-tree-loop-distribute-patterns -fno-asynchronous-unwind-tables -Wall -Wextra -I include -I ../include \
  -Wl,--no-dynamic-linker -Wl,-z,norelro -Wl,--build-id=none -Wl,-e,x86mod_entry

all: $(OUT)/X86Test,ffa
$(OUT):
	mkdir -p $@
$(OUT)/x86test.elf: examples/x86test/x86test.c runtime/x86mod.c include/x86mod.h ../include/rox.h | $(OUT)
	$(X86CC) $(MODFLAGS) -o $@ examples/x86test/x86test.c runtime/x86mod.c
$(OUT)/X86Test,ffa: $(OUT)/x86test.elf examples/x86test/x86test.json mkx86mod.py
	./mkx86mod.py examples/x86test/x86test.json $(OUT)/x86test.elf -o $@
.PHONY: all
